using System;
using System.IO;
using System.Windows.Forms;

namespace HolidayPort
{
    static class Program
    {
        /// <summary>
        /// HolidayLauncher.exe [/dir=folder] [/lang=de|en] [/play] [/apply] [/snapshot=folder]
        ///   /apply      write holiday_port.ini with the current values and exit (tests)
        ///   /dir        folder of holiday_port.exe (default: the launcher's folder)
        ///   /play       start the game right away with the saved settings
        ///   /snapshot   render every page to PNG and exit (documentation, tests)
        ///   /update     without a window: look for a newer release, download it and start its setup like the
        ///               button on the About page (tests). Exit 0: setup started, 2: no newer release, 1: error;
        ///               the outcome goes to %TEMP%/HolidayPort_Update/update.log
        /// </summary>
        [STAThread]
        static int Main(string[] args)
        {
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            var dir = Path.GetDirectoryName(Application.ExecutablePath);
            foreach (var a in args)
                if (a.StartsWith("/dir=", StringComparison.OrdinalIgnoreCase)) dir = a.Substring(5).Trim('"');
            try { T.SetLanguage(PortSettings.Load(dir).UiLanguage); } catch (Exception) { }
            foreach (var a in args)
                if (a.StartsWith("/lang=", StringComparison.OrdinalIgnoreCase)) T.SetLanguage(a.Substring(6).Trim('"').ToLowerInvariant());
            foreach (var a in args)
            {
                // /apply: write holiday_port.ini with the current values (missing keys get their defaults) and exit
                if (string.Equals(a, "/apply", StringComparison.OrdinalIgnoreCase))
                {
                    var s = PortSettings.Load(dir);
                    if (!GameDir.Valid(s.DataDir))
                        s.DataDir = GameDir.Find() ?? s.DataDir;
                    s.Save();
                    return 0;
                }
                if (string.Equals(a, "/update", StringComparison.OrdinalIgnoreCase))
                    return UpdateUnattended(dir);
            }
            using (var form = new LauncherForm(dir))
            {
                foreach (var a in args)
                {
                    if (string.Equals(a, "/play", StringComparison.OrdinalIgnoreCase))
                    {
                        form.Opacity = 0;
                        form.ShowInTaskbar = false;
                        form.NoUpdateCheck = true;
                        form.Shown += (o, e) => form.BeginInvoke(new Action(form.PlayNow));
                    }
                    if (a.StartsWith("/snapshot=", StringComparison.OrdinalIgnoreCase))
                    {
                        var folder = a.Substring(10).Trim('"');
                        // off screen and without activation: the player's game keeps the focus
                        form.Silent = true;
                        form.NoUpdateCheck = true;
                        form.StartPosition = FormStartPosition.Manual;
                        form.Location = new System.Drawing.Point(-32000, -32000);
                        form.Opacity = 0;
                        form.ShowInTaskbar = false;
                        form.Shown += (o, e) => form.Snapshot(folder);
                    }
                }
                Application.Run(form);
            }
            return 0;
        }

        static int UpdateUnattended(string dir)
        {
            var folder = Path.Combine(Path.GetTempPath(), "HolidayPort_Update");
            Directory.CreateDirectory(folder);
            var log = Path.Combine(folder, "update.log");
            try
            {
                var u = Updater.Check();
                if (u == null) { File.WriteAllText(log, "keine neuere Version als " + Version.Text + Environment.NewLine); return 2; }
                if (!Updater.CanInstall(dir)) throw new InvalidOperationException(T.Get("upd_manual"));
                var setup = Updater.Download(u, null);
                Updater.StartSetup(setup, dir, T.German ? "de" : "en");
                File.WriteAllText(log, "Setup " + u.Version + " gestartet" + Environment.NewLine);
                return 0;
            }
            catch (Exception ex)
            {
                File.WriteAllText(log, "FEHLER: " + ex + Environment.NewLine);
                return 1;
            }
        }
    }
}
