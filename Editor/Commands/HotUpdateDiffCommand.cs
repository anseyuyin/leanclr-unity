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
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;
using Debug = UnityEngine.Debug;

namespace LeanCLR.Commands
{
    /// <summary>
    /// Result of a Differential Hybrid Execution (DHE) diff generation.
    /// </summary>
    public sealed class HotUpdateDiffResult
    {
        public string BaselineDll;
        public string HotfixDll;
        public string OutputDir;
        public string ModuleName;
        public string DiffJsonPath;
        public string RuntimeDiffPath;
        public string GeneratorPath;
        public string Summary;
    }

    /// <summary>
    /// Editor-side hot-update diff generation built on the CilForge `diff` subcommand
    /// (DHE = Differential Hybrid Execution).
    ///
    /// It invokes the package's generator binary with:
    ///   diff &lt;baseline_dll&gt; &lt;hotfix_dll&gt; -o &lt;output_dir&gt;/diff.json --runtime-out &lt;output_dir&gt;/&lt;Module&gt;.dhe
    ///
    /// Baseline resolution:
    /// - explicit path, or
    /// - the stripped AOT input DLL snapshotted by the generator during a full AOT build at
    ///   Library/LeanCLR/ManagedStripped/&lt;BuildTarget&gt;/&lt;Assembly&gt;.dll
    ///   (written by CilForge via --leanaot-managed-stripped-duplicate-path).
    ///
    /// Batchmode entry (environment variables):
    ///   LEANCLR_DIFF_HOTFIX   required, hot-update assembly (.dll)
    ///   LEANCLR_DIFF_OUT      required, output directory for diff.json and &lt;Module&gt;.dhe
    ///   LEANCLR_DIFF_BASELINE optional, explicit baseline assembly (.dll)
    ///   LEANCLR_DIFF_ASSEMBLY optional, assembly short name for default baseline lookup
    ///   LEANCLR_GENERATOR     optional, explicit generator executable path
    /// </summary>
    public static class HotUpdateDiffCommand
    {
        public const string EnvHotfix = "LEANCLR_DIFF_HOTFIX";
        public const string EnvBaseline = "LEANCLR_DIFF_BASELINE";
        public const string EnvOutDir = "LEANCLR_DIFF_OUT";
        public const string EnvAssembly = "LEANCLR_DIFF_ASSEMBLY";
        public const string EnvGenerator = "LEANCLR_GENERATOR";

        private const string DiffFileName = "diff.json";

        /// <summary>
        /// Returns Library/LeanCLR/ManagedStripped/&lt;BuildTarget&gt;/&lt;Assembly&gt;.dll,
        /// where the generator snapshots the stripped AOT input assemblies.
        /// </summary>
        public static string GetDefaultBaselineDllPath(string assemblyName, BuildTarget? buildTarget = null)
        {
            string name = NormalizeAssemblyName(assemblyName);
            if (string.IsNullOrEmpty(name))
            {
                throw new ArgumentException("assemblyName is required", nameof(assemblyName));
            }

            BuildTarget target = buildTarget ?? EditorUserBuildSettings.activeBuildTarget;
            string dir = Settings.GetManagedStrippedDuplicatePath(target);
            if (!Path.IsPathRooted(dir))
            {
                dir = Path.GetFullPath(dir);
            }

            return Path.Combine(dir, name + ".dll");
        }

        /// <summary>
        /// Generates diff.json and &lt;Module&gt;.dhe using the stripped AOT baseline snapshot
        /// of the active build target.
        /// </summary>
        public static HotUpdateDiffResult GenerateDiffFromDefaultBaseline(
            string hotfixDll,
            string outputDir,
            string assemblyName = null,
            string generatorPath = null)
        {
            if (string.IsNullOrEmpty(hotfixDll))
            {
                throw new ArgumentException("hotfixDll is required", nameof(hotfixDll));
            }

            string hotfixFull = Path.GetFullPath(hotfixDll);
            if (!File.Exists(hotfixFull))
            {
                throw new FileNotFoundException("hot-update assembly not found: " + hotfixFull, hotfixFull);
            }

            string name = NormalizeAssemblyName(assemblyName);
            if (string.IsNullOrEmpty(name))
            {
                name = Path.GetFileNameWithoutExtension(hotfixFull);
            }

            string baseline = GetDefaultBaselineDllPath(name);
            if (!File.Exists(baseline))
            {
                throw new FileNotFoundException(
                    "baseline assembly not found: " + baseline +
                    ". Run a full AOT build for the active build target first so the generator snapshots " +
                    "the stripped AOT input DLLs, or pass baselineDll explicitly.", baseline);
            }

            return GenerateDiff(baseline, hotfixFull, outputDir, generatorPath);
        }

        /// <summary>
        /// Runs the generator `diff` subcommand on explicit baseline/hotfix assemblies.
        /// The two assemblies must have the same short name.
        /// </summary>
        public static HotUpdateDiffResult GenerateDiff(
            string baselineDll,
            string hotfixDll,
            string outputDir,
            string generatorPath = null)
        {
            if (string.IsNullOrEmpty(baselineDll)) throw new ArgumentException("baselineDll is required", nameof(baselineDll));
            if (string.IsNullOrEmpty(hotfixDll)) throw new ArgumentException("hotfixDll is required", nameof(hotfixDll));
            if (string.IsNullOrEmpty(outputDir)) throw new ArgumentException("outputDir is required", nameof(outputDir));

            string baselineFull = Path.GetFullPath(baselineDll);
            string hotfixFull = Path.GetFullPath(hotfixDll);
            if (!File.Exists(baselineFull))
            {
                throw new FileNotFoundException("baseline assembly not found: " + baselineFull, baselineFull);
            }
            if (!File.Exists(hotfixFull))
            {
                throw new FileNotFoundException("hot-update assembly not found: " + hotfixFull, hotfixFull);
            }

            string baselineName = Path.GetFileNameWithoutExtension(baselineFull);
            string hotfixName = Path.GetFileNameWithoutExtension(hotfixFull);
            if (!string.Equals(baselineName, hotfixName, StringComparison.OrdinalIgnoreCase))
            {
                throw new InvalidOperationException(
                    "baseline and hot-update assemblies must have the same short name: " +
                    baselineName + " vs " + hotfixName);
            }

            string outFull = Path.GetFullPath(outputDir);
            Directory.CreateDirectory(outFull);

            string diffJsonPath = Path.Combine(outFull, DiffFileName);
            string runtimeDiffPath = Path.Combine(outFull, hotfixName + ".dhe");
            DeleteIfExists(diffJsonPath);
            DeleteIfExists(runtimeDiffPath);

            string generator = ResolveGeneratorExecutable(generatorPath);
            string[] args =
            {
                "diff",
                baselineFull,
                hotfixFull,
                "-o",
                diffJsonPath,
                "--runtime-out",
                runtimeDiffPath,
            };

            var (exitCode, stdOut, stdErr) = RunProcess(generator, args, outFull);
            if (exitCode != 0)
            {
                string detail = !string.IsNullOrWhiteSpace(stdErr) ? stdErr.Trim() : (stdOut ?? string.Empty).Trim();
                throw new InvalidOperationException(
                    "generator diff failed (exit " + exitCode + "): " + generator +
                    Environment.NewLine + detail +
                    Environment.NewLine + "`diff` is a CilForge extension; make sure LeanCLR~/leanaot " +
                    "contains the CilForge build (LeanAOT-official is not supported).");
            }

            if (!File.Exists(diffJsonPath) || new FileInfo(diffJsonPath).Length == 0)
            {
                throw new InvalidOperationException("generator diff did not produce diff.json: " + diffJsonPath);
            }
            if (!File.Exists(runtimeDiffPath) || new FileInfo(runtimeDiffPath).Length == 0)
            {
                throw new InvalidOperationException("generator diff did not produce runtime diff table: " + runtimeDiffPath);
            }

            string moduleName = ParseRuntimeDiffModule(runtimeDiffPath);

            var result = new HotUpdateDiffResult
            {
                BaselineDll = baselineFull,
                HotfixDll = hotfixFull,
                OutputDir = outFull,
                ModuleName = moduleName,
                DiffJsonPath = diffJsonPath,
                RuntimeDiffPath = runtimeDiffPath,
                GeneratorPath = generator,
                Summary = (stdOut ?? string.Empty).Trim(),
            };

            Debug.Log(
                "[LeanCLR] hot update diff generated: module=" + result.ModuleName +
                " json=" + result.DiffJsonPath +
                " dhe=" + result.RuntimeDiffPath +
                " baseline=" + result.BaselineDll +
                " hotfix=" + result.HotfixDll +
                " generator=" + result.GeneratorPath +
                (string.IsNullOrEmpty(result.Summary) ? string.Empty : Environment.NewLine + result.Summary));
            return result;
        }

        /// <summary>
        /// Batchmode entry: reads LEANCLR_DIFF_* environment variables and exits with code 1 on failure.
        /// Usage:
        ///   Unity.exe -batchmode -nographics -quit -projectPath &lt;project&gt; \
        ///     -executeMethod LeanCLR.Commands.HotUpdateDiffCommand.GenerateFromEnv
        /// </summary>
        public static void GenerateFromEnv()
        {
            try
            {
                string hotfix = Environment.GetEnvironmentVariable(EnvHotfix);
                string outputDir = Environment.GetEnvironmentVariable(EnvOutDir);
                string baseline = Environment.GetEnvironmentVariable(EnvBaseline);
                string assemblyName = Environment.GetEnvironmentVariable(EnvAssembly);
                string generator = Environment.GetEnvironmentVariable(EnvGenerator);

                if (string.IsNullOrWhiteSpace(hotfix))
                {
                    throw new InvalidOperationException(EnvHotfix + " is not set");
                }
                if (string.IsNullOrWhiteSpace(outputDir))
                {
                    throw new InvalidOperationException(EnvOutDir + " is not set");
                }

                HotUpdateDiffResult result = string.IsNullOrWhiteSpace(baseline)
                    ? GenerateDiffFromDefaultBaseline(hotfix, outputDir, assemblyName, generator)
                    : GenerateDiff(baseline, hotfix, outputDir, generator);

                Debug.Log("[LeanCLR] GenerateFromEnv done: module=" + result.ModuleName + " dhe=" + result.RuntimeDiffPath);
            }
            catch (Exception e)
            {
                Debug.LogError("[LeanCLR] hot update diff failed: " + e);
                if (Application.isBatchMode)
                {
                    EditorApplication.Exit(1);
                }
                else
                {
                    throw;
                }
            }
        }

        [MenuItem("LeanCLR/Hot Update/Generate DHE Diff...", priority = 120)]
        public static void GenerateDiffMenu()
        {
            string baselineDir = Path.Combine(Path.GetFullPath(Settings.InstallRootDir), "ManagedStripped");
            string startDir = Directory.Exists(baselineDir) ? baselineDir : Path.GetFullPath(".");
            string hotfix = EditorUtility.OpenFilePanel("Select Hot-update Assembly", startDir, "dll");
            if (string.IsNullOrEmpty(hotfix))
            {
                return;
            }

            string defaultOut = Path.Combine(Path.GetFullPath(Settings.InstallRootDir), "HotUpdateDiff");
            Directory.CreateDirectory(defaultOut);
            string outDir = EditorUtility.OpenFolderPanel("Select Output Folder for diff.json and .dhe", defaultOut, "");
            if (string.IsNullOrEmpty(outDir))
            {
                return;
            }

            try
            {
                HotUpdateDiffResult result = GenerateDiffFromDefaultBaseline(hotfix, outDir);
                EditorUtility.DisplayDialog(
                    "LeanCLR DHE Diff",
                    "Module: " + result.ModuleName + "\nDHE: " + result.RuntimeDiffPath + "\nJSON: " + result.DiffJsonPath,
                    "OK");
            }
            catch (Exception e)
            {
                Debug.LogError("[LeanCLR] hot update diff failed: " + e);
                EditorUtility.DisplayDialog("LeanCLR DHE Diff Failed", e.Message, "OK");
            }
        }

        /// <summary>
        /// Resolves the CilForge-based generator executable:
        ///   1. explicit path argument
        ///   2. LEANCLR_GENERATOR environment variable
        ///   3. installed local copy (Library/LeanCLR/.../leanaot)
        ///   4. package copy (LeanCLR~/leanaot/&lt;platform&gt; then LeanCLR~/leanaot)
        /// The official reference binary (LeanAOT-official) is never selected.
        /// </summary>
        public static string ResolveGeneratorExecutable(string explicitPath = null)
        {
            if (!string.IsNullOrWhiteSpace(explicitPath))
            {
                string p = Path.GetFullPath(explicitPath);
                if (!File.Exists(p))
                {
                    throw new FileNotFoundException("generator executable not found: " + p, p);
                }
                return p;
            }

            string envPath = Environment.GetEnvironmentVariable(EnvGenerator);
            if (!string.IsNullOrWhiteSpace(envPath))
            {
                string p = Path.GetFullPath(envPath);
                if (!File.Exists(p))
                {
                    throw new FileNotFoundException("generator executable not found (" + EnvGenerator + "): " + p, p);
                }
                return p;
            }

            string exeSuffix = GetExecutableSuffix();
            var candidates = new List<string>();
            string fileName = "LeanAOT" + exeSuffix;
            string legacyFileName = "leanaot" + exeSuffix;

            // Installed local copy (actually used during builds).
            candidates.Add(Path.Combine(Settings.LocalLeanAotDir, legacyFileName));
            candidates.Add(Path.Combine(Settings.LocalLeanAotDir, fileName));
            candidates.Add(Path.Combine(Settings.LocalLeanAotDir, LocalInstaller.PlatformDirName, fileName));

            // Package copy.
            string packageLeanAotDir = ResolvePackageLeanAotDir();
            if (!string.IsNullOrEmpty(packageLeanAotDir))
            {
                string platformDir = Path.Combine(packageLeanAotDir, LocalInstaller.PlatformDirName);
                candidates.Add(Path.Combine(platformDir, fileName));
                candidates.Add(Path.Combine(platformDir, legacyFileName));
                candidates.Add(Path.Combine(packageLeanAotDir, fileName));
                candidates.Add(Path.Combine(packageLeanAotDir, legacyFileName));
            }

            foreach (string candidate in candidates)
            {
                if (File.Exists(candidate) &&
                    candidate.IndexOf("official", StringComparison.OrdinalIgnoreCase) < 0)
                {
                    return Path.GetFullPath(candidate);
                }
            }

            throw new FileNotFoundException(
                "CilForge generator executable not found. Searched:" + Environment.NewLine +
                string.Join(Environment.NewLine, candidates.ConvertAll(c => "  " + c)) +
                Environment.NewLine +
                "Build CilForge (`cargo build --release`) and sync LeanCLR~/leanaot per docs/08-repos-and-sync.md, " +
                "or set " + EnvGenerator + ".");
        }

        private static string ResolvePackageLeanAotDir()
        {
            try
            {
                var packageInfo = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(HotUpdateDiffCommand).Assembly);
                if (!string.IsNullOrEmpty(packageInfo?.resolvedPath))
                {
                    string dir = Path.Combine(packageInfo.resolvedPath, "LeanCLR~", "leanaot");
                    if (Directory.Exists(dir))
                    {
                        return Path.GetFullPath(dir);
                    }
                }
            }
            catch
            {
                // Fall back to the virtual package path below.
            }

            string fallback = Path.GetFullPath(Settings.LeanAOTPathInPackage);
            return Directory.Exists(fallback) ? fallback : null;
        }

        private static string NormalizeAssemblyName(string raw)
        {
            if (string.IsNullOrWhiteSpace(raw))
            {
                return null;
            }

            string name = raw.Trim();
            if (name.EndsWith(".dll", StringComparison.OrdinalIgnoreCase))
            {
                name = name.Substring(0, name.Length - 4);
            }
            return name;
        }

        private static string GetExecutableSuffix()
        {
#if UNITY_EDITOR_WIN
            return ".exe";
#else
            return string.Empty;
#endif
        }

        private static void DeleteIfExists(string path)
        {
            if (File.Exists(path))
            {
                File.Delete(path);
            }
        }

        private static (int ExitCode, string StdOut, string StdErr) RunProcess(string program, string[] args, string workingDir)
        {
            var quoted = new string[args.Length];
            for (int i = 0; i < args.Length; i++)
            {
                quoted[i] = QuoteArgument(args[i]);
            }
            string argsText = string.Join(" ", quoted);

            var psi = new ProcessStartInfo
            {
                FileName = program,
                Arguments = argsText,
                WorkingDirectory = workingDir,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8,
                StandardErrorEncoding = Encoding.UTF8,
            };

            Debug.Log("[LeanCLR] run generator => " + program + " " + argsText);

            var stdOut = new StringBuilder();
            var stdErr = new StringBuilder();
            using (var process = new Process { StartInfo = psi })
            {
                process.OutputDataReceived += (sender, e) =>
                {
                    if (e.Data != null) stdOut.AppendLine(e.Data);
                };
                process.ErrorDataReceived += (sender, e) =>
                {
                    if (e.Data != null) stdErr.AppendLine(e.Data);
                };

                process.Start();
                process.BeginOutputReadLine();
                process.BeginErrorReadLine();
                process.WaitForExit();
                return (process.ExitCode, stdOut.ToString(), stdErr.ToString());
            }
        }

        /// <summary>
        /// Quotes one process argument following the Windows/MSVC command-line rules.
        /// </summary>
        private static string QuoteArgument(string arg)
        {
            if (string.IsNullOrEmpty(arg))
            {
                return "\"\"";
            }
            if (arg.IndexOfAny(new[] { ' ', '\t', '\n', '\v', '"' }) < 0)
            {
                return arg;
            }

            var sb = new StringBuilder();
            sb.Append('"');
            int backslashes = 0;
            foreach (char c in arg)
            {
                if (c == '\\')
                {
                    backslashes++;
                    continue;
                }
                if (c == '"')
                {
                    sb.Append('\\', backslashes * 2 + 1);
                    sb.Append('"');
                    backslashes = 0;
                    continue;
                }
                if (backslashes > 0)
                {
                    sb.Append('\\', backslashes);
                    backslashes = 0;
                }
                sb.Append(c);
            }
            if (backslashes > 0)
            {
                sb.Append('\\', backslashes * 2);
            }
            sb.Append('"');
            return sb.ToString();
        }

        private static string ParseRuntimeDiffModule(string runtimeDiffPath)
        {
            string[] lines = File.ReadAllLines(runtimeDiffPath, Encoding.ASCII);
            if (lines.Length == 0 || !string.Equals(lines[0].Trim(), "DHE1", StringComparison.Ordinal))
            {
                throw new InvalidOperationException("invalid runtime diff table (missing DHE1 header): " + runtimeDiffPath);
            }

            const string modulePrefix = "module ";
            foreach (string raw in lines)
            {
                string line = raw.Trim();
                if (line.StartsWith(modulePrefix, StringComparison.Ordinal))
                {
                    string module = line.Substring(modulePrefix.Length).Trim();
                    if (!string.IsNullOrEmpty(module))
                    {
                        return module;
                    }
                }
            }

            throw new InvalidOperationException("invalid runtime diff table (missing module line): " + runtimeDiffPath);
        }
    }
}
