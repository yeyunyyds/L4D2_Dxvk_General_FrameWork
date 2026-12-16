// SPDX-License-Identifier: MIT
// Stand-ins used only by test_positive_win.py. Never distributed in the bin ZIP.
using System;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Threading;

internal static class C18Fixture {
 static string Nonce = Environment.GetEnvironmentVariable("LDGF_C18_LAUNCH");
 static string Result { get { return Path.Combine("bin","C18-"+Nonce+".json"); } }
 static string Identity(string role) {
  using (var self=Process.GetCurrentProcess()) {
   return String.Format(CultureInfo.InvariantCulture,
     "LDGF_C18_START launch={0} role={1} pid={2} created_ft={3} module_sha256={4}",
     Nonce,role,self.Id,self.StartTime.ToUniversalTime().ToFileTimeUtc(),
     Environment.GetEnvironmentVariable("C18_FIXTURE_"+role.ToUpperInvariant()));
  }
 }
 static int Main(string[] args) {
  if (String.IsNullOrEmpty(Nonce)||Nonce.Length!=32) return 2;
  var host=Path.Combine("bin",".l4d2bridge","L4D2Bridge64.exe");
  var since=Stopwatch.StartNew();
  if (String.Equals(Path.GetFileName(Process.GetCurrentProcess().MainModule.FileName),
                    Path.GetFileName(host), StringComparison.OrdinalIgnoreCase)) {
   var hostPath=Path.Combine("bin",".l4d2bridge","HostPlugins","LDGFHost.log");
   File.WriteAllLines(hostPath,new[]{
    Identity("host"),"LDGF_C16_WINDOW_ARM",
    "LDGF_C18_RX launch="+Nonce+" epoch=3 serial=9 uid=10"
   });
   using (var map=MemoryMappedFile.CreateNew(@"Local\LDGF-C16-"+Process.GetCurrentProcess().Id,1136))
   using (var view=map.CreateViewAccessor()) {
    view.Write(32,1);view.Write(584,1);view.Write(0,1);
    while (since.ElapsedMilliseconds<55000) {
     if (File.Exists(Result)&&Directory.GetFiles("bin","C16-*.bin").Length==1) return 0;
     Thread.Sleep(50);
    }
   }
   return 3;
  }
  if (Array.IndexOf(args,"-vulkan")<0 || Array.IndexOf(args,"-insecure")<0 ||
       Array.IndexOf(args,"-windowed")<0) return 5;
  File.WriteAllLines(Path.Combine("bin","neko","plugins","LDGFF7Stage.log"), new[]{
   Identity("f7"),
   "LDGF_C18_SEND launch="+Nonce+" kind=first stage=type8_submit returned=1 hr=00000000 epoch=3 serial=9 attempted=1 sent=1 failed=0"
  });
  using (var child=Process.Start(new ProcessStartInfo(Path.GetFullPath(host)) {
   UseShellExecute=false,WorkingDirectory=Environment.CurrentDirectory })) {
   if (!child.WaitForExit(60000)) { child.Kill();return 4; }
   return child.ExitCode;
  }
 }
}
