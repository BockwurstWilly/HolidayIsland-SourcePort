using System;
using System.Collections.Generic;
using System.IO;

namespace HolidayPort
{
    /// <summary>
    /// The game data the port plays with, copied into the port's own folder (subfolder Spiel) so that the
    /// installation is complete by itself and the uninstaller can remove all of it. Sources are an existing
    /// installation of the original (found like the launcher finds it) and the CD in a drive or a mounted ISO:
    /// the installation first (its save games, a 1997 UPGRADE), the CD then fills what is missing (the films of a
    /// minimal installation). Both CDs hold every folder the port needs unpacked; HOLIDAY.EXE is not needed.
    /// Only the game folders are copied, never setup, Video for Windows or other programs. Files that already
    /// exist in the target are never overwritten (an update keeps the save games). Files from a CD are read-only:
    /// the copies get the flag removed, otherwise the game could not save into MAPS.
    /// </summary>
    static class GameData
    {
        public const string Folder = "Spiel";

        static readonly string[] Dirs = { "DATA", "GRAFIK", "TEXTE", "MAPS", "SZENARIO", "FILMHI", "FILMLO", "MUSIK", "SOUND", "SOUNDLO",
                                          "SPRADEU1", "SPRADEU2", "SPRADEU3", "UPGRADE" };

        public static string DataDir(string installDir) { return Path.Combine(installDir, Folder); }

        /// <summary>Root of the first ready CD/DVD drive that holds the game, or null.</summary>
        public static string FindCd()
        {
            foreach (var drive in DriveInfo.GetDrives())
            {
                try
                {
                    if (drive.DriveType == DriveType.CDRom && drive.IsReady && GameDir.Valid(drive.RootDirectory.FullName))
                        return drive.RootDirectory.FullName;
                }
                catch (Exception)
                {
                }
            }
            return null;
        }

        static string Full(string d) { return Path.GetFullPath(d).TrimEnd('\\'); }

        /// <summary>Installation of the original (if any), then the CD (if any); never the target itself.</summary>
        public static List<string> FindSources(string installDir)
        {
            var list = new List<string>();
            var own = Full(DataDir(installDir));
            foreach (var s in new[] { GameDir.Find(), FindCd() })
                if (s != null && !string.Equals(Full(s), own, StringComparison.OrdinalIgnoreCase) &&
                    !list.Exists(x => string.Equals(Full(x), Full(s), StringComparison.OrdinalIgnoreCase)))
                    list.Add(s);
            return list;
        }

        public static bool IsCd(string dir)
        {
            try { return new DriveInfo(Path.GetPathRoot(Path.GetFullPath(dir))).DriveType == DriveType.CDRom; }
            catch (Exception) { return false; }
        }

        /// <summary>Files still to copy (relative path → source file); the first source wins.</summary>
        static SortedDictionary<string, string> Plan(IList<string> sources, string target, out long bytes)
        {
            var plan = new SortedDictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            bytes = 0;
            // Save games come along only with the first copy: on an update (target already a game folder) a save the
            // player deleted would come back, and a found installation of the other edition would add its saves.
            bool update = target != null && GameDir.Valid(target);
            foreach (var src in sources)
            {
                var root = Full(src) + "\\";             // "F:\" as well as "D:\HOLIDAY\"
                var files = new List<string>();
                foreach (var d in Dirs)
                {
                    var p = Path.Combine(root, d);
                    if (Directory.Exists(p)) files.AddRange(Directory.GetFiles(p, "*", SearchOption.AllDirectories));
                }
                foreach (var f in files)
                {
                    var rel = f.Substring(root.Length);
                    if (plan.ContainsKey(rel) || (target != null && File.Exists(Path.Combine(target, rel))))
                        continue;
                    if (update && rel.StartsWith("MAPS\\", StringComparison.OrdinalIgnoreCase) &&
                        !string.Equals(Path.GetFileName(rel), "TUTORIAL.MAP", StringComparison.OrdinalIgnoreCase))
                        continue;
                    plan[rel] = f;
                    bytes += new FileInfo(f).Length;
                }
            }
            return plan;
        }

        /// <summary>Megabytes still to copy from sources to target (for the setup window).</summary>
        public static long SizeMb(IList<string> sources, string target)
        {
            long bytes;
            try { Plan(sources, target, out bytes); } catch (Exception) { return 0; }
            return (bytes + (1 << 20) - 1) >> 20;
        }

        /// <summary>
        /// Copies what target lacks from the sources. progress gets (bytes done, bytes total). Throws on any error
        /// (not enough space, read error); the installer has already listed the folder, so uninstall removes a
        /// half copy as well.
        /// </summary>
        public static void Copy(IList<string> sources, string target, Action<long, long> progress, Action<string> log)
        {
            log = log ?? (s => { });
            long total, done = 0;
            var plan = Plan(sources, target, out total);
            log("Spieldaten von " + string.Join(" + ", sources) + " nach " + target + ": " + plan.Count + " Dateien, " + (total >> 20) + " MB");
            Directory.CreateDirectory(target);
            var root = Path.GetPathRoot(Path.GetFullPath(target));
            if (new DriveInfo(root).AvailableFreeSpace < total + (16L << 20))
                throw new IOException(T.Get("data_nospace", root, (total >> 20) + 16));
            var buf = new byte[1 << 20];
            foreach (var e in plan)
            {
                var dst = Path.Combine(target, e.Key);
                Directory.CreateDirectory(Path.GetDirectoryName(dst));
                using (var i = new FileStream(e.Value, FileMode.Open, FileAccess.Read, FileShare.Read))
                using (var o = new FileStream(dst, FileMode.CreateNew, FileAccess.Write))
                {
                    int n;
                    while ((n = i.Read(buf, 0, buf.Length)) > 0)
                    {
                        o.Write(buf, 0, n);
                        done += n;
                        if (progress != null) progress(done, total);
                    }
                }
                File.SetLastWriteTimeUtc(dst, File.GetLastWriteTimeUtc(e.Value));
                File.SetAttributes(dst, FileAttributes.Normal);          // files from a CD are read-only
            }
            if (!GameDir.Valid(target))
                throw new IOException(T.Get("data_incomplete", target));
            log("  fertig");
        }

        static IEnumerable<string> SaveGames(string dataDir)
        {
            var maps = Path.Combine(dataDir, "MAPS");
            if (!Directory.Exists(maps)) yield break;
            foreach (var f in Directory.GetFiles(maps, "*.map"))
                if (!string.Equals(Path.GetFileName(f), "TUTORIAL.MAP", StringComparison.OrdinalIgnoreCase))
                    yield return f;
        }

        /// <summary>Number of the player's own save games in the data folder (all but the tutorial).</summary>
        public static int CountSaveGames(string dataDir)
        {
            int n = 0;
            foreach (var f in SaveGames(dataDir)) n++;
            return n;
        }

        public static string DefaultSaveBackup()
        {
            return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), "Holiday Island Spielstände");
        }

        /// <summary>Copies the save games to toDir (a name that exists there gets a number).</summary>
        public static int BackupSaveGames(string dataDir, string toDir, Action<string> log)
        {
            int n = 0;
            foreach (var f in SaveGames(dataDir))
            {
                Directory.CreateDirectory(toDir);
                var name = Path.GetFileNameWithoutExtension(f);
                var dst = Path.Combine(toDir, Path.GetFileName(f));
                for (int k = 2; File.Exists(dst); k++)
                    dst = Path.Combine(toDir, name + " (" + k + ")" + Path.GetExtension(f));
                File.Copy(f, dst);
                File.SetAttributes(dst, FileAttributes.Normal);
                if (log != null) log("  gesichert: " + dst);
                n++;
            }
            return n;
        }

        /// <summary>Deletes the data folder with everything in it (read-only files included).</summary>
        public static void Delete(string dataDir)
        {
            if (!Directory.Exists(dataDir)) return;
            foreach (var f in Directory.GetFiles(dataDir, "*", SearchOption.AllDirectories))
                File.SetAttributes(f, FileAttributes.Normal);
            Directory.Delete(dataDir, true);
        }
    }
}
