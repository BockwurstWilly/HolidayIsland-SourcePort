using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

namespace HolidayPort
{
    /// <summary>A newer release on GitHub: its version, its page and the setup to download.</summary>
    class UpdateInfo
    {
        public System.Version Version;
        public string Tag, PageUrl, SetupUrl, ShaUrl, Sha256;
    }

    /// <summary>
    /// Looks for a newer release of the port on GitHub and installs it with the release's own setup:
    /// HolidayPort_Setup.exe is downloaded to %TEMP%, checked against the SHA-256 the release publishes (asset
    /// HolidayPort_Setup.exe.sha256 or the line in the release notes) and started with /install /silent, which keeps
    /// the settings, save games and game data. The setup waits until the launcher has exited (/waitpid) and opens
    /// it again afterwards (/restart). Only an installed port updates itself (install.lst and uninstall.exe next to
    /// the launcher); a copy elsewhere only shows the release page.
    /// HOLIDAY_UPDATE_URL replaces the GitHub address (tests: a local JSON file in the format of the GitHub API).
    /// </summary>
    static class Updater
    {
        public const string Repo = "BockwurstWilly/HolidayIsland-SourcePort";
        public const string SetupAsset = "HolidayPort_Setup.exe";
        public static string ReleasesPage { get { return "https://github.com/" + Repo + "/releases"; } }

        static string ApiUrl
        {
            get
            {
                var env = Environment.GetEnvironmentVariable("HOLIDAY_UPDATE_URL");
                return string.IsNullOrEmpty(env) ? "https://api.github.com/repos/" + Repo + "/releases/latest" : env;
            }
        }

        public static System.Version Current { get { return Parse(Version.Text) ?? new System.Version(0, 0, 0); } }

        static System.Version Parse(string s)
        {
            System.Version v;
            s = (s ?? "").Trim().TrimStart('v', 'V');
            if (!System.Version.TryParse(s, out v)) return null;
            return new System.Version(v.Major, v.Minor, Math.Max(v.Build, 0));
        }

        /// <summary>True when the launcher sits in a folder the setup installed and can update.</summary>
        public static bool CanInstall(string dir)
        {
            return File.Exists(Path.Combine(dir, "install.lst")) && File.Exists(Path.Combine(dir, "uninstall.exe"));
        }

        static WebClient Client()
        {
            // .NET Framework 4 knows TLS 1.2 only by number; GitHub refuses older protocols
            ServicePointManager.SecurityProtocol |= (SecurityProtocolType)3072;
            var c = new WebClient();
            c.Headers[HttpRequestHeader.UserAgent] = "HolidayIslandPort-Launcher/" + Version.Text;
            c.Headers[HttpRequestHeader.Accept] = "application/vnd.github+json";
            return c;
        }

        /// <summary>The latest release if it is newer than this launcher, otherwise null. Throws on network errors.</summary>
        public static UpdateInfo Check()
        {
            string json;
            using (var c = Client())
                json = c.DownloadString(ApiUrl);
            var root = new JavaScriptSerializer().DeserializeObject(json) as Dictionary<string, object>;
            if (root == null) throw new InvalidDataException("no release information");
            if (Str(root, "draft") == "True" || Str(root, "prerelease") == "True") return null;
            var tag = Str(root, "tag_name");
            var v = Parse(tag);
            if (v == null || v <= Current) return null;
            var info = new UpdateInfo { Version = v, Tag = tag, PageUrl = Str(root, "html_url") ?? ReleasesPage };
            var assets = root.ContainsKey("assets") ? root["assets"] as IEnumerable : null;
            if (assets != null)
                foreach (var o in assets)
                {
                    var a = o as Dictionary<string, object>;
                    if (a == null) continue;
                    var name = Str(a, "name");
                    if (string.Equals(name, SetupAsset, StringComparison.OrdinalIgnoreCase)) info.SetupUrl = Str(a, "browser_download_url");
                    if (string.Equals(name, SetupAsset + ".sha256", StringComparison.OrdinalIgnoreCase)) info.ShaUrl = Str(a, "browser_download_url");
                }
            // the release notes name the checksum: "SHA-256 of `HolidayPort_Setup.exe`: `2BC4…`"
            var m = Regex.Match(Str(root, "body") ?? "", @"SHA-?256[^\n]*?\b([0-9A-Fa-f]{64})\b");
            if (m.Success) info.Sha256 = m.Groups[1].Value.ToUpperInvariant();
            return info;
        }

        static string Str(Dictionary<string, object> d, string key)
        {
            object o;
            return d.TryGetValue(key, out o) && o != null ? Convert.ToString(o, System.Globalization.CultureInfo.InvariantCulture) : null;
        }

        /// <summary>Downloads and checks the setup; returns its path in %TEMP%. progress gets 0..100.</summary>
        public static string Download(UpdateInfo info, Action<int> progress)
        {
            if (string.IsNullOrEmpty(info.SetupUrl)) throw new InvalidDataException(T.Get("upd_noasset"));
            var folder = Path.Combine(Path.GetTempPath(), "HolidayPort_Update");
            Directory.CreateDirectory(folder);
            var path = Path.Combine(folder, SetupAsset);
            if (File.Exists(path)) File.Delete(path);
            string expected = null;
            using (var c = Client())
            {
                if (!string.IsNullOrEmpty(info.ShaUrl))
                {
                    var m = Regex.Match(c.DownloadString(info.ShaUrl), @"\b([0-9A-Fa-f]{64})\b");
                    if (m.Success) expected = m.Groups[1].Value.ToUpperInvariant();
                }
                if (expected == null) expected = info.Sha256;
                if (expected == null) throw new InvalidDataException(T.Get("upd_nosha"));
                var done = new System.Threading.ManualResetEvent(false);
                Exception error = null;
                c.DownloadProgressChanged += (o, e) => { if (progress != null) progress(e.ProgressPercentage); };
                c.DownloadFileCompleted += (o, e) => { error = e.Error; done.Set(); };
                c.DownloadFileAsync(new Uri(info.SetupUrl), path);
                done.WaitOne();
                if (error != null) throw error;
            }
            string actual;
            using (var sha = SHA256.Create())
            using (var f = File.OpenRead(path))
                actual = BitConverter.ToString(sha.ComputeHash(f)).Replace("-", "");
            if (actual != expected)
            {
                File.Delete(path);
                throw new InvalidDataException(T.Get("upd_badsha"));
            }
            return path;
        }

        /// <summary>Starts the downloaded setup for the installation in dir; the caller exits right after.
        /// Shortcuts the player removed stay removed.</summary>
        public static void StartSetup(string setup, string dir, string lang)
        {
            var links = File.ReadAllLines(Path.Combine(dir, "install.lst"))
                            .Where(l => l.StartsWith("lnk:", StringComparison.Ordinal)).Select(l => l.Substring(4)).ToList();
            var desktop = Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory);
            var programs = Environment.GetFolderPath(Environment.SpecialFolder.Programs);
            bool hasDesktop = links.Any(l => l.StartsWith(desktop, StringComparison.OrdinalIgnoreCase) && File.Exists(l));
            bool hasStart = links.Any(l => l.StartsWith(programs, StringComparison.OrdinalIgnoreCase) && File.Exists(l));
            var args = "/install /silent /restart /dir=\"" + dir.TrimEnd('\\') + "\" /waitpid=" + Process.GetCurrentProcess().Id;
            if (!hasDesktop) args += " /nodesktop";
            if (!hasStart) args += " /nostartmenu";
            if (lang == "de" || lang == "en") args += " /lang=" + lang;
            Process.Start(new ProcessStartInfo(setup, args) { UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(setup) });
        }

        public static void OpenPage(string url)
        {
            try { Process.Start(new ProcessStartInfo(url) { UseShellExecute = true }); } catch (Exception) { }
        }
    }
}
