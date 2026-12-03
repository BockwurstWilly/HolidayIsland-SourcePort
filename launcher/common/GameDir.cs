using System;
using System.Collections.Generic;
using System.IO;

namespace HolidayPort
{
    /// <summary>
    /// Finds the user's installation of the original Holiday Island. The Win16 setup of 1996 wrote no registry
    /// keys (only HOLIDAY.CFG and SETUP.DAT in its own folder), so the folder is recognised by its files.
    /// </summary>
    static class GameDir
    {
        /// <summary>Holds what the port needs to start: DATA\HAUSDATA.DAT, GRAFIK and TEXTE.</summary>
        public static bool Valid(string dir)
        {
            try
            {
                return !string.IsNullOrEmpty(dir) &&
                       File.Exists(Path.Combine(dir, "DATA", "HAUSDATA.DAT")) &&
                       Directory.Exists(Path.Combine(dir, "GRAFIK")) &&
                       Directory.Exists(Path.Combine(dir, "TEXTE"));
            }
            catch (Exception)
            {
                return false;
            }
        }

        public static bool HasFilms(string dir)
        {
            return Directory.Exists(Path.Combine(dir, "FILMHI")) || Directory.Exists(Path.Combine(dir, "FILMLO"));
        }

        /// <summary>
        /// The folder the user picked may be a parent or the HOLIDAY.EXE itself: accept the folder or one level
        /// below it (e.g. "D:\Spiele" with "D:\Spiele\HOLIDAY").
        /// </summary>
        public static string Normalize(string dir)
        {
            if (string.IsNullOrEmpty(dir))
                return null;
            if (File.Exists(dir))
                dir = Path.GetDirectoryName(dir);
            if (Valid(dir))
                return dir;
            try
            {
                foreach (var sub in Directory.GetDirectories(dir))
                    if (Valid(sub))
                        return sub;
            }
            catch (Exception)
            {
            }
            return null;
        }

        /// <summary>Common places: \HOLIDAY on every fixed drive (the setup's default was C:\HOLIDAY),
        /// \Spiele\HOLIDAY, \Games\HOLIDAY, Program Files, and one level below the drive root.</summary>
        public static string Find()
        {
            var tried = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            Func<string, string> test = d =>
            {
                if (d == null || !tried.Add(d))
                    return null;
                return Valid(d) ? d : null;
            };
            var roots = new List<string>();
            foreach (var drive in DriveInfo.GetDrives())
            {
                try
                {
                    if (drive.IsReady && (drive.DriveType == DriveType.Fixed || drive.DriveType == DriveType.Removable))
                        roots.Add(drive.RootDirectory.FullName);
                }
                catch (Exception)
                {
                }
            }
            string[] names = { "HOLIDAY", "Holiday Island", "HOLIDAYISLAND", @"Spiele\HOLIDAY", @"Spiele\Holiday Island", @"Games\HOLIDAY",
                               @"Games\Holiday Island", @"Sunflowers\HOLIDAY", @"Sunflowers\Holiday Island" };
            foreach (var r in roots)
                foreach (var n in names)
                {
                    var hit = test(Path.Combine(r, n));
                    if (hit != null)
                        return hit;
                }
            foreach (var pf in new[] { Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86), Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles) })
                foreach (var n in new[] { "HOLIDAY", "Holiday Island", @"Sunflowers\Holiday Island" })
                {
                    var hit = pf.Length > 0 ? test(Path.Combine(pf, n)) : null;
                    if (hit != null)
                        return hit;
                }
            // one level below every drive root, then two (e.g. D:\Spiele\Holiday Island 1996)
            foreach (var r in roots)
            {
                string[] dirs;
                try { dirs = Directory.GetDirectories(r); } catch (Exception) { continue; }
                foreach (var d in dirs)
                {
                    var hit = test(d);
                    if (hit != null)
                        return hit;
                    string[] subs;
                    try { subs = Directory.GetDirectories(d); } catch (Exception) { continue; }
                    foreach (var s in subs)
                    {
                        hit = test(s);
                        if (hit != null)
                            return hit;
                    }
                }
            }
            return null;
        }
    }
}
