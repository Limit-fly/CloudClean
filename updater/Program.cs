// SPDX-License-Identifier: GPL-3.0-only
// Standalone .NET Framework helper. No Qt DLL is loaded while the old installation is replaced.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

internal static class Program
{
    const string App = "CloudClean.exe";
    const string Helper = "CloudClean.Update.exe";
    static readonly string Stage = AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\');
    static readonly string Root = Path.GetDirectoryName(Stage);
    static readonly string Incoming = Path.Combine(Stage, "incoming");
    static readonly string Backup = Path.Combine(Stage, "backup");
    static readonly string Token = Path.GetFileName(Stage).Replace(".cc-update-","").Split('-')[0];
    static readonly List<string> Files = new List<string>();
    static readonly List<string> Applied = new List<string>();
    static readonly HashSet<string> Added = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
    static readonly string[] Required = {App, Helper, "Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll",
        "Qt6Network.dll", "Qt6Svg.dll", @"platforms\qwindows.dll", @"tls\qschannelbackend.dll",
        @"imageformats\qico.dll", @"imageformats\qjpeg.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll"};

    static void Check(bool condition) { if (!condition) throw new InvalidDataException(); }
    static void Mark(string name, string value)
    {
        string file = Path.Combine(Stage,name);
        File.WriteAllText(file + ".tmp", value, new UTF8Encoding(false));
        File.Move(file + ".tmp",file);
    }

    // Only managed distribution files may be replaced, never arbitrary user files in a portable folder.
    static string Relative(string name)
    {
        name = name.Replace('\\','/');
        Check(name.StartsWith("CloudClean/", StringComparison.Ordinal));
        string rel = name.Substring(11);
        Check(rel.Length > 0 && rel.Length < 180);
        foreach (string part in rel.Split('/')) {
            Check(Regex.IsMatch(part,@"\A[a-zA-Z0-9_+.-]+\z") && !part.EndsWith(".") &&
                !Regex.IsMatch(part,@"^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\.|$)",RegexOptions.IgnoreCase));
        }
        Check(Array.IndexOf(Required,rel.Replace('/','\\')) >= 0 ||
            rel == "LICENSE" || rel == "THIRD_PARTY.md" || rel.StartsWith("licenses/") ||
            Regex.IsMatch(rel,@"^(generic|iconengines|imageformats|networkinformation|platforms|styles|tls)/q[\w-]+\.dll$"));
        return rel.Replace('/','\\');
    }

    static void Plain(string path)
    {
        // Reject links/junctions in the installation, including ancestors of the target.
        for (string p = path; !String.IsNullOrEmpty(p); p = Path.GetDirectoryName(p)) {
            try { Check((File.GetAttributes(p) & FileAttributes.ReparsePoint) == 0); }
            catch (FileNotFoundException) { }
            catch (DirectoryNotFoundException) { }
        }
    }

    static void Extract(string digest, string version)
    {
        string zip = Path.Combine(Stage,"package.zip");
        Plain(zip);
        Check(!Directory.Exists(Incoming) && !Directory.Exists(Backup));
        Directory.CreateDirectory(Incoming);
        Directory.CreateDirectory(Backup);
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        long total = 0;
        // Hash and unpack using the same non-writable handle.
        using (FileStream input = new FileStream(zip,FileMode.Open,FileAccess.Read,FileShare.Read))
        using (SHA256 sha = SHA256.Create()) {
            Check(input.Length <= 256L*1024*1024 &&
                  BitConverter.ToString(sha.ComputeHash(input)).Replace("-","").Equals(digest,StringComparison.OrdinalIgnoreCase));
            input.Position = 0;
            using (var archive = new ZipArchive(input,ZipArchiveMode.Read)) {
                Check(archive.Entries.Count <= 512);
                byte[] buffer = new byte[65536];
                foreach (var entry in archive.Entries) {
                    if (entry.FullName.EndsWith("/") && entry.Length == 0) continue; // Never create explicit ZIP paths.
                    string rel = Relative(entry.FullName);
                    Check(seen.Add(rel) && entry.Length <= 128L*1024*1024);
                    string file = Path.Combine(Incoming,rel);
                    Plain(file);
                    Plain(Path.Combine(Root,rel));
                    Directory.CreateDirectory(Path.GetDirectoryName(file));
                    using (Stream contents = entry.Open())
                    using (var output = new FileStream(file,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
                        int n;
                        while ((n = contents.Read(buffer,0,buffer.Length)) > 0) {
                            total += n;
                            Check(total <= 512L*1024*1024 && output.Length + n <= entry.Length);
                            output.Write(buffer,0,n);
                        }
                        Check(output.Length == entry.Length);
                        output.Flush(true);
                    }
                    if (rel != App) Files.Add(rel);
                }
            }
        }
        foreach (string name in Required) Check(seen.Contains(name));
        string next = FileVersionInfo.GetVersionInfo(Path.Combine(Incoming,App)).FileVersion;
        string old = FileVersionInfo.GetVersionInfo(Path.Combine(Root,App)).FileVersion;
        Check(next == version + ".0" && new Version(next) > new Version(old));
        Files.Add(App); // Install the entry point last.
    }

    static void Replace()
    {
        foreach (string rel in Files) {
            string dest = Path.Combine(Root,rel);
            string src = Path.Combine(Incoming,rel);
            string saved = Path.Combine(Backup,rel);
            Plain(src); Plain(dest); Plain(saved);
            Directory.CreateDirectory(Path.GetDirectoryName(dest));
            if (File.Exists(dest)) {
                Directory.CreateDirectory(Path.GetDirectoryName(saved));
                File.Replace(src,dest,saved);
            } else {
                File.Move(src,dest);
                Added.Add(rel);
            }
            Applied.Add(rel);
        }
    }

    static bool Restore()
    {
        // Restore only entries successfully committed by this transaction, in reverse order.
        for (int i=Applied.Count-1; i>=0; i--) {
            string rel = Applied[i];
            string dest = Path.Combine(Root,rel);
            string saved = Path.Combine(Backup,rel);
            bool restored = false;
            for (int retry=0; retry<20 && !restored; retry++) {
                try {
                    Plain(dest); Plain(saved);
                    if (Added.Contains(rel)) File.Delete(dest);
                    else if (File.Exists(dest)) File.Replace(saved,dest,null);
                    else File.Move(saved,dest);
                    restored = true;
                } catch (IOException) { Thread.Sleep(250); }
                  catch (UnauthorizedAccessException) { Thread.Sleep(250); }
            }
            if (!restored) return false;
        }
        return true;
    }

    static Process Start(string option)
    {
        return Process.Start(new ProcessStartInfo(Path.Combine(Root,App),option+" "+Token) {
            UseShellExecute=false, WorkingDirectory=Root });
    }

    static bool Healthy()
    {
        bool created;
        using (var ready = new EventWaitHandle(false,EventResetMode.ManualReset,@"Local\CloudClean-"+Token,out created)) {
            Check(created);
            using (var child = Start("--update-health")) {
                for (int i=0; i<225 && !child.HasExited; i++) {
                    if (ready.WaitOne(200) && !child.WaitForExit(1500)) return true;
                }
                // Only the failed child we just launched may be stopped, never another instance.
                if (!child.HasExited) { child.Kill(); child.WaitForExit(10000); }
                return false;
            }
        }
    }

    // Never recursively delete the installation or a caller-supplied directory.
    static void Cleanup()
    {
        foreach (string folder in new [] { Backup, Incoming }) {
            foreach (string rel in Files) {
                string file = Path.Combine(folder,rel);
                Plain(file);
                if (File.Exists(file)) File.Delete(file);
                string parent = Path.GetDirectoryName(file);
                while (parent != folder && Directory.Exists(parent)) {
                    if (Directory.GetFileSystemEntries(parent).Length != 0) break;
                    Directory.Delete(parent);
                    parent = Path.GetDirectoryName(parent);
                }
            }
            Directory.Delete(folder);
        }
        File.Delete(Path.Combine(Stage,"package.zip"));
    }

    [STAThread]
    static int Main(string[] args)
    {
        if (args.Length != 3 || !Regex.IsMatch(Path.GetFileName(Stage),@"^\.cc-update-[0-9a-f]{32}-[A-Za-z0-9]{6}$")) return 10;
        bool exited = false;
        try {
            Plain(Stage);
            Check(Regex.IsMatch(args[1],@"^[0-9a-f]{64}$") && Regex.IsMatch(args[2],@"^\d+\.\d+\.\d+$"));
            using (var parent = Process.GetProcessById(Int32.Parse(args[0]))) {
                Check(String.Equals(parent.MainModule.FileName,Path.Combine(Root,App),StringComparison.OrdinalIgnoreCase));
                Extract(args[1],args[2]);
                Mark("ready", "ok");
                // The GUI authorizes the handoff only after its final busy check.
                if (!parent.WaitForExit(90000) || !File.Exists(Path.Combine(Stage,"go"))) return 11;
                exited = true;
            }
            Replace();
            Check(Healthy());
        } catch (Exception e) {
            try { Mark("error", e.GetType().Name + " " + e.HResult); } catch { }
            if (!exited) return 12;
            try {
                if (Restore()) {
                    try { Cleanup(); } catch { }
                    using (Start("--update-rollback")) {}
                    return 13;
                }
            } catch { }
            // Keep the backup and diagnostics for manual recovery when Windows denies rollback.
            System.Windows.Forms.MessageBox.Show(
                "CloudClean recovery requires attention. Backup / 请检查更新备份目录：\n"+Backup, "CloudClean");
            return 14;
        }
        try { Cleanup(); } catch { }
        try { Mark("success","ok"); } catch { }
        return 0;
    }
}
