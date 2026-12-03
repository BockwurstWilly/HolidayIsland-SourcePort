using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Threading;
using System.Windows.Forms;

namespace HolidayPort
{
    class SetupForm : Form
    {
        string dir;
        List<string> sources;
        readonly Label lblDir, lblSource, status;
        readonly CheckBox chkDesktop, chkSaves;
        readonly RetroButton btnInstall, btnUninstall, btnBrowse, btnSource, btnStart;

        /// <summary>/snapshot: shown outside the screen and without activation, so nothing takes the focus.</summary>
        public bool Silent;
        protected override bool ShowWithoutActivation { get { return Silent; } }

        public void Snapshot(string file)
        {
            Refresh();
            using (var bmp = new Bitmap(Width, Height))
            {
                DrawToBitmap(bmp, new Rectangle(0, 0, Width, Height));
                bmp.Save(file, System.Drawing.Imaging.ImageFormat.Png);
            }
        }

        public SetupForm(string dir, bool uninstallMode)
        {
            this.dir = dir;
            string version;
            var installed = Installer.InstalledDir(out version);
            sources = uninstallMode ? new List<string>() : GameData.FindSources(dir);

            Text = T.Get("setup_title");
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            AutoScaleMode = AutoScaleMode.None;
            ClientSize = new Size(680, 490);
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }

            var head = new Panel { Bounds = new Rectangle(0, 0, ClientSize.Width, 130) };
            head.Paint += (o, e) => Banner.Paint(e.Graphics, head.ClientRectangle, "SETUP  ·  v" + Version.Text);
            Controls.Add(head);

            int y = 148;
            var l = Theme.Label(T.Get("setup_target"), Theme.Bold);
            l.Location = new Point(24, y);
            Controls.Add(l);
            y += 24;
            lblDir = Theme.Label(dir, Theme.Body, Theme.AccentLight);
            lblDir.AutoSize = false; lblDir.AutoEllipsis = true;
            lblDir.Bounds = new Rectangle(24, y + 6, 450, 22);
            Controls.Add(lblDir);
            btnBrowse = Theme.Button(T.Get("btn_browse"));
            btnBrowse.Bounds = new Rectangle(490, y, 126, 32);
            btnBrowse.Click += (o, e) => Browse();
            Controls.Add(btnBrowse);
            y += 46;

            // where the game data comes from: the original's installation and/or the CD
            var ls = Theme.Label(T.Get("setup_source"), Theme.Bold);
            ls.Location = new Point(24, y);
            Controls.Add(ls);
            y += 24;
            lblSource = Theme.Label("", Theme.Body, Theme.AccentLight);
            lblSource.AutoSize = false; lblSource.AutoEllipsis = true;
            lblSource.Bounds = new Rectangle(24, y + 6, 450, 22);
            Controls.Add(lblSource);
            btnSource = Theme.Button(T.Get("btn_browse"));
            btnSource.Bounds = new Rectangle(490, y, 126, 32);
            btnSource.Click += (o, e) => PickSource();
            Controls.Add(btnSource);
            y += 46;

            chkDesktop = Theme.Check(T.Get("setup_shortcut"));
            chkDesktop.Checked = true; chkDesktop.AutoSize = true;
            chkDesktop.Location = new Point(24, y);
            Controls.Add(chkDesktop);
            // uninstall: the player's own save games are backed up by default (untick to remove everything)
            int saves = installed != null ? GameData.CountSaveGames(GameData.DataDir(dir)) : 0;
            chkSaves = Theme.Check(T.Get("uninst_saves", saves, GameData.DefaultSaveBackup()));
            chkSaves.Checked = true; chkSaves.AutoSize = true;
            chkSaves.Location = new Point(24, y);
            chkSaves.Visible = false;
            Controls.Add(chkSaves);
            y += 36;
            status = Theme.Label(installed != null ? T.Get("setup_installed", version ?? "?") : "", Theme.Body, Theme.TextDim);
            status.MaximumSize = new Size(630, 0);
            status.Location = new Point(24, y);
            Controls.Add(status);

            int by = ClientSize.Height - 104;
            btnInstall = Theme.Button(T.Get(installed != null ? "setup_update" : "setup_install"), true);
            btnInstall.Bounds = new Rectangle(ClientSize.Width - 176, by, 152, 36);
            btnInstall.Click += (o, e) => Run(true);
            btnUninstall = Theme.Button(T.Get("setup_uninstall"));
            btnUninstall.Bounds = new Rectangle(ClientSize.Width - 310, by + 1, 124, 34);
            btnUninstall.Visible = installed != null;
            btnUninstall.Click += (o, e) => Run(false);
            btnStart = Theme.Button(T.Get("setup_start"));
            btnStart.Bounds = new Rectangle(24, by + 1, 160, 34);
            btnStart.Visible = false;
            btnStart.Click += (o, e) =>
            {
                try { Process.Start(new ProcessStartInfo(Path.Combine(this.dir, Installer.LauncherExe)) { WorkingDirectory = this.dir }); } catch (Exception) { }
                Close();
            };
            Controls.AddRange(new Control[] { btnInstall, btnUninstall, btnStart });

            var bottom = new Panel { Bounds = new Rectangle(0, ClientSize.Height - 58, ClientSize.Width, 58), BackColor = Theme.Back };
            bottom.Controls.Add(Theme.CreditsLabel(new Point(14, 20)));
            Controls.Add(bottom);

            if (uninstallMode)
            {
                btnInstall.Visible = btnBrowse.Visible = chkDesktop.Visible = false;
                ls.Visible = lblSource.Visible = btnSource.Visible = false;
                btnUninstall.Visible = true;
                chkSaves.Visible = saves > 0;
                // no source row: the save game option and the status move up into its place
                chkSaves.Top = ls.Top;
                status.Top = ls.Top + (saves > 0 ? 36 : 0);
            }
            else
                ShowSource();
            Theme.ScaleToDpi(this);
        }

        /// <summary>Source line: the folders the data comes from and how much is still to copy.</summary>
        void ShowSource()
        {
            if (sources.Count == 0)
            {
                bool have = GameDir.Valid(GameData.DataDir(dir));
                lblSource.Text = T.Get(have ? "setup_source_have" : "setup_source_none");
                lblSource.ForeColor = have ? Theme.AccentLight : Theme.Warn;
                return;
            }
            var names = new List<string>();
            foreach (var s in sources)
                names.Add(GameData.IsCd(s) ? T.Get("setup_source_cd", s.TrimEnd('\\')) : s);
            var mb = GameData.SizeMb(sources, GameData.DataDir(dir));
            lblSource.Text = T.Get(mb == 0 && GameDir.Valid(GameData.DataDir(dir)) ? "setup_source_done" : "setup_source_size", string.Join(" + ", names), mb);
            lblSource.ForeColor = Theme.AccentLight;
        }

        void Browse()
        {
            using (var dlg = new FolderBrowserDialog { SelectedPath = Directory.Exists(dir) ? dir : "" })
            {
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                var p = dlg.SelectedPath;
                // an empty folder or one already named like ours is taken as it is, otherwise a subfolder
                bool asIs = string.Equals(Path.GetFileName(p.TrimEnd('\\')), "Holiday Island Port", StringComparison.OrdinalIgnoreCase) ||
                            (Path.GetPathRoot(p) != p && Directory.GetFileSystemEntries(p).Length == 0);
                dir = asIs ? p : Path.Combine(p, "Holiday Island Port");
                lblDir.Text = dir;
                ShowSource();
            }
        }

        void PickSource()
        {
            using (var dlg = new FolderBrowserDialog { Description = T.Get("source_pick"), ShowNewFolderButton = false })
            {
                if (sources.Count > 0) dlg.SelectedPath = sources[0];
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                var p = GameDir.Normalize(dlg.SelectedPath);
                if (p == null || !GameDir.Valid(p))
                {
                    status.Text = T.Get("source_invalid");
                    status.ForeColor = Theme.Warn;
                    return;
                }
                // a minimal installation lacks the films: the CD (if in a drive) still fills them in
                sources = new List<string> { p };
                var cd = GameData.FindCd();
                if (cd != null && !string.Equals(Path.GetFullPath(cd).TrimEnd('\\'), Path.GetFullPath(p).TrimEnd('\\'), StringComparison.OrdinalIgnoreCase))
                    sources.Add(cd);
                status.Text = "";
                ShowSource();
            }
        }

        static bool PortRunning()
        {
            return Process.GetProcessesByName("holiday_port").Length > 0 ||
                   Process.GetProcessesByName(Path.GetFileNameWithoutExtension(Installer.LauncherExe)).Length > 0;
        }

        void Run(bool install)
        {
            if (PortRunning()) { status.Text = T.Get("setup_running"); status.ForeColor = Theme.Warn; return; }
            Cursor = Cursors.WaitCursor;
            try
            {
                var inst = new Installer(null);
                string backup = chkSaves.Visible && chkSaves.Checked ? GameData.DefaultSaveBackup() : null;
                if (install) inst.Install(dir, chkDesktop.Checked, true, sources.Count > 0);
                else inst.Uninstall(dir, backup);
                btnInstall.Visible = btnUninstall.Visible = btnBrowse.Visible = btnSource.Visible = chkDesktop.Visible = chkSaves.Visible = false;
                if (install && sources.Count > 0)
                {
                    CopyInBackground();
                    return;
                }
                if (install)
                    status.Text = T.Get(GameDir.Valid(GameData.DataDir(dir)) ? "setup_done" : "data_nogame");
                else
                    status.Text = backup != null ? T.Get("setup_removed_saves", backup) : T.Get("setup_removed");
                status.ForeColor = Theme.Good;
                btnStart.Visible = install;
            }
            catch (Exception ex)
            {
                status.Text = T.Get("setup_failed", ex.Message);
                status.ForeColor = Theme.Warn;
            }
            finally
            {
                Cursor = Cursors.Default;
            }
        }

        /// <summary>Copies the game data into the installation and points the launcher at it.</summary>
        public static void CopyData(string dir, IList<string> sources, Action<long, long> progress, Action<string> log)
        {
            var data = GameData.DataDir(dir);
            try
            {
                GameData.Copy(sources, data, progress, log);
                var s = PortSettings.Load(dir);
                s.DataDir = data;
                s.Save();
            }
            finally
            {
                Installer.UpdateSize(dir);
            }
        }

        void CopyInBackground()
        {
            status.ForeColor = Theme.TextDim;
            status.Text = T.Get("data_copying", 0);
            UseWaitCursor = true;
            int last = -1;
            var copyFrom = new List<string>(sources);
            var t = new Thread(() =>
            {
                string error = null;
                try
                {
                    CopyData(dir, copyFrom, (done, total) =>
                    {
                        int pct = total > 0 ? (int)(done * 100 / total) : 100;
                        if (pct == last) return;
                        last = pct;
                        BeginInvoke((Action)(() => status.Text = T.Get("data_copying", pct)));
                    }, null);
                }
                catch (Exception ex)
                {
                    error = ex.Message;
                }
                BeginInvoke((Action)(() =>
                {
                    UseWaitCursor = false;
                    status.Text = error == null ? T.Get("data_done") : T.Get("data_failed", error);
                    status.ForeColor = error == null ? Theme.Good : Theme.Warn;
                    btnStart.Visible = true;
                }));
            }) { IsBackground = true };
            t.Start();
        }

        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            // closing in the middle of the copy would leave a half game folder
            if (UseWaitCursor && e.CloseReason == CloseReason.UserClosing)
                e.Cancel = true;
            base.OnFormClosing(e);
        }
    }
}
