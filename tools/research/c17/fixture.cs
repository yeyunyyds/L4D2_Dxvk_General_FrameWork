using System;
using System.Diagnostics;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Threading;
class Fixture {
  static void Log(string path, string data) {
    Directory.CreateDirectory(Path.GetDirectoryName(path));
    File.WriteAllText(path, data);
  }
  static int Main() {
    var mode=Environment.GetEnvironmentVariable("C17_FIXTURE_MODE");
    var root=Directory.GetCurrentDirectory();
    var host=Path.Combine(root,@"bin\.l4d2bridge\L4D2Bridge64.exe");
    if (Process.GetCurrentProcess().ProcessName.Equals("left4dead2",StringComparison.OrdinalIgnoreCase)) {
      if (mode!="stale")
        Log(Path.Combine(root,@"bin\neko\plugins\LDGFF7Stage.log"),
            "LDGF_F7_PREHUD_CONFIG schema=1 enabled=1 private=C:\\Users\\Sensitive\n"+
            "LDGF_F7_INTERNAL_READY hook=postcall\nLDGF_F7_PREHUD_HOOK schema=1 installed=1\n");
      var child=Process.Start(new ProcessStartInfo(host) { UseShellExecute=false, WorkingDirectory=root,
                                                            CreateNoWindow=true });
      child.WaitForExit();
      Thread.Sleep(800);
      return 0;
    }
    Log(Path.Combine(root,@"bin\.l4d2bridge\HostPlugins\LDGFHost.log"),
       "LDGF_F7_CONTINUOUS_CONFIG schema=2 enabled=1\nLDGF_F7_ASYNC_GPU_CONFIG schema=1 enabled=1\n"+
       "LDGF_C03_PREHUD_CONFIG schema=1 enabled=1\nLDGF_C03_DISPLAY_RESIDUAL_CONFIG schema=1 enabled=1\n"+
       "LDGF_C16_WINDOW_ARM device=1 generation=2 epoch=7 after_serial=3 present_uid=27 allowance=8\n"+
       "LDGF_F7_ASYNC_GPU_READY schema=1 device=1 generation=2 epoch=7 serial=4 stage_uid=30 present_uid=31 "+
       "copy_fenced=1 dxvk_return_fenced=1 original_present_ok=1 private=C:\\Users\\Sensitive\n");
    if (mode=="early" || mode=="stale") {
      Thread.Sleep(900);
      return 0;
    }
    Thread.Sleep(900); // Arm precedes creation of the mailbox object.
    using (var page=MemoryMappedFile.CreateNew("Local\\LDGF-C16-"+Process.GetCurrentProcess().Id,1136))
    using (var view=page.CreateViewAccessor()) {
      view.Write(4,1); view.Write(8,2); view.Write(12,7); view.Write(16,30); view.Write(20,31); view.Write(24,4L);
      for (int i=0;i<2;i++){
        int off=32+i*552;
        view.Write(off+4,64); view.Write(off+8,64); view.Write(off+12,i==0?97:44);
        view.Write(off+16,32+i); view.Write(off+28,64); view.Write(off+32,64); view.Write(off+36,1);
      }
      view.Write(32,1); view.Write(0,1);
      Thread.Sleep(500); // An already opened mapping first has only one row.
      if (mode!="partial") view.Write(584,1);
      Thread.Sleep(mode=="partial"?10000:2400);
    }
    return 0;
  }
}
