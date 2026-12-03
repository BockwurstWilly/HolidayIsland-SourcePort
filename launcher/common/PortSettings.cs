using System;
using System.Globalization;
using System.IO;

namespace HolidayPort
{
    /// <summary>
    /// holiday_port.ini next to holiday_port.exe. The port reads every key outside [fixes] regardless of its
    /// section except [fixes] and [launcher] (src/config.cpp); the launcher keeps them in [port], the fixes in [fixes] and
    /// its own language in [launcher].
    /// </summary>
    class PortSettings
    {
        public const string File = "holiday_port.ini";
        readonly IniDoc ini;

        public string DataDir;
        public bool Windowed;
        public int Scale;          // 0 = automatic
        public bool VSync = true;
        public bool Sound = true;
        public bool Intro = true;
        public bool Original;
        public bool EdgeScroll = true;
        public bool FixMeldung = true, FixFenster = true, FixVorn = true, FixSabotage = true, FixLangeNamen = true;
        public string UiLanguage = "auto";   // [launcher] lang: auto | de | en
        public bool UpdateCheck = true;      // [launcher] update_check: look for a new release once a day
        public string UpdateLast = "";       // [launcher] update_last: day of the last look (yyyy-MM-dd)

        PortSettings(IniDoc ini) { this.ini = ini; }

        static bool B(string v, bool def)
        {
            if (v == null) return def;
            v = v.Trim().ToLowerInvariant();
            return v == "1" || v == "true" || v == "ja" || v == "yes" || v == "on";
        }

        public static PortSettings Load(string dir)
        {
            var s = new PortSettings(IniDoc.Load(Path.Combine(dir, File)));
            var i = s.ini;
            s.DataDir = i.Get("port", "data_dir");
            s.Windowed = B(i.Get("port", "windowed"), false);
            int sc;
            s.Scale = int.TryParse(i.Get("port", "scale", "0"), NumberStyles.Integer, CultureInfo.InvariantCulture, out sc) ? Math.Max(0, Math.Min(8, sc)) : 0;
            s.VSync = B(i.Get("port", "vsync"), true);
            s.Sound = B(i.Get("port", "sound"), true);
            s.Intro = B(i.Get("port", "intro"), true);
            s.Original = B(i.Get("port", "original"), false);
            s.EdgeScroll = B(i.Get("port", "edge_scroll"), true);
            s.FixMeldung = B(i.Get("fixes", "meldung_nach_laden"), true);
            s.FixFenster = B(i.Get("fixes", "fenster_im_bild"), true);
            s.FixVorn = B(i.Get("fixes", "fenster_vorn_halten"), true);
            s.FixSabotage = B(i.Get("fixes", "sabotage_im_bild"), true);
            s.FixLangeNamen = B(i.Get("fixes", "lange_dateinamen"), true);
            s.UiLanguage = (i.Get("launcher", "lang", "auto") ?? "auto").Trim().ToLowerInvariant();
            s.UpdateCheck = B(i.Get("launcher", "update_check"), true);
            s.UpdateLast = (i.Get("launcher", "update_last", "") ?? "").Trim();
            return s;
        }

        static string V(bool b) { return b ? "1" : "0"; }

        /// <summary>Notes the day of the last update check without touching any other value.</summary>
        public static void SaveUpdateLast(string dir, string day)
        {
            var i = IniDoc.Load(Path.Combine(dir, File));
            i.Set("launcher", "update_last", day);
            i.Save();
        }

        public void Save()
        {
            if (!string.IsNullOrEmpty(DataDir))
                ini.Set("port", "data_dir", DataDir);
            ini.Set("port", "windowed", V(Windowed));
            ini.Set("port", "scale", Scale.ToString(CultureInfo.InvariantCulture));
            ini.Set("port", "vsync", V(VSync));
            ini.Set("port", "sound", V(Sound));
            ini.Set("port", "intro", V(Intro));
            ini.Set("port", "original", V(Original));
            ini.Set("port", "edge_scroll", V(EdgeScroll));
            ini.Set("fixes", "meldung_nach_laden", V(FixMeldung));
            ini.Set("fixes", "fenster_im_bild", V(FixFenster));
            ini.Set("fixes", "fenster_vorn_halten", V(FixVorn));
            ini.Set("fixes", "sabotage_im_bild", V(FixSabotage));
            ini.Set("fixes", "lange_dateinamen", V(FixLangeNamen));
            ini.Set("launcher", "lang", UiLanguage);
            ini.Set("launcher", "update_check", V(UpdateCheck));
            if (!string.IsNullOrEmpty(UpdateLast)) ini.Set("launcher", "update_last", UpdateLast);
            ini.Save();
        }
    }
}
