using System.Collections.Generic;
using System.Globalization;

namespace HolidayPort
{
    static class Version
    {
        public const string Text = "1.2.0";
    }

    /// <summary>All player-facing strings, German and English. Windows' language decides unless the player picks one
    /// (Game page, "Launcher language") or /lang=de|en is given.</summary>
    static class T
    {
        public static bool German = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "de";

        public static void SetLanguage(string lang)
        {
            if (lang == "de") German = true;
            else if (lang == "en") German = false;
            else German = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "de";
        }

        static readonly Dictionary<string, string[]> S = new Dictionary<string, string[]>
        {
            // launcher
            { "title", new[] { "Holiday Island - Port", "Holiday Island - Port" } },
            { "nav_gfx", new[] { "Grafik", "Graphics" } },
            { "nav_sound", new[] { "Ton", "Sound" } },
            { "nav_game", new[] { "Spiel", "Game" } },
            { "nav_info", new[] { "Info", "About" } },
            { "motto", new[] { "Ab in den Urlaub!", "Off on holiday!" } },
            { "btn_play", new[] { "SPIELEN", "PLAY" } },
            { "on", new[] { "An", "On" } },
            { "off", new[] { "Aus", "Off" } },
            { "btn_apply", new[] { "Übernehmen", "Apply" } },
            { "btn_close", new[] { "Schließen", "Close" } },
            { "btn_browse", new[] { "Ändern …", "Change …" } },
            { "gfx_mode", new[] { "Anzeige", "Display" } },
            { "gfx_full", new[] { "Vollbild", "Fullscreen" } },
            { "gfx_window", new[] { "Fenster", "Window" } },
            { "gfx_scale", new[] { "Vergrößerung", "Scaling" } },
            { "gfx_auto", new[] { "Automatisch", "Automatic" } },
            { "gfx_vsync", new[] { "VSync", "VSync" } },
            { "gfx_monitor", new[] { "Erkannte Monitorauflösung {0} x {1} – Spielfläche {2} x {3}", "Detected monitor resolution {0} x {1} – play area {2} x {3}" } },
            { "snd_on", new[] { "Ton und Musik", "Sound and music" } },
            { "snd_hint", new[] { "Lautstärken und Musikstücke gibt es im Spiel unter Optionen.", "Volumes and music tracks are in the game's options." } },
            { "game_dir", new[] { "Spielordner", "Game folder" } },
            { "game_mode", new[] { "Spielweise", "Mode" } },
            { "game_fixed", new[] { "Mit Korrekturen", "With fixes" } },
            { "game_original", new[] { "Originalgetreu", "As the original" } },
            { "fix_meldung_nach_laden", new[] { "Meldung nach dem Laden", "News after loading" } },
            { "fix_fenster_im_bild", new[] { "Fenster im Bild halten", "Keep windows on screen" } },
            { "fix_fenster_vorn_halten", new[] { "Menüs beim Bauen sichtbar lassen", "Keep menus visible while building" } },
            { "fix_sabotage_im_bild", new[] { "Sabotagemenü im Bild halten", "Keep sabotage menu on screen" } },
            { "fix_lange_dateinamen", new[] { "Lange Dateinamen anzeigen", "Show long file names" } },
            { "game_intro", new[] { "Vorspann", "Intro" } },
            { "game_edge", new[] { "Scrollen am Bildrand", "Edge scrolling" } },
            { "game_ui_lang", new[] { "Sprache des Starters", "Launcher language" } },
            { "lang_auto", new[] { "Automatisch", "Automatic" } },
            { "dir_missing", new[] { "Spielordner fehlt – bitte den Ordner mit HOLIDAY.EXE wählen", "Game folder missing – please choose the folder with HOLIDAY.EXE" } },
            { "dir_bad", new[] { "Kein Holiday-Island-Ordner (DATA, GRAFIK, TEXTE fehlen)", "Not a Holiday Island folder (DATA, GRAFIK, TEXTE missing)" } },
            { "dir_nofilms", new[] { "Filme fehlen – das Spiel läuft ohne Filme", "Movies missing – the game runs without them" } },
            { "dir_pick", new[] { "Ordner von Holiday Island wählen (mit HOLIDAY.EXE und DATA)", "Choose the Holiday Island folder (with HOLIDAY.EXE and DATA)" } },
            { "info_text", new[] {
                "Holiday Island Port von BockwurstWilly – Nachbau von Holiday Island (Sunflowers, 1996) für Windows 10/11, nach dem Code des Originals. Spieldateien kommen aus Ihrer eigenen Installation.\n\nSDL3 (zlib-Lizenz)\nTasten im Spiel: Pfeile scrollen, Q/E drehen, 1–8 Vergrößerung, F12 Bildschirmfoto",
                "Holiday Island Port by BockwurstWilly – a rebuild of Holiday Island (Sunflowers, 1996) for Windows 10/11, following the original's code. Game files come from your own installation.\n\nSDL3 (zlib license)\nKeys in the game: arrows scroll, Q/E rotate, 1–8 scaling, F12 screenshot" } },
            { "info_folder", new[] { "Spielordner öffnen", "Open game folder" } },
            { "info_uninstall", new[] { "Port entfernen …", "Uninstall port …" } },
            { "st_saved", new[] { "Einstellungen gespeichert", "Settings saved" } },
            { "st_nogame", new[] { "Spielordner fehlt", "Game folder missing" } },
            { "st_noport", new[] { "holiday_port.exe nicht gefunden", "holiday_port.exe not found" } },
            { "st_running", new[] { "Holiday Island Port läuft bereits", "Holiday Island Port is already running" } },
            { "err_start", new[] { "Start fehlgeschlagen: {0}", "Could not start: {0}" } },
            { "upd_auto", new[] { "Einmal am Tag nach Updates suchen", "Look for updates once a day" } },
            { "upd_check", new[] { "Jetzt suchen", "Check now" } },
            { "upd_install", new[] { "Update {0} installieren", "Install update {0}" } },
            { "upd_page", new[] { "Seite öffnen", "Open page" } },
            { "upd_checking", new[] { "Suche nach Updates …", "Looking for updates …" } },
            { "upd_none", new[] { "Version {0} ist die neueste.", "Version {0} is the latest." } },
            { "upd_found", new[] { "Neue Version {0} verfügbar – unter Info installieren", "New version {0} available – install it under About" } },
            { "upd_found_info", new[] { "Neue Version {0} verfügbar.", "New version {0} available." } },
            { "upd_failed", new[] { "Keine Verbindung zu GitHub: {0}", "Could not reach GitHub: {0}" } },
            { "upd_manual", new[] { "Diese Kopie wurde nicht mit dem Setup installiert – bitte von der Seite laden.", "This copy was not installed with the setup – please download it from the page." } },
            { "upd_ask", new[] {
                "Holiday Island Port {0} herunterladen und installieren?\n\nDer Starter schließt sich und öffnet sich nach dem Update wieder. Einstellungen, Spielstände und Spieldaten bleiben erhalten.",
                "Download and install Holiday Island Port {0}?\n\nThe launcher closes and opens again after the update. Settings, save games and game data are kept." } },
            { "upd_loading", new[] { "Lade Update … {0} %", "Downloading update … {0} %" } },
            { "upd_noasset", new[] { "Die Veröffentlichung enthält kein Setup.", "The release contains no setup." } },
            { "upd_nosha", new[] { "Die Veröffentlichung nennt keine Prüfsumme – Update abgebrochen.", "The release names no checksum – update cancelled." } },
            { "upd_badsha", new[] { "Prüfsumme des Downloads stimmt nicht – Update abgebrochen.", "The download's checksum does not match – update cancelled." } },
            { "setup_update_failed", new[] { "Das Update ist fehlgeschlagen:\n{0}\n\nProtokoll: {1}", "The update failed:\n{0}\n\nLog: {1}" } },
            // setup
            { "setup_title", new[] { "Holiday Island Port - Setup", "Holiday Island Port - Setup" } },
            { "setup_target", new[] { "Installieren nach", "Install to" } },
            { "setup_install", new[] { "Installieren", "Install" } },
            { "setup_update", new[] { "Aktualisieren", "Update" } },
            { "setup_uninstall", new[] { "Entfernen", "Uninstall" } },
            { "setup_installed", new[] { "Installiert: Version {0}", "Installed: version {0}" } },
            { "setup_shortcut", new[] { "Verknüpfung auf dem Desktop", "Desktop shortcut" } },
            { "setup_done", new[] { "Fertig. Holiday Island Port ist installiert.", "Done. Holiday Island Port is installed." } },
            { "setup_removed", new[] { "Holiday Island Port wurde entfernt.", "Holiday Island Port has been removed." } },
            { "setup_failed", new[] { "Fehler: {0}", "Error: {0}" } },
            { "setup_running", new[] { "Bitte zuerst Holiday Island Port und den Starter schließen.", "Please close Holiday Island Port and its launcher first." } },
            { "setup_start", new[] { "Starter öffnen", "Open launcher" } },
            { "setup_source", new[] { "Spieldaten übernehmen von", "Copy the game data from" } },
            { "setup_source_size", new[] { "{0}  (noch {1} MB)", "{0}  ({1} MB to copy)" } },
            { "setup_source_done", new[] { "{0}  (bereits übernommen)", "{0}  (already copied)" } },
            { "setup_source_cd", new[] { "CD {0}", "CD {0}" } },
            { "setup_source_none", new[] { "Kein Spiel gefunden: Ordner des Originals oder CD-Laufwerk wählen", "No game found: choose the original game folder or the CD drive" } },
            { "setup_source_have", new[] { "Bereits übernommen (Ordner Spiel im Programmordner)", "Already copied (folder Spiel in the program folder)" } },
            { "source_pick", new[] { "Ordner des Originalspiels oder CD-Laufwerk wählen", "Choose the original game folder or the CD drive" } },
            { "source_invalid", new[] { "Dort liegt kein Holiday Island (DATA, GRAFIK und TEXTE fehlen).", "No Holiday Island there (DATA, GRAFIK and TEXTE are missing)." } },
            { "data_copying", new[] { "Kopiere Spieldaten … {0} %", "Copying the game data … {0} %" } },
            { "data_done", new[] { "Fertig. Holiday Island Port und die Spieldaten sind installiert.", "Done. Holiday Island Port and the game data are installed." } },
            { "data_failed", new[] { "Port installiert, Spieldaten unvollständig: {0}", "Port installed, game data incomplete: {0}" } },
            { "data_nogame", new[] { "Port installiert, ohne Spieldaten: im Starter unter „Spiel“ den Spielordner wählen.", "Port installed without game data: choose the game folder in the launcher under \"Game\"." } },
            { "data_nospace", new[] { "Zu wenig Platz auf {0} (nötig: {1} MB).", "Not enough space on {0} ({1} MB needed)." } },
            { "data_incomplete", new[] { "Spielordner {0} ist nach dem Kopieren unvollständig.", "Game folder {0} is incomplete after copying." } },
            { "uninst_saves", new[] { "Eigene Spielstände ({0}) vorher sichern nach {1}", "Back up my save games ({0}) to {1} first" } },
            { "setup_removed_saves", new[] { "Holiday Island Port wurde entfernt. Spielstände gesichert in {0}.", "Holiday Island Port has been removed. Save games backed up to {0}." } },
            { "shortcut_launcher", new[] { "Holiday Island Port", "Holiday Island Port" } },
            { "shortcut_uninstall", new[] { "Holiday Island Port entfernen", "Uninstall Holiday Island Port" } },
        };

        public static string Get(string key, params object[] args)
        {
            string[] v;
            string s = S.TryGetValue(key, out v) ? v[German ? 0 : 1] : key;
            return args.Length > 0 ? string.Format(CultureInfo.CurrentCulture, s, args) : s;
        }
    }
}
