param(
    [Parameter(Mandatory = $true)][int]$TargetPid,
    [Parameter(Mandatory = $true)][string]$OutputPath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

try {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;

public static class B580ThreadDump {
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint access, bool inheritHandle, int processId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr handle);

    [DllImport("dbghelp.dll", SetLastError = true)]
    private static extern bool MiniDumpWriteDump(IntPtr process, int processId, IntPtr file,
        uint dumpType, IntPtr exception, IntPtr userStreams, IntPtr callback);

    public static void Save(int processId, string path) {
        // PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE.
        IntPtr process = OpenProcess(0x450, false, processId);
        if (process == IntPtr.Zero)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "OpenProcess failed");
        try {
            using (FileStream file = new FileStream(path, FileMode.CreateNew, FileAccess.Write, FileShare.None)) {
                // Normal dump + unloaded modules + process/thread data + thread info.
                if (!MiniDumpWriteDump(process, processId, file.SafeFileHandle.DangerousGetHandle(),
                        0x1120, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero))
                    throw new Win32Exception(Marshal.GetLastWin32Error(), "MiniDumpWriteDump failed");
            }
        } finally {
            CloseHandle(process);
        }
    }
}
'@
    [B580ThreadDump]::Save($TargetPid, $OutputPath)
    exit 0
} catch {
    [Console]::Error.WriteLine($_.ToString())
    exit 1
}
