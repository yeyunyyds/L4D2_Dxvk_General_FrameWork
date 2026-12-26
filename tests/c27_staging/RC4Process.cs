// Windows CI parent executable. The Host derives its diagnostic root from its parent image.
using System;
using System.IO;
using System.Diagnostics;
using System.Threading;
using System.Security.Cryptography;
using System.Collections.Generic;

class RC4Process {
    static string Hash(string path) {
        using (var file = File.OpenRead(path))
        using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(file)).Replace("-", "");
    }
    static string ReadLog(string path) {
        if (!File.Exists(path)) return "";
        using (var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
        using (var r = new StreamReader(f)) return r.ReadToEnd();
    }
    static int Main(string[] args) {
        string mode = args[0], root = AppDomain.CurrentDomain.BaseDirectory;
        string id = Guid.NewGuid().ToString("D"), exe = Path.Combine(root, "L4D2Bridge64.exe");
        string file = Path.Combine(root, "L4D2BridgeLogs", id, "bridge-host-x64.log");
        var start = new ProcessStartInfo(exe, id + " " + File.ReadAllText(Path.Combine(root,"rc4-build-id.txt")).Trim()) {
            WorkingDirectory = root, UseShellExecute = false, CreateNoWindow = true
        };
        using (var host = Process.Start(start)) {
            bool reached = false, active = false, unavailable = false, mapped = false;
            bool timedOut = false, examined = false;
            try {
                var clock = Stopwatch.StartNew();
                while (clock.ElapsedMilliseconds < 15000) {
                    string log = ReadLog(file);
                    reached = log.Contains("Server started up, waiting for connection from client");
                    active = log.Contains("LDB_HOST_EXTENSION V1 active");
                    unavailable = log.Contains("LDB_HOST_EXTENSION unavailable");
                    if (reached || host.HasExited) break;
                    Thread.Sleep(100);
                }
                timedOut = !reached && !host.HasExited;
                if (!host.HasExited) {
                    foreach (ProcessModule mod in host.Modules) {
                        if (String.Equals(mod.ModuleName,"LDBHostExtension.dll",StringComparison.OrdinalIgnoreCase))
                            mapped = String.Equals(Path.GetFullPath(mod.FileName),Path.Combine(root,"HostPlugins","LDBHostExtension.dll"),StringComparison.OrdinalIgnoreCase);
                        Console.WriteLine("RC4_MODULE mode={0} name={1} sha256={2}",mode,mod.ModuleName,Hash(mod.FileName));
                    }
                    examined = true;
                }
            } finally {
                if (!host.HasExited) {
                    var kill = new ProcessStartInfo("taskkill.exe","/PID " + host.Id + " /T /F") { UseShellExecute=false,CreateNoWindow=true };
                    using (var cleanup=Process.Start(kill)) cleanup.WaitForExit(5000);
                    if (!host.WaitForExit(5000)) { host.Kill(); host.WaitForExit(5000); }
                }
            }
            string finalLog = ReadLog(file);
            Console.WriteLine("RC4_VERSION mode={0} rejected={1}",mode,finalLog.Contains("version numbers do not match"));
            foreach (var line in finalLog.Split('\n'))
                if (line.Contains("Project build: ")) Console.WriteLine("RC4_HOST_BUILD " + line.Substring(line.IndexOf("Project build: ")).Trim());
            bool guid = finalLog.IndexOf("Launched server with GUID " + id,StringComparison.OrdinalIgnoreCase)>=0;
            bool expected = mode=="enabled" ? active && mapped && !unavailable :
                mode=="missing" ? unavailable && !active && !mapped : !unavailable && !active && !mapped;
            Console.WriteLine("RC4_CASE mode={0} pid={1} session={2} guid_match={3} post_init_handshake_wait={4} active={5} unavailable={6} modules_read={7} exact_dll_mapped={8} deadline_expired={9} exit={10}",
                mode,host.Id,id,guid,reached,active,unavailable,examined,mapped,timedOut,host.ExitCode);
            string pluginLog=ReadLog(Path.Combine(root,"HostPlugins","LDGFHost.log"));
            bool expectedLog=mode=="enabled" ? pluginLog.Contains("LDGF_C27_BOOT status=requested ") &&
                pluginLog.Contains("LDGF_C03_NATIVE_V2_SINGLETON_CONFIG schema=1 enabled=1 ") : pluginLog.Length==0;
            Console.WriteLine("RC4_CONFIG mode={0} expected={1} host_start_only=1",mode,expectedLog);
            return expectedLog && guid && reached && expected && examined && !timedOut ? 0 : 2;
        }
    }
}
