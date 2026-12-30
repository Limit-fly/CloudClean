// SPDX-License-Identifier: GPL-3.0-only
// Disposable previous-version fixture. It does not install files itself.
using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Threading;
#if BROKEN
[assembly: AssemblyFileVersion(LabVersion.Number+".0")]
#else
[assembly: AssemblyFileVersion("1.3.99.0")]
#endif
class LabHost {
    static int Main(string[] args) {
#if BROKEN
        return 42; // Simulate a new build crashing before its first window is shown.
#else
        string root = AppDomain.CurrentDomain.BaseDirectory;
        if (!File.Exists(Path.Combine(root,"fixture.txt"))) return 1;
        if (args.Length == 2 && args[0] == "--update-rollback") {
            File.WriteAllText(Path.Combine(root,"restored"),args[1]);
            return 0;
        }
        string stage = Directory.GetDirectories(root,".cc-update-*")[0];
        var p = Process.Start(new ProcessStartInfo(Path.Combine(stage,"CloudClean.Update.exe"),
            Process.GetCurrentProcess().Id+" "+args[0]+" "+LabVersion.Number) { WorkingDirectory=stage,UseShellExecute=false });
        File.WriteAllText(Path.Combine(root,"helper.pid"),p.Id.ToString());
        for (int i=0;i<450;i++) {
            if (p.HasExited) return p.ExitCode;
            if (File.Exists(Path.Combine(stage,"ready"))) {
                File.WriteAllText(Path.Combine(stage,"go"),"");
                return 0;
            }
            Thread.Sleep(100);
        }
        return 2;
#endif
    }
}
