using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;

namespace HolidayPort
{
    /// <summary>
    /// Title banner of launcher and setup. The package carries no game artwork: with a known game folder the
    /// banner shows the title picture of the user's own installation (GRAFIK\TIT80X60.BMP); without one it
    /// paints an evening sea with a sun and the title in sunflower orange.
    /// </summary>
    static class Banner
    {
        static Image picture;
        static string pictureFor;

        public static void SetGameDir(string dir)
        {
            if (string.Equals(dir, pictureFor, StringComparison.OrdinalIgnoreCase))
                return;
            pictureFor = dir;
            if (picture != null) { picture.Dispose(); picture = null; }
            if (string.IsNullOrEmpty(dir))
                return;
            foreach (var n in new[] { "TIT80X60.BMP", "TIT64X48.BMP" })
            {
                var p = Path.Combine(dir, "GRAFIK", n);
                try
                {
                    if (File.Exists(p))
                    {
                        using (var s = new MemoryStream(File.ReadAllBytes(p)))
                            picture = new Bitmap(Image.FromStream(s));
                        return;
                    }
                }
                catch (Exception)
                {
                }
            }
        }

        public static void Paint(Graphics g, Rectangle r, string tag)
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            if (picture != null)
            {
                // the logo band of the title picture (about 23..77 % of its height), whole, at the left
                using (var bg = new LinearGradientBrush(r, Color.FromArgb(30, 30, 34), Theme.Back, LinearGradientMode.Horizontal))
                    g.FillRectangle(bg, r);
                var src = new RectangleF(0, picture.Height * 0.23f, picture.Width, picture.Height * 0.55f);
                float w = src.Width * r.Height / src.Height;
                var dst = new RectangleF(r.Left, r.Top, w, r.Height);
                g.DrawImage(picture, dst, src, GraphicsUnit.Pixel);
                using (var fade = new LinearGradientBrush(new RectangleF(dst.Right - Theme.S(80), r.Top, Theme.S(80), r.Height), Color.FromArgb(0, Theme.Back), Theme.Back, LinearGradientMode.Horizontal))
                    g.FillRectangle(fade, dst.Right - Theme.S(80), r.Top, Theme.S(80) + 1, r.Height);
                using (var f = Theme.Display(22f))
                using (var b = new SolidBrush(Theme.Accent))
                    g.DrawString("PORT", f, b, dst.Right + Theme.S(10), r.Top + r.Height / 2f - Theme.S(18));
            }
            else
            {
                using (var sky = new LinearGradientBrush(r, Color.FromArgb(28, 70, 120), Color.FromArgb(250, 168, 72), LinearGradientMode.Vertical))
                    g.FillRectangle(sky, r);
                int hy = r.Top + (int)(r.Height * 0.68f);
                int sun = Theme.S(64);
                using (var b = new SolidBrush(Color.FromArgb(255, 236, 140)))
                    g.FillEllipse(b, r.Right - Theme.S(190), hy - sun / 2, sun, sun);
                using (var sea = new LinearGradientBrush(new Rectangle(r.Left, hy, r.Width, r.Bottom - hy + 1), Color.FromArgb(24, 96, 150), Color.FromArgb(8, 40, 76), LinearGradientMode.Vertical))
                    g.FillRectangle(sea, r.Left, hy, r.Width, r.Bottom - hy);
                using (var title = Theme.Display(26f))
                using (var orange = new SolidBrush(Theme.Accent))
                using (var shadow = new SolidBrush(Color.FromArgb(140, 0, 0, 0)))
                {
                    g.DrawString("HOLIDAY ISLAND", title, shadow, r.Left + Theme.S(26), r.Top + Theme.S(30));
                    g.DrawString("HOLIDAY ISLAND", title, orange, r.Left + Theme.S(24), r.Top + Theme.S(28));
                }
            }
            using (var f = Theme.Display(10f))
            using (var b = new SolidBrush(Theme.Brass))
            using (var shadow = new SolidBrush(Color.FromArgb(180, 0, 0, 0)))
            {
                var sz = g.MeasureString(tag, f);
                float x = r.Right - sz.Width - Theme.S(16), y = r.Bottom - sz.Height - Theme.S(10);
                g.DrawString(tag, f, shadow, x + 1, y + 1);
                g.DrawString(tag, f, b, x, y);
            }
            using (var p = new Pen(Theme.Border))
                g.DrawLine(p, r.Left, r.Bottom - 1, r.Right, r.Bottom - 1);
        }
    }
}
