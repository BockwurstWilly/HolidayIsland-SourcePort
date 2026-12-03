using System;
using System.Collections.Generic;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32;

namespace HolidayPort
{
    /// <summary>
    /// Installs the port into its own folder (per user, no admin rights): the files embedded under payload/,
    /// a copy of the setup as uninstaller, Start menu and desktop shortcuts, an entry in Apps & Features.
    /// Every file it writes is listed in install.lst; uninstall removes exactly those, plus what the port and
    /// the launcher create next to them (holiday_port.ini/.log, screenshot.bmp), and the folder if it ends
    /// up empty. The game data the setup copies into the subfolder Spiel (see GameData) is listed as "data:Spiel"
    /// and removed as a whole, save games included (the setup window offers to back them up first). The
    /// original game, wherever it is installed, is never touched.
    /// </summary>
    class Installer
    {
        public const string AppId = "HolidayIslandPort";
        public const string LauncherExe = "HolidayLauncher.exe";
        public const string UninstallExe = "uninstall.exe";
        const string ListFile = "install.lst";
        static readonly string[] Created = { "holiday_port.ini", "holiday_port.ini.tmp", "holiday_port.log", "screenshot.bmp", ListFile };
        const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\" + AppId;

        readonly Action<string> log;
        public Installer(Action<string> log) { this.log = log ?? (s => { }); }

        public static string DefaultDir()
        {
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "Holiday Island Port");
        }

        /// <summary>Folder of an existing installation (Apps & Features entry), or null.</summary>
        public static string InstalledDir(out string version)
        {
            version = null;
            using (var k = Registry.CurrentUser.OpenSubKey(UninstallKey))
            {
                if (k == null) return null;
                version = k.GetValue("DisplayVersion") as string;
                var d = k.GetValue("InstallLocation") as string;
                return string.IsNullOrEmpty(d) ? null : d;
            }
        }

        static string StartMenuDir()
        {
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "Holiday Island Port");
        }

        static string DesktopLink()
        {
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), T.Get("shortcut_launcher") + ".lnk");
        }

        /// <summary>Installs the program files. withData lists the game data folder (before it is copied, so that
        /// uninstall also removes a half copy); a data folder from an earlier installation stays listed.</summary>
        public void Install(string dir, bool desktop, bool startMenu, bool withData = false)
        {
            log("Installieren nach " + dir);
            Directory.CreateDirectory(dir);
            var written = new List<string>();
            var asm = Assembly.GetExecutingAssembly();
            foreach (var name in asm.GetManifestResourceNames())
            {
                if (!name.StartsWith("payload/", StringComparison.Ordinal))
                    continue;
                var rel = name.Substring(8).Replace('/', Path.DirectorySeparatorChar);
                var target = Path.Combine(dir, rel);
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                using (var s = asm.GetManifestResourceStream(name))
                using (var ms = new MemoryStream())
                {
                    s.CopyTo(ms);
                    FileUtil.WriteAtomic(target, ms.ToArray());
                }
                Unblock(target);
                written.Add(rel);
                log("  " + rel);
            }
            var self = System.Windows.Forms.Application.ExecutablePath;
            var uninst = Path.Combine(dir, UninstallExe);
            if (!string.Equals(Path.GetFullPath(self), Path.GetFullPath(uninst), StringComparison.OrdinalIgnoreCase))
                File.Copy(self, uninst, true);
            written.Add(UninstallExe);

            var launcher = Path.Combine(dir, LauncherExe);
            var links = new List<string>();
            if (startMenu)
            {
                var start = Path.Combine(StartMenuDir(), T.Get("shortcut_launcher") + ".lnk");
                Shortcut.Create(start, launcher, dir, launcher, "Holiday Island Port");
                links.Add(start);
                var remove = Path.Combine(StartMenuDir(), T.Get("shortcut_uninstall") + ".lnk");
                Shortcut.Create(remove, uninst, dir, uninst, T.Get("shortcut_uninstall"), "/uninstall");
                links.Add(remove);
            }
            if (desktop)
            {
                Shortcut.Create(DesktopLink(), launcher, dir, launcher, "Holiday Island Port");
                links.Add(DesktopLink());
            }

            // install.lst: files relative to dir, shortcuts with full paths (prefix "lnk:")
            var lines = new List<string>(written);
            foreach (var l in links) lines.Add("lnk:" + l);
            if (withData || Directory.Exists(GameData.DataDir(dir))) lines.Add(DataLine);
            File.WriteAllLines(Path.Combine(dir, ListFile), lines, Encoding.UTF8);

            using (var k = Registry.CurrentUser.CreateSubKey(UninstallKey))
            {
                k.SetValue("DisplayName", "Holiday Island Port");
                k.SetValue("DisplayVersion", Version.Text);
                k.SetValue("Publisher", "BockwurstWilly");
                k.SetValue("InstallLocation", dir);
                k.SetValue("DisplayIcon", launcher);
                k.SetValue("UninstallString", "\"" + uninst + "\" /uninstall");
                k.SetValue("QuietUninstallString", "\"" + uninst + "\" /uninstall /silent");
                k.SetValue("NoModify", 1, RegistryValueKind.DWord);
                k.SetValue("NoRepair", 1, RegistryValueKind.DWord);
            }
            UpdateSize(dir);
            log("Fertig");
        }

        const string DataLine = "data:" + GameData.Folder;

        /// <summary>Size shown in Apps & Features: everything in the folder, game data included.</summary>
        public static void UpdateSize(string dir)
        {
            long size = 0;
            try { foreach (var f in Directory.GetFiles(dir, "*", SearchOption.AllDirectories)) size += new FileInfo(f).Length; } catch (Exception) { }
            using (var k = Registry.CurrentUser.OpenSubKey(UninstallKey, true))
                if (k != null) k.SetValue("EstimatedSize", (int)(size / 1024), RegistryValueKind.DWord);
        }

        // the "downloaded from the Internet" mark of the setup would otherwise carry over to the installed files
        static void Unblock(string path)
        {
            try { DeleteFile(path + ":Zone.Identifier"); } catch (Exception) { }
        }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool DeleteFile(string name);

        /// <summary>Removes the installation; savesTo (or null) gets a copy of the save games first.</summary>
        public void Uninstall(string dir, string savesTo = null)
        {
            log("Entfernen aus " + dir);
            var list = Path.Combine(dir, ListFile);
            var files = new List<string>();
            var links = new List<string>();
            bool data = false;
            if (File.Exists(list))
                foreach (var line in File.ReadAllLines(list, Encoding.UTF8))
                {
                    if (line.StartsWith("lnk:", StringComparison.Ordinal)) links.Add(line.Substring(4));
                    else if (line == DataLine) data = true;
                    else if (line.Trim().Length > 0) files.Add(line);
                }
            var dataDir = GameData.DataDir(dir);
            if (data && Directory.Exists(dataDir))
            {
                if (savesTo != null)
                    GameData.BackupSaveGames(dataDir, savesTo, log);
                GameData.Delete(dataDir);
                log("  " + GameData.Folder + "\\ (Spieldaten)");
            }
            files.AddRange(Created);
            foreach (var l in links)
                if (File.Exists(l)) { File.Delete(l); log("  " + l); }
            if (Directory.Exists(StartMenuDir()) && Directory.GetFileSystemEntries(StartMenuDir()).Length == 0)
                Directory.Delete(StartMenuDir());
            foreach (var f in files)
            {
                // never leave the folder (a broken list must not delete elsewhere)
                var p = Path.GetFullPath(Path.Combine(dir, f));
                if (!p.StartsWith(Path.GetFullPath(dir).TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase))
                    continue;
                if (File.Exists(p))
                {
                    File.SetAttributes(p, FileAttributes.Normal);
                    File.Delete(p);
                    log("  " + f);
                }
            }
            // empty subfolders (licenses), then the folder itself
            var subs = Directory.Exists(dir) ? Directory.GetDirectories(dir, "*", SearchOption.AllDirectories) : new string[0];
            Array.Sort(subs, (x, y) => y.Length.CompareTo(x.Length));   // die tiefsten zuerst
            foreach (var d in subs)
                if (Directory.Exists(d) && Directory.GetFileSystemEntries(d).Length == 0)
                    Directory.Delete(d);
            if (Directory.Exists(dir) && Directory.GetFileSystemEntries(dir).Length == 0)
                Directory.Delete(dir);
            // the Apps & Features entry only if it points to this folder (another installation keeps its entry)
            string version;
            var registered = InstalledDir(out version);
            if (registered == null || string.Equals(Path.GetFullPath(registered).TrimEnd('\\'), Path.GetFullPath(dir).TrimEnd('\\'), StringComparison.OrdinalIgnoreCase))
                Registry.CurrentUser.DeleteSubKeyTree(UninstallKey, false);
            log("Fertig");
        }
    }

    static class Shortcut
    {
        public static void Create(string lnk, string target, string workDir, string icon, string description, string arguments = "")
        {
            Directory.CreateDirectory(Path.GetDirectoryName(lnk));
            dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
            try
            {
                dynamic sc = shell.CreateShortcut(lnk);
                sc.TargetPath = target;
                sc.Arguments = arguments;
                sc.WorkingDirectory = workDir;
                sc.IconLocation = icon + ",0";
                sc.Description = description;
                sc.Save();
                Marshal.FinalReleaseComObject(sc);
            }
            finally
            {
                Marshal.FinalReleaseComObject(shell);
            }
        }
    }
}
