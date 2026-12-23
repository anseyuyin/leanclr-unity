# DHE 差分混合执行使用指南

本文面向使用本 fork（`anseyuyin/leanclr-unity`）接入 DHE（Differential Hybrid Execution，差分混合执行）的工程开发者。DHE 依赖 CilForge 的 `diff` 子命令，官方 LeanAOT 不支持。

## 1. 概念与效果

DHE 用于在已经全量 AOT 的基线包上做代码热更：

- 基线包：热更模块（如 `Logic`）参与 AOT 编译，生成基线 AOT 代码，同时保留该模块的 stripped 快照用于生成差分。
- 热更包：发布与基线**程序集短名相同**的热更 DLL，并附带一份 `<Module>.dhe` 差分表。
- 运行时：先注册 `.dhe`，再 `Assembly.Load` 热更 DLL。未修改的方法映射回基线 AOT 代码继续执行；已修改或新增的方法走解释执行；`.dhe` 中的 token 映射保证基线 AOT 代码可以访问热更模块的新元数据。

限制（详见 CilForge `docs/03-leanaot-contract.md` §4.10）：

- 热更模块内的泛型方法实例一律解释执行。
- 字段布局变更按类型保守失效（包含引用类型字段依赖）。
- 非热更程序集的 AOT 代码对热更模块已变方法的直接调用不会重写；需要热更的改动应覆盖相关程序集，入口经运行时调用。

## 2. 工程配置

在 Unity 中打开 `Project Settings → LeanCLR`（配置文件 `ProjectSettings/LeanCLR.asset`）：

1. 开启 `Enable`。
2. 在 `Lean AOT Settings → Rule Files` 配置 `aot.xml`，保证热更模块被 AOT 编译。空规则文件（`<aot></aot>`）表示默认全部 AOT；若规则排除了该模块，需调整规则或通过 `Pgo Rule Files` 精确 include。
3. 在 `Lean AOT Settings → Lazy Loaded Assembly Names` 加入热更模块短名（如 `Logic`）。该列表中的程序集不写入 `global-metadata.dat`，但仍参与 AOT 编译。
4. **不要**把热更模块加入 `Hot Update Assembly Names`。该列表会把程序集从 Player 构建程序集列表中剔除，导致没有基线 AOT 代码和 stripped 快照，DHE 无法工作。
5. `Lazy Loaded Assembly Names` 与 `Hot Update Assembly Names` 不能包含同名程序集，否则构建报错。
6. 正式包关闭 `GC Settings → Enable GC Debug`（诊断用，开销大）。

说明：

- `Layout Validation` 与 `Enable Pgo Profile` 不是 DHE 必需项；其中 CilForge 目前仅接收这两个参数，不产生实际逻辑（PGO 的 runtime 采样宏除外）。
- 基线 DLL 必须来自与当前构建一致的 stripped 快照，否则 `.dhe` 与基线 token 对不上。

## 3. 生成差分表

### 前置

先对基线工程执行一次**全量 AOT 构建**。CilForge 在 AOT 生成时会把裁剪后的输入程序集快照写到：

```
Library/LeanCLR/ManagedStripped/<BuildTarget>/<Assembly>.dll
```

该文件是 `HotUpdateDiffCommand` 的默认基线来源。

### 方式一：Unity 菜单

`LeanCLR → Hot Update → Generate DHE Diff...`

选择热更 DLL 与输出目录，生成：

- `diff.json`：差分详情，仅用于排查，不随包发布；
- `<Module>.dhe`：运行时差分表，随热更 DLL 一起发布。

要求基线 DLL 与热更 DLL **短名一致**（如 `Logic.dll` vs `Logic.dll`）。

### 方式二：编辑器 API

```csharp
using LeanCLR.Commands;

// 默认基线：Library/LeanCLR/ManagedStripped/<BuildTarget>/<Assembly>.dll
HotUpdateDiffResult result = HotUpdateDiffCommand.GenerateDiffFromDefaultBaseline(
    hotfixDll: "path/to/hot/Logic.dll",
    outputDir: "path/to/output",
    assemblyName: "Logic");

// 或显式指定基线与热更 DLL
HotUpdateDiffCommand.GenerateDiff(
    baselineDll: "Library/LeanCLR/ManagedStripped/Android/Logic.dll",
    hotfixDll: "path/to/hot/Logic.dll",
    outputDir: "path/to/output");
```

### 方式三：batchmode / CI

```bash
Unity.exe -batchmode -nographics -quit \
  -projectPath <project> \
  -executeMethod LeanCLR.Commands.HotUpdateDiffCommand.GenerateFromEnv \
  -logFile Logs/dhe-diff.log
```

环境变量：

| 变量 | 是否必填 | 说明 |
|---|---|---|
| `LEANCLR_DIFF_HOTFIX` | 必填 | 热更 DLL 路径 |
| `LEANCLR_DIFF_OUT` | 必填 | 输出目录 |
| `LEANCLR_DIFF_BASELINE` | 可选 | 显式基线 DLL；不填则使用默认 `ManagedStripped` 快照 |
| `LEANCLR_DIFF_ASSEMBLY` | 可选 | 程序集短名；默认取热更 DLL 文件名 |
| `LEANCLR_GENERATOR` | 可选 | CilForge 生成器可执行文件路径；默认取本地安装副本或包内 `LeanCLR~/leanaot` |

生成器只使用 CilForge 产物（优先本地安装副本，其次包内 `LeanCLR~/leanaot` 下的 CilForge 版本），不会使用 `LeanAOT-official`。

## 4. 运行时接入

`<Module>.dhe` 与热更 DLL 的部署目录由业务决定（例如 `Application.persistentDataPath`）。**必须先注册差分表，再加载同名热更 DLL**：

```csharp
using System;
using System.IO;
using System.Reflection;

string dir = Application.persistentDataPath;
string dhePath = Path.Combine(dir, "Logic.dhe");
string dllPath = Path.Combine(dir, "Logic.dll.bytes");

byte[] dllBytes = File.ReadAllBytes(dllPath);

if (File.Exists(dhePath))
{
    string dheText = File.ReadAllText(dhePath);
    if (dheText.StartsWith("DHE1"))
    {
        // 1) 先注册 .dhe（.dhe 为 ASCII 文本，需完整传入）
        LeanCLR.Dhe.LoadRuntimeDiffText(dheText);
        // 2) 再加载与基线同短名的热更 DLL
        Assembly hotAssembly = Assembly.Load(dllBytes);
    }
}
```

说明：

- `.dhe` 是 ASCII 文本，以 `DHE1` 开头并包含 `module <name>`；缺失或格式错误时注册失败。
- 若没有热更文件，可按普通延迟加载流程加载基线 `StreamingAssets` 中的 DLL。
- 注册成功后，`LeanCLR.Dhe.IsHotModule("Logic")` 返回 `true`。

## 5. 观测与调试 API

托管入口位于 `Runtime/Dhe.cs`（`LeanCLR.Dhe`）：

| API | 说明 |
|---|---|
| `LoadRuntimeDiffText(string text)` | 解析并登记 `.dhe` 差分表，必须在加载热更 DLL 之前调用 |
| `IsHotModule(string moduleName)` | 判断模块是否已登记差分表 |
| `GetStats()` | 返回 `dhe-stats: module=Logic aot=<n> interp=<m> rate=<xx.x>%` 统计 |
| `GetTrace()` | 返回每条方法的绑定结果，如 `dhe-bind: AOT/INTERP Type::Method` |
| `ResetStats()` | 清空绑定统计与 trace，保留已登记的差分表 |

## 6. 常见问题

| 现象 | 原因 | 处理 |
|---|---|---|
| 生成 Diff 报基线不存在 | 尚未做全量 AOT 构建，或 `ManagedStripped/<BuildTarget>/<Assembly>.dll` 不存在 | 先按当前 BuildTarget 执行全量 AOT 构建，或通过 `LEANCLR_DIFF_BASELINE` 显式指定 |
| 生成 Diff 报短名不一致 | 基线与热更 DLL 程序集短名不同 | 保证同为 `Logic.dll` 这类同短名文件 |
| 生成 Diff 报 `diff` 不支持 | 包内 `LeanCLR~/leanaot` 是官方 LeanAOT 或版本过旧 | 按 CilForge `docs/08-repos-and-sync.md` 同步 CilForge 产物 |
| 运行时热更未生效 | 热更模块被配置进 `Hot Update Assembly Names`，或未列在 `Lazy Loaded Assembly Names` | 移到 `Lazy Loaded Assembly Names`，重新全量 AOT 构建 |
| token 对不上 / 元数据异常 | 热更 DLL 或 `.dhe` 与基线版本不匹配（基线 DLL 不是 stripped 快照或换了包） | 用同一基线构建重新生成 `.dhe`，两遍打包流程保证 token 一致 |
| 泛型方法未走 AOT | DHE 限制：热更模块内的泛型方法实例一律解释执行 | 属于预期行为 |
