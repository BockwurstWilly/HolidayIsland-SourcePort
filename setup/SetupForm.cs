using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Windows.Forms;

namespace HolidayPort
{
    class SetupForm : Form
    {
        string dir;
        readonly Label lblDir, status;
        readonly CheckBox chkDesktop;
        readonly RetroButton btnInstall, btnUninstall, btnBrowse, btnStart;

        public SetupForm(string dir, bool uninstallMode)
        {
            this.dir = dir;
            string version;
            var installed = Installer.InstalledDir(out version);

            Text = T.Get("setup_title");
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Panel;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            AutoScaleMode = AutoScaleMode.None;
            ClientSize = new Size(680, 420);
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
            chkDesktop = Theme.Check(T.Get("setup_shortcut"));
            chkDesktop.Checked = true; chkDesktop.AutoSize = true;
            chkDesktop.Location = new Point(24, y);
            Controls.Add(chkDesktop);
            y += 36;
            status = Theme.Label(installed != null ? T.Get("setup_installed", version ?? "?") : "", Theme.Body, Theme.TextDim);
            status.MaximumSize = new Size(590, 0);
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
            Theme.ScaleToDpi(this);

            if (uninstallMode)
            {
                btnInstall.Visible = btnBrowse.Visible = chkDesktop.Visible = false;
                btnUninstall.Visible = true;
            }
        }

        void Browse()
        {
            using (var dlg = new FolderBrowserDialog { SelectedPath = Directory.Exists(dir) ? dir : "" })
            {
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                dir = Path.Combine(dlg.SelectedPath, "Holiday Island Port");
                lblDir.Text = dir;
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
                if (install) inst.Install(dir, chkDesktop.Checked, true);
                else inst.Uninstall(dir);
                status.Text = T.Get(install ? "setup_done" : "setup_removed");
                status.ForeColor = Theme.Good;
                btnInstall.Visible = btnUninstall.Visible = btnBrowse.Visible = chkDesktop.Visible = false;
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
    }
}
