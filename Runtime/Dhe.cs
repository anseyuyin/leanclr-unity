using System.Runtime.CompilerServices;

namespace LeanCLR
{
    /// <summary>
    /// Runtime entry points for Differential Hybrid Execution (DHE).
    /// The diff table is produced by `cilforge diff --runtime-out <module>.dhe` and must be
    /// registered before the hot-update assembly is loaded.
    /// </summary>
    public static class Dhe
    {
        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void LoadRuntimeDiffText(string text);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern bool IsHotModule(string moduleName);

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern string GetStats();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern string GetTrace();

        [MethodImpl(MethodImplOptions.InternalCall)]
        public static extern void ResetStats();
    }
}
