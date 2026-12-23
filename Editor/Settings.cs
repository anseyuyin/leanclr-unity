// Copyright 2026 Code Philosophy
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

using System;
using System.IO;
using System.Runtime.InteropServices;
using UnityEditor;
using UnityEditorInternal;
using UnityEngine;

namespace LeanCLR
{
    [Serializable]
    public class LeanAOTSettings
    {
        [Tooltip("开启后，生成器额外执行托管类型布局校验，尽早发现托管与原生结构体布局不匹配（仅官方 LeanAOT 生效；当前 CilForge 仅接收 --leanaot-enable-layout-validation，不产生实际校验逻辑）。")]
        public bool layoutValidation;

        [Tooltip("开启 PGO 采样：向生成器传 --leanaot-enable-pgo-profile=1，并定义运行时编译宏 LEANCLR_PGO_PROFILE=1，统计方法调用次数与开销；采样用包开启，正式包建议关闭。")]
        public bool enablePgoProfile;

        [Tooltip("AOT 规则文件列表（aot.xml，相对 Unity 工程根或绝对路径），对应 --leanaot-aot-rule-file；文件不存在会令构建失败。空规则文件表示默认全部 AOT。")]
        public string[] ruleFiles;

        [Tooltip("PGO include 规则文件列表（相对 Unity 工程根或绝对路径），对应 --leanaot-pgo-rule-file；命中方法即使被 aot.xml 排除也会强制 AOT；文件不存在会令构建失败。")]
        public string[] pgoRuleFiles;

        [Tooltip("延迟加载程序集短名列表：不写入 global-metadata.dat，但仍参与 AOT 编译。DHE 热更模块也必须列在这里（作为基线 AOT 模块，全量 AOT 构建会在 Library/LeanCLR/ManagedStripped/<BuildTarget>/<Assembly>.dll 留下 diff 基线），运行时先注册 .dhe 再手动 Assembly.Load 同名热更 DLL。不能与 Hot Update Assembly Names 重名。")]
        public string[] lazyLoadedAssemblyNames;
    }

    public enum GCMode
    {
        [Tooltip("MarkSweep GC：精确标记-清除，会回收不可达对象（对应 -DLEANCLR_GC_MARK_SWEEP=1）")]
        MarkSweep = 0,
        [Tooltip("Zero GC：只分配不回收的 bump allocator，分配快但内存只涨不降（对应 -DLEANCLR_GC_ZERO_GC=1）")]
        Zero = 1,
    }

    [Serializable]
    public class GCSettings
    {
        [Tooltip("GC 模式")]
        public GCMode mode;

        [Tooltip("开启 GC 诊断：记录分配点并隔离回收对象，用于排查 use-after-free / 泄漏；开销大，正式包必须关闭（对应 -DLEANCLR_GC_DEBUG=1）。")]
        public bool enableGCDebug;
    }

    [Serializable]
    public class HotUpdateSettings
    {
        [Tooltip("常规热更程序集短名列表：直接从 Player 构建程序集列表剔除、不参与 AOT，运行时再加载。注意：不是 DHE 热更模块；DHE 基线模块请配置在 Lazy Loaded Assembly Names。不能与 Lazy Loaded Assembly Names 重名。")]
        public string[] hotUpdateAssemblyNames;
    }

    public class Settings : ScriptableObject
    {
        [Tooltip("开启 LeanCLR 集成（关闭后不替换 IL2CPP，也不注入任何 AOT / GC 编译配置）")]
        public bool enable = true;

        [Tooltip("Lean AOT 设置")]
        public LeanAOTSettings leanAOTSettings;

        [Tooltip("热更新设置")]
        public HotUpdateSettings hotUpdateSettings;

        [Tooltip("GC 设置")]
        public GCSettings gcSettings;

        private static Settings s_Instance;

        public static Settings Instance
        {
            get
            {
                if (!s_Instance)
                {
                    LoadOrCreate();
                }
                return s_Instance;
            }
        }

        public static bool EnableForCurrentBuildTarget
        {
            get
            {
                if (!Instance.enable)
                {
                    return false;
                }
                // #if UNITY_WEBGL || UNITY_WEIXINMINIGAME
                return true;
                // #else
                //                 return false;
                // #endif
            }
        }

        public static string InstallRootDir => Path.GetFullPath($"Library/LeanCLR");

        public static string GetPreservedLinkXmlPath()
        {
            return Path.GetFullPath($"{LeanCLRDataPathInPackage}/link.xml");
        }

        public static string SettingsPath => "ProjectSettings/LeanCLR.asset";

        public static string PackageName => "com.code-philosophy.leanclr";

        public static string LeanCLRDataPathInPackage => $"Packages/{PackageName}/LeanCLR~";

        public static string LeanCLRRuntimeCppPathInPackage => $"{LeanCLRDataPathInPackage}/runtime";

        public static string LeanAOTPathInPackage => $"{LeanCLRDataPathInPackage}/leanaot";

        public static string LocalIl2CppDataPath => $"{InstallRootDir}/LocalIl2CppData-{Application.platform}";

        public static string GetManagedStrippedDuplicatePath(BuildTarget buildTarget) => $"{InstallRootDir}/ManagedStripped/{buildTarget}";

        public static string GetCompileDllOutputPath(BuildTarget buildTarget) => $"{InstallRootDir}/CompileDlls/{buildTarget}";

        public static string LocalIl2CppPath => $"{LocalIl2CppDataPath}/il2cpp";

        public static string LocalLibil2cppPath => $"{LocalIl2CppPath}/libil2cpp";

        public static string LocalIl2CppBuildPath => $"{LocalIl2CppPath}/build";

        public static string LocalIl2CppDeployPath => $"{LocalIl2CppBuildPath}/deploy";

        public static string LocalIl2CppToolPath
        {
            get
            {
#if UNITY_2021_1_OR_NEWER
            return LocalIl2CppDeployPath;
#elif UNITY_2020_1_OR_NEWER
            return $"{LocalIl2CppDeployPath}/netcoreapp3.1";
#else
#if UNITY_EDITOR_WIN
            return $"{LocalIl2CppDeployPath}/net471";
#else
            return $"{LocalIl2CppDeployPath}/il2cppcore";
#endif
#endif
            }
        }

        public static string Il2CppProxyDir => $"{LeanCLRDataPathInPackage}/il2cppproxy/";

        public static string LocalLeanAotDir => $"{LocalIl2CppToolPath}/leanaot";

        private static Settings LoadOrCreate()
        {
            string filePath = SettingsPath;
            var arr = InternalEditorUtility.LoadSerializedFileAndForget(filePath);
            //Debug.Log($"typeof arr:{arr?.GetType()} arr[0]:{(arr != null && arr.Length > 0 ? arr[0].GetType(): null)}");

            if (arr != null && arr.Length > 0 && arr[0] is Settings obfuzSettings)
            {
                s_Instance = obfuzSettings;
            }
            else
            {
                s_Instance = s_Instance ?? CreateInstance<Settings>();
            }
            return s_Instance;
        }

        public static void Save()
        {
            if (!s_Instance)
            {
                return;
            }

            string filePath = SettingsPath;
            string directoryName = Path.GetDirectoryName(filePath);
            Directory.CreateDirectory(directoryName);
            UnityEngine.Object[] obj = new Settings[1] { s_Instance };
            InternalEditorUtility.SaveToSerializedFileAndForget(obj, filePath, true);
        }
    }
}
