using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace HolidayPort
{
    /// <summary>
    /// The port's launcher (layout and controller operation after Ballance HD 2.1.0): banner, navigation on the left,
    /// one RowPanel row per setting, toggles, a bar at the bottom with the credits and Close / Apply / PLAY. It writes
    /// holiday_port.ini next to holiday_port.exe. The port is played with mouse and keyboard, like the original:
    /// no controller page and no controller operation.
    /// </summary>
    class LauncherForm : Form
    {
        readonly string dir;            // folder of holiday_port.exe and holiday_port.ini
        readonly PortSettings s;

        readonly Panel head = new Panel();
        readonly Panel bottom = new Panel();
        readonly Panel content = new Panel();
        readonly List<RetroButton> navButtons = new List<RetroButton>();
        readonly List<Control> pages = new List<Control>();
        readonly Label status = Theme.Label("", Theme.Small, Theme.TextDim);
        readonly Timer statusTimer = new Timer { Interval = 4000 };
        bool starting;
        int page;

        ComboBox cbMode, cbScale, cbGameMode, cbUiLang;
        CheckBox chkVSync, chkSound, chkIntro, chkEdge, chkFixMeldung, chkFixFenster, chkFixVorn, chkFixSabotage, chkFixLangeNamen;
        Label lblDir;
        CheckBox chkUpdate;
        RetroButton btnUpdCheck, btnUpdInstall;
        Label lblUpdate;
        UpdateInfo update;
        bool updating;

        /// <summary>/play and /snapshot: no look for updates.</summary>
        public bool NoUpdateCheck;

        /// <summary>/snapshot: shown outside the screen and without activation, so nothing takes the focus.</summary>
        public bool Silent;
        protected override bool ShowWithoutActivation { get { return Silent; } }

        public LauncherForm(string dir)
        {
            this.dir = dir;
            s = PortSettings.Load(dir);
            if (!GameDir.Valid(s.DataDir))
                s.DataDir = GameDir.Find() ?? s.DataDir;
            Banner.SetGameDir(GameDir.Valid(s.DataDir) ? s.DataDir : null);

            Text = T.Get("title");
            FormBorderStyle = FormBorderStyle.FixedSingle;
            MaximizeBox = false;
            StartPosition = FormStartPosition.CenterScreen;
            BackColor = Theme.Back;
            ForeColor = Theme.Text;
            Font = Theme.Body;
            AutoScaleMode = AutoScaleMode.None;
            ClientSize = new Size(880, 680);
            DoubleBuffered = true;
            KeyPreview = true;
            try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch (Exception) { }

            BuildLayout();
            LoadValues();
            ShowPage(GameDir.Valid(s.DataDir) ? 0 : 2);
            UpdateDirState();
            Theme.ScaleToDpi(this);
        }

        // ---- layout ------------------------------------------------------------------------------

        const int BannerH = 150, NavW = 180, BottomH = 58;

        void BuildLayout()
        {
            head.Bounds = new Rectangle(0, 0, ClientSize.Width, BannerH);
            head.Paint += (o, e) => Banner.Paint(e.Graphics, head.ClientRectangle, "STARTER  ·  v" + Version.Text);
            Controls.Add(head);

            var nav = new Panel { Bounds = new Rectangle(0, BannerH, NavW, ClientSize.Height - BannerH - BottomH), BackColor = Theme.Back };
            nav.Paint += (o, e) => { using (var p = new Pen(Theme.Border)) e.Graphics.DrawLine(p, nav.Width - 1, 0, nav.Width - 1, nav.Height); };
            Controls.Add(nav);
            string[] names = { T.Get("nav_gfx"), T.Get("nav_sound"), T.Get("nav_game"), T.Get("nav_info") };
            for (int i = 0; i < names.Length; i++)
            {
                int pg = i;
                var b = Theme.Button(names[i]);
                b.Font = Theme.Display(11f);
                b.Bounds = new Rectangle(14, 18 + i * 46, NavW - 28, 38);
                b.Click += (o, e) => ShowPage(pg);
                nav.Controls.Add(b);
                navButtons.Add(b);
            }
            var motto = Theme.Label(T.Get("motto"), Theme.Display(9f, FontStyle.Italic), Theme.TextDim);
            motto.MaximumSize = new Size(NavW - 28, 0);
            motto.Location = new Point(14, nav.Height - 50);
            nav.Controls.Add(motto);

            content.Bounds = new Rectangle(NavW, BannerH, ClientSize.Width - NavW, ClientSize.Height - BannerH - BottomH);
            content.BackColor = Theme.Panel;
            Controls.Add(content);
            pages.Add(BuildGraphicsPage());
            pages.Add(BuildSoundPage());
            pages.Add(BuildGamePage());
            pages.Add(BuildInfoPage());
            foreach (var p in pages)
            {
                p.Bounds = content.ClientRectangle;
                p.Visible = false;
                content.Controls.Add(p);
            }

            bottom.Bounds = new Rectangle(0, ClientSize.Height - BottomH, ClientSize.Width, BottomH);
            bottom.BackColor = Theme.Panel;
            bottom.Paint += (o, e) => { using (var p = new Pen(Theme.Border)) e.Graphics.DrawLine(p, 0, 0, bottom.Width, 0); };
            Controls.Add(bottom);
            status.AutoSize = false;
            status.AutoEllipsis = true;
            status.Bounds = new Rectangle(14, 9, 430, 18);
            bottom.Controls.Add(status);
            statusTimer.Tick += (o, e) => { statusTimer.Stop(); status.Text = ""; ShowUpdateNotice(); };
            status.Click += (o, e) => { if (update != null && !updating) ShowPage(3); };
            bottom.Controls.Add(Theme.CreditsLabel(new Point(14, 31)));

            var play = Theme.Button(T.Get("btn_play"), true);
            play.Bounds = new Rectangle(ClientSize.Width - 168, 11, 154, 36);
            play.Click += (o, e) => Play();
            var apply = Theme.Button(T.Get("btn_apply"));
            apply.Bounds = new Rectangle(ClientSize.Width - 296, 12, 118, 34);
            apply.Click += (o, e) => { if (SaveAll()) SetStatus(T.Get("st_saved"), Theme.Good); };
            var close = Theme.Button(T.Get("btn_close"));
            close.Bounds = new Rectangle(ClientSize.Width - 424, 12, 118, 34);
            close.Click += (o, e) => Close();
            bottom.Controls.AddRange(new Control[] { play, apply, close });
        }

        void ShowPage(int index)
        {
            page = index;
            for (int i = 0; i < pages.Count; i++)
            {
                pages[i].Visible = i == index;
                navButtons[i].Primary = i == index;
                navButtons[i].Invalidate();
            }
        }

        Panel NewPage(string title, out int y)
        {
            var pg = new Panel { BackColor = Theme.Panel };
            pg.Controls.Add(new Label
            {
                Text = title, Font = Theme.Display(17f), ForeColor = Theme.Brass, BackColor = Color.Transparent,
                AutoSize = true, UseMnemonic = false, Location = new Point(24, 12),
            });
            pg.Paint += (o, e) => Theme.Rule(e.Graphics, Theme.S(24), pg.Width - Theme.S(24), Theme.S(50));
            y = 62;
            return pg;
        }

        // every setting is one row: label left, control from ValueX; the row with the focus lights up
        const int RowX = 14, RowW = 672, RowH = 38, ValueX = 300;

        RowPanel NewRow(Panel pg, ref int y, string label, Control control, int labelX = 14)
        {
            var row = new RowPanel { Bounds = new Rectangle(RowX, y, RowW, RowH) };
            if (label != null)
            {
                var l = Theme.Label(label);
                l.Location = new Point(labelX, (RowH - 20) / 2);
                row.Controls.Add(l);
            }
            if (control != null)
            {
                control.Location = new Point(ValueX, (RowH - control.Height) / 2);
                row.Controls.Add(control);
            }
            pg.Controls.Add(row);
            y += RowH + 2;
            return row;
        }

        CheckBox Toggle(Panel pg, ref int y, string label, int labelX = 14)
        {
            var t = new RetroToggle();
            NewRow(pg, ref y, label, t, labelX);
            return t;
        }

        class Choice
        {
            public readonly string Value, Name;
            public Choice(string value, string name) { Value = value; Name = name; }
            public override string ToString() { return Name; }
        }

        static ComboBox Options(int width, params string[] pairs)
        {
            var cb = Theme.Combo(width);
            for (int i = 0; i + 1 < pairs.Length; i += 2)
                cb.Items.Add(new Choice(pairs[i], pairs[i + 1]));
            return cb;
        }

        static void Select(ComboBox cb, string value)
        {
            foreach (Choice c in cb.Items)
                if (c.Value == value) { cb.SelectedItem = c; return; }
            cb.SelectedIndex = 0;
        }

        static string Value(ComboBox cb) { return ((Choice)cb.SelectedItem).Value; }

        // ---- pages -------------------------------------------------------------------------------

        Control BuildGraphicsPage()
        {
            int y;
            var pg = NewPage(T.Get("nav_gfx"), out y);
            var scr = Screen.PrimaryScreen.Bounds;
            int auto = Math.Max(1, scr.Height / 720);   // the port picks about 720 lines (src/main.cpp)
            var mon = Theme.Label(T.Get("gfx_monitor", scr.Width, scr.Height, scr.Width / auto, scr.Height / auto), Theme.Bold, Theme.AccentLight);
            mon.Location = new Point(RowX + 14, y);
            pg.Controls.Add(mon);
            y += 30;
            cbMode = Options(300, "full", T.Get("gfx_full"), "window", T.Get("gfx_window"));
            NewRow(pg, ref y, T.Get("gfx_mode"), cbMode);
            var pairs = new List<string> { "0", T.Get("gfx_auto") + " (" + auto + "×)" };
            for (int k = 1; k <= 8; k++)
                if (scr.Width / k >= 640 && scr.Height / k >= 480)
                    pairs.AddRange(new[] { k.ToString(), k + "×  (" + scr.Width / k + " × " + scr.Height / k + ")" });
            cbScale = Options(300, pairs.ToArray());
            NewRow(pg, ref y, T.Get("gfx_scale"), cbScale);
            chkVSync = Toggle(pg, ref y, T.Get("gfx_vsync"));
            return pg;
        }

        Control BuildSoundPage()
        {
            int y;
            var pg = NewPage(T.Get("nav_sound"), out y);
            chkSound = Toggle(pg, ref y, T.Get("snd_on"));
            y += 10;
            var hint = Theme.Label(T.Get("snd_hint"), Theme.Small, Theme.TextDim);   // the one useful hint of this page
            hint.Location = new Point(RowX + 14, y);
            pg.Controls.Add(hint);
            return pg;
        }

        Control BuildGamePage()
        {
            int y;
            var pg = NewPage(T.Get("nav_game"), out y);
            var browse = Theme.Button(T.Get("btn_browse"));
            browse.Size = new Size(140, 30);
            var row = NewRow(pg, ref y, T.Get("game_dir"), browse);
            lblDir = Theme.Label("", Theme.Small, Theme.AccentLight);
            lblDir.AutoSize = false;
            lblDir.AutoEllipsis = true;
            lblDir.Bounds = new Rectangle(ValueX + 150, (RowH - 18) / 2, RowW - ValueX - 160, 18);
            row.Controls.Add(lblDir);
            browse.Click += (o, e) => Browse();

            cbGameMode = Options(300, "fixed", T.Get("game_fixed"), "original", T.Get("game_original"));
            cbGameMode.SelectedIndexChanged += (o, e) => SetFixesEnabled(Value(cbGameMode) == "fixed");
            NewRow(pg, ref y, T.Get("game_mode"), cbGameMode);
            chkFixMeldung = Toggle(pg, ref y, T.Get("fix_meldung_nach_laden"), 34);
            chkFixFenster = Toggle(pg, ref y, T.Get("fix_fenster_im_bild"), 34);
            chkFixVorn = Toggle(pg, ref y, T.Get("fix_fenster_vorn_halten"), 34);
            chkFixSabotage = Toggle(pg, ref y, T.Get("fix_sabotage_im_bild"), 34);
            chkFixLangeNamen = Toggle(pg, ref y, T.Get("fix_lange_dateinamen"), 34);
            chkIntro = Toggle(pg, ref y, T.Get("game_intro"));
            chkEdge = Toggle(pg, ref y, T.Get("game_edge"));
            cbUiLang = Options(300, "auto", T.Get("lang_auto"), "de", "Deutsch", "en", "English");
            NewRow(pg, ref y, T.Get("game_ui_lang"), cbUiLang);
            return pg;
        }

        Control BuildInfoPage()
        {
            int y;
            var pg = NewPage(T.Get("nav_info"), out y);
            var text = Theme.Label(T.Get("info_text"));
            text.MaximumSize = new Size(640, 0);
            text.Location = new Point(28, y);
            pg.Controls.Add(text);
            y += Theme.Unscaled(text.PreferredHeight) + 20;
            var folder = Theme.Button(T.Get("info_folder"));
            folder.Bounds = new Rectangle(28, y, 200, 32);
            folder.Click += (o, e) => { if (GameDir.Valid(s.DataDir)) Process.Start("explorer.exe", "\"" + s.DataDir + "\""); };
            var remove = Theme.Button(T.Get("info_uninstall"));
            remove.Bounds = new Rectangle(240, y, 200, 32);
            remove.Click += (o, e) => Uninstall();
            remove.Visible = File.Exists(Path.Combine(dir, "uninstall.exe"));
            pg.Controls.Add(folder);
            pg.Controls.Add(remove);
            y += 48;
            var ver = Theme.Label("Holiday Island Port " + Version.Text + "\n" + dir, Theme.Small, Theme.TextDim);
            ver.MaximumSize = new Size(640, 0);
            ver.Location = new Point(28, y);
            pg.Controls.Add(ver);
            y += Theme.Unscaled(ver.PreferredHeight) + 16;

            // updates: GitHub releases of the port (Updater)
            chkUpdate = Toggle(pg, ref y, T.Get("upd_auto"));
            btnUpdCheck = Theme.Button(T.Get("upd_check"));
            btnUpdCheck.Bounds = new Rectangle(28, y + 4, 200, 32);
            btnUpdCheck.Click += (o, e) => CheckForUpdate(true);
            btnUpdInstall = Theme.Button("", true);
            btnUpdInstall.Bounds = new Rectangle(240, y + 4, 240, 32);
            btnUpdInstall.Visible = false;
            btnUpdInstall.Click += (o, e) => InstallUpdate();
            pg.Controls.Add(btnUpdCheck);
            pg.Controls.Add(btnUpdInstall);
            y += 44;
            lblUpdate = Theme.Label("", Theme.Small, Theme.TextDim);
            lblUpdate.AutoSize = false;
            lblUpdate.AutoEllipsis = true;
            lblUpdate.Bounds = new Rectangle(28, y, 640, 18);
            pg.Controls.Add(lblUpdate);
            return pg;
        }

        // ---- values ------------------------------------------------------------------------------

        void LoadValues()
        {
            Select(cbMode, s.Windowed ? "window" : "full");
            Select(cbScale, s.Scale.ToString());
            chkVSync.Checked = s.VSync;
            chkSound.Checked = s.Sound;
            Select(cbGameMode, s.Original ? "original" : "fixed");
            chkFixMeldung.Checked = s.FixMeldung;
            chkFixFenster.Checked = s.FixFenster;
            chkFixVorn.Checked = s.FixVorn;
            chkFixSabotage.Checked = s.FixSabotage;
            chkFixLangeNamen.Checked = s.FixLangeNamen;
            SetFixesEnabled(!s.Original);
            chkIntro.Checked = s.Intro;
            chkEdge.Checked = s.EdgeScroll;
            Select(cbUiLang, s.UiLanguage == "de" || s.UiLanguage == "en" ? s.UiLanguage : "auto");
            chkUpdate.Checked = s.UpdateCheck;
        }

        // "As the original" turns every fix off in the port (src/fixes): the single switches are greyed out
        void SetFixesEnabled(bool on)
        {
            foreach (var c in new[] { chkFixMeldung, chkFixFenster, chkFixVorn, chkFixSabotage, chkFixLangeNamen })
                if (c != null) c.Enabled = on;
        }

        bool SaveAll()
        {
            s.Windowed = Value(cbMode) == "window";
            int sc; s.Scale = int.TryParse(Value(cbScale), out sc) ? sc : 0;
            s.VSync = chkVSync.Checked;
            s.Sound = chkSound.Checked;
            s.Original = Value(cbGameMode) == "original";
            s.FixMeldung = chkFixMeldung.Checked;
            s.FixFenster = chkFixFenster.Checked;
            s.FixVorn = chkFixVorn.Checked;
            s.FixSabotage = chkFixSabotage.Checked;
            s.FixLangeNamen = chkFixLangeNamen.Checked;
            s.Intro = chkIntro.Checked;
            s.EdgeScroll = chkEdge.Checked;
            s.UiLanguage = Value(cbUiLang);
            s.UpdateCheck = chkUpdate.Checked;
            try
            {
                s.Save();
                return true;
            }
            catch (Exception ex)
            {
                SetStatus(ex.Message, Theme.Warn);
                return false;
            }
        }

        // the game folder row shows the path, or in its place what is wrong with it
        void UpdateDirState()
        {
            bool ok = GameDir.Valid(s.DataDir);
            if (!ok)
            {
                lblDir.Text = T.Get(string.IsNullOrEmpty(s.DataDir) ? "dir_missing" : "dir_bad");
                lblDir.ForeColor = Theme.Warn;
            }
            else if (!GameDir.HasFilms(s.DataDir))
            {
                lblDir.Text = s.DataDir + "  –  " + T.Get("dir_nofilms");
                lblDir.ForeColor = Theme.Warn;
            }
            else
            {
                lblDir.Text = s.DataDir;
                lblDir.ForeColor = Theme.AccentLight;
            }
        }

        void Browse()
        {
            using (var dlg = new FolderBrowserDialog { Description = T.Get("dir_pick"), ShowNewFolderButton = false })
            {
                if (GameDir.Valid(s.DataDir))
                    dlg.SelectedPath = s.DataDir;
                if (dlg.ShowDialog(this) != DialogResult.OK)
                    return;
                var d = GameDir.Normalize(dlg.SelectedPath);
                s.DataDir = d ?? dlg.SelectedPath;
                Banner.SetGameDir(d);
                head.Invalidate();
                UpdateDirState();
            }
        }

        void SetStatus(string text, Color color)
        {
            status.ForeColor = color;
            status.Text = text;
            statusTimer.Stop();
            statusTimer.Start();
        }

        /// <summary>Selectable controls of the visible page, top to bottom, then the buttons at the bottom.</summary>
        List<Control> FocusRing()
        {
            var list = new List<Control>();
            Collect(pages[page], list);
            list.Sort((a, b) =>
            {
                var pa = a.PointToScreen(Point.Empty);
                var pb = b.PointToScreen(Point.Empty);
                return pa.Y != pb.Y ? pa.Y.CompareTo(pb.Y) : pa.X.CompareTo(pb.X);
            });
            var low = new List<Control>();
            Collect(bottom, low);
            low.Sort((a, b) => a.Left.CompareTo(b.Left));
            list.AddRange(low);
            return list;
        }

        static void Collect(Control parent, List<Control> list)
        {
            foreach (Control c in parent.Controls)
            {
                if (!c.Visible || !c.Enabled)
                    continue;
                if (c is RetroButton || c is CheckBox || c is ComboBox || c is RetroSlider)
                    list.Add(c);
                else if (c.HasChildren)
                    Collect(c, list);
            }
        }

        // ---- updates -----------------------------------------------------------------------------

        protected override void OnShown(EventArgs e)
        {
            base.OnShown(e);
            var today = DateTime.Today.ToString("yyyy-MM-dd", System.Globalization.CultureInfo.InvariantCulture);
            if (!NoUpdateCheck && !Silent && s.UpdateCheck && s.UpdateLast != today)
                CheckForUpdate(false);
        }

        /// <summary>Looks on GitHub in the background. manual: the player pressed "Check now" and gets an answer
        /// in any case; the daily look stays quiet unless it finds something.</summary>
        void CheckForUpdate(bool manual)
        {
            if (updating) return;
            btnUpdCheck.Enabled = false;
            if (manual) lblUpdate.Text = T.Get("upd_checking");
            var ui = TaskScheduler.FromCurrentSynchronizationContext();
            Task.Factory.StartNew(() => Updater.Check()).ContinueWith(t =>
            {
                if (IsDisposed) return;
                btnUpdCheck.Enabled = true;
                if (t.IsFaulted)
                {
                    var ex = t.Exception.GetBaseException();
                    lblUpdate.Text = T.Get("upd_failed", ex.Message);
                    lblUpdate.ForeColor = Theme.Warn;
                    return;
                }
                try
                {
                    var today = DateTime.Today.ToString("yyyy-MM-dd", System.Globalization.CultureInfo.InvariantCulture);
                    PortSettings.SaveUpdateLast(dir, today);
                    s.UpdateLast = today;
                }
                catch (Exception) { }
                update = t.Result;
                if (update == null)
                {
                    lblUpdate.Text = T.Get("upd_none", Version.Text);
                    lblUpdate.ForeColor = Theme.TextDim;
                    return;
                }
                lblUpdate.Text = T.Get("upd_found_info", update.Version);
                lblUpdate.ForeColor = Theme.Good;
                btnUpdInstall.Text = Updater.CanInstall(dir) ? T.Get("upd_install", update.Version) : T.Get("upd_page");
                btnUpdInstall.Visible = true;
                ShowUpdateNotice();
            }, ui);
        }

        /// <summary>A found update stays in the status line (click: About page) while no other message shows.</summary>
        void ShowUpdateNotice()
        {
            if (update == null || updating || statusTimer.Enabled) return;
            status.ForeColor = Theme.Good;
            status.Text = T.Get("upd_found", update.Version);
            status.Cursor = Cursors.Hand;
        }

        void InstallUpdate()
        {
            if (update == null || updating) return;
            if (!Updater.CanInstall(dir))
            {
                Updater.OpenPage(update.PageUrl);
                lblUpdate.Text = T.Get("upd_manual");
                return;
            }
            if (Process.GetProcessesByName("holiday_port").Length > 0) { SetStatus(T.Get("st_running"), Theme.Warn); return; }
            if (MessageBox.Show(this, T.Get("upd_ask", update.Version), T.Get("title"), MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes)
                return;
            if (!SaveAll()) return;
            updating = true;
            btnUpdCheck.Enabled = btnUpdInstall.Enabled = false;
            var info = update;
            var ui = TaskScheduler.FromCurrentSynchronizationContext();
            Task.Factory.StartNew(() => Updater.Download(info, p =>
            {
                try { BeginInvoke(new Action(() => lblUpdate.Text = T.Get("upd_loading", p))); } catch (Exception) { }
            })).ContinueWith(t =>
            {
                if (IsDisposed) return;
                if (!t.IsFaulted)
                {
                    try
                    {
                        Updater.StartSetup(t.Result, dir, T.German ? "de" : "en");
                        Close();
                        return;
                    }
                    catch (Exception ex)
                    {
                        lblUpdate.Text = ex.Message;
                    }
                }
                else lblUpdate.Text = t.Exception.GetBaseException().Message;
                lblUpdate.ForeColor = Theme.Warn;
                updating = false;
                btnUpdCheck.Enabled = btnUpdInstall.Enabled = true;
            }, ui);
        }

        // ---- play / uninstall --------------------------------------------------------------------

        public void PlayNow()
        {
            Play();
            if (!starting)
                Close();
        }

        void Play()
        {
            if (starting)
                return;
            if (!GameDir.Valid(s.DataDir)) { ShowPage(2); UpdateDirState(); SetStatus(T.Get("st_nogame"), Theme.Warn); return; }
            var exe = Path.Combine(dir, "holiday_port.exe");
            if (!File.Exists(exe)) { SetStatus(T.Get("st_noport"), Theme.Warn); return; }
            if (Process.GetProcessesByName("holiday_port").Length > 0) { SetStatus(T.Get("st_running"), Theme.Warn); return; }
            if (!SaveAll())
                return;
            try
            {
                Process.Start(new ProcessStartInfo(exe) { WorkingDirectory = dir, UseShellExecute = false });
            }
            catch (Exception ex)
            {
                SetStatus(T.Get("err_start", ex.Message), Theme.Warn);
                return;
            }
            starting = true;
            Close();
        }

        void Uninstall()
        {
            var u = Path.Combine(dir, "uninstall.exe");
            if (!File.Exists(u))
                return;
            try
            {
                Process.Start(new ProcessStartInfo(u, "/uninstall") { UseShellExecute = false });
                Close();
            }
            catch (Exception ex)
            {
                SetStatus(ex.Message, Theme.Warn);
            }
        }

        /// <summary>Renders every page to PNG (documentation, tests): only the window's content, the second row
        /// selected.</summary>
        public void Snapshot(string folder)
        {
            Directory.CreateDirectory(folder);
            string[] names = { "graphics", "sound", "game", "about" };
            for (int i = 0; i < pages.Count; i++)
            {
                ShowPage(i);
                var ring = FocusRing();
                if (ring.Count > 1 && !Silent)   // silent: no SetFocus, the window stays inactive
                    ActiveControl = ring[1];
                Refresh();
                using (var bmp = new Bitmap(Width, Height))
                {
                    DrawToBitmap(bmp, new Rectangle(0, 0, Width, Height));
                    var origin = PointToScreen(Point.Empty);
                    var client = new Rectangle(origin.X - Left, origin.Y - Top, ClientSize.Width, ClientSize.Height);
                    using (var c = bmp.Clone(client, bmp.PixelFormat))
                        c.Save(Path.Combine(folder, "launcher_" + names[i] + ".png"), System.Drawing.Imaging.ImageFormat.Png);
                }
            }
            Close();
        }

        protected override void OnFormClosed(FormClosedEventArgs e)
        {
            base.OnFormClosed(e);
        }
    }
}
