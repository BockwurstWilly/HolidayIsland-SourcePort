using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace HolidayPort
{
    /// <summary>
    /// HolidayPort_Setup.exe [/install | /uninstall] [/dir="..."] [/silent] [/nodesktop] [/nostartmenu] [/lang=de|en]
    /// Without /install or /uninstall the setup window opens. /silent writes a log to %TEMP%\HolidayPort_Setup.log
    /// and returns 0 on success, 1 on error (for tests).
    /// </summary>
    static class Program
    {
        [STAThread]
        static int Main(string[] args)
        {
            try
            {
                return Run(args);
            }
            finally
            {
                // the temporary uninstaller copy removes itself once it has exited
                if (Has(args, "/fromtemp"))
                    Process.Start(new ProcessStartInfo("cmd.exe", "/c ping 127.0.0.1 -n 3 >nul & del \"" + Application.ExecutablePath + "\"")
                    {
                        CreateNoWindow = true, WindowStyle = ProcessWindowStyle.Hidden, UseShellExecute = false,
                    });
            }
        }

        static int Run(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            bool silent = Has(args, "/silent");
            var lang = Arg(args, "/lang=");
            if (lang != null) T.SetLanguage(lang.ToLowerInvariant());
            bool install = Has(args, "/install"), uninstall = Has(args, "/uninstall");
            string version;
            var dir = Arg(args, "/dir=") ?? Installer.InstalledDir(out version) ?? Installer.DefaultDir();

            // the uninstaller lives in the folder it deletes: continue from a temporary copy
            var exeDir = Path.GetDirectoryName(Application.ExecutablePath);
            if (uninstall && !Has(args, "/fromtemp") && Directory.Exists(dir) &&
                string.Equals(LongPath(exeDir), LongPath(dir), StringComparison.OrdinalIgnoreCase))
            {
                var tmp = Path.Combine(Path.GetTempPath(), "HolidayPort_Uninstall.exe");
                File.Copy(Application.ExecutablePath, tmp, true);
                var rest = string.Join(" ", args.Where(a => !a.StartsWith("/dir=", StringComparison.OrdinalIgnoreCase)).Select(Quote)) +
                           " /fromtemp /dir=\"" + dir + "\"";
                // nicht warten: dieser Prozess haelt uninstall.exe offen, das die Kopie loeschen will
                Process.Start(new ProcessStartInfo(tmp, rest) { UseShellExecute = false });
                return 0;
            }

            if (silent && (install || uninstall))
            {
                var logPath = Path.Combine(Path.GetTempPath(), "HolidayPort_Setup.log");
                using (var w = new StreamWriter(logPath, false, new System.Text.UTF8Encoding(true)))
                {
                    try
                    {
                        var inst = new Installer(line => { w.WriteLine(line); w.Flush(); });
                        if (install) inst.Install(dir, !Has(args, "/nodesktop"), !Has(args, "/nostartmenu"));
                        else inst.Uninstall(dir);
                        return 0;
                    }
                    catch (Exception ex)
                    {
                        w.WriteLine("FEHLER: " + ex);
                        return 1;
                    }
                }
            }
            Application.Run(new SetupForm(dir, uninstall));
            return 0;
        }

        [System.Runtime.InteropServices.DllImport("kernel32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)]
        static extern uint GetLongPathName(string shortPath, System.Text.StringBuilder longPath, uint size);

        /// <summary>Full path with long names (8.3 names like BOCKWU~1 in %TEMP% defeat a plain comparison).</summary>
        static string LongPath(string p)
        {
            p = Path.GetFullPath(p).TrimEnd('\\');
            var sb = new System.Text.StringBuilder(1024);
            return GetLongPathName(p, sb, (uint)sb.Capacity) > 0 ? sb.ToString().TrimEnd('\\') : p;
        }

        static bool Has(string[] args, string a) { return args.Any(x => string.Equals(x, a, StringComparison.OrdinalIgnoreCase)); }

        static string Arg(string[] args, string prefix)
        {
            var a = args.FirstOrDefault(x => x.StartsWith(prefix, StringComparison.OrdinalIgnoreCase));
            return a == null ? null : a.Substring(prefix.Length).Trim('"');
        }

        static string Quote(string a) { return a.Contains(" ") ? "\"" + a + "\"" : a; }
    }
}
