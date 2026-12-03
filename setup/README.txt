Holiday Island Port 1.2.0
=========================

[Deutsch]  [English below]

Was ist das?
  Ein Nachbau von Holiday Island (Sunflowers, 1996) für Windows 10 und 11. Das Original ist ein 16-Bit-Programm
  und läuft auf heutigem Windows nur mit Umwegen. Der Port spielt dieselbe Insel mit denselben Regeln, Fenstern,
  Filmen, Geräuschen und derselben Musik - in hoher Auflösung, im Vollbild oder Fenster.

Was brauche ich?
  - Windows 10 oder 11 (64 Bit)
  - das Originalspiel: eine Installation (Ordner mit DATA, GRAFIK, TEXTE) und/oder die CD im Laufwerk bzw. ein
    eingebundenes CD-Abbild. Der Port liefert keine Spieldateien mit; das Setup übernimmt sie (rund 200 MB).

Installation
  1. HolidayPort_Setup.exe starten. Keine Administratorrechte nötig; Ziel ist
     %LOCALAPPDATA%\Programs\Holiday Island Port, mit "Ändern …" frei wählbar.
  2. Unter "Spieldaten übernehmen von" steht, was das Setup gefunden hat: die Installation des Originals und/oder
     die CD (fehlende Filme einer Minimalinstallation kommen von der CD). Mit "Ändern …" einen anderen Ordner oder
     das CD-Laufwerk wählen. "Installieren" kopiert die Spieldaten in den Unterordner Spiel des Programmordners
     und richtet den Starter darauf ein. Das Original selbst wird nicht verändert.
  3. Den Starter "Holiday Island Port" öffnen, "Spielen".
  Erneutes Ausführen des Setups aktualisiert, behält die Einstellungen und Spielstände und ergänzt nur fehlende
  Spieldaten.

Starter
  Grafik          Vollbild oder Fenster, Vergrößerung (Automatisch: etwa 720 Bildzeilen), VSync
  Ton             Ton und Musik an/aus. Lautstärken, Musikstücke und Sprachausgabe stellt man im Spiel
                  unter Optionen ein, wie im Original.
  Spiel           Spielordner (Ort der Originalinstallation); Spielweise "Originalgetreu" schaltet alle
                  Korrekturen ab, "Mit Korrekturen" erlaubt einzelne: Meldung nach dem Laden, Fenster im Bild
                  halten, Menüs beim Bauen sichtbar lassen (im Original verschwinden Bau-, Geldmenü, Übersicht
                  und Sabotagemenü beim Klick auf die Karte hinter dem Hauptfenster), Sabotagemenü im Bild halten
                  (im Original ragt es über den rechten Rand), Lange Dateinamen anzeigen (das Original zeigt
                  Spielstände mit mehr als 8 Zeichen im Namen nicht an); Vorspann, Scrollen am Bildrand,
                  Sprache des Starters.

Tasten
  Pfeiltasten scrollen, Q / E drehen die Ansicht, 1-8 Vergrößerung, F12 Bildschirmfoto (screenshot.bmp im
  Programmordner), M schaltet das Scrollen am Bildrand. Alles andere wie im Original (siehe Handbuch).

Spielstände
  Im Ordner Spiel\MAPS des Programmordners. Sie sind mit dem Original austauschbar; Spielstände der
  Originalinstallation werden beim Installieren mit übernommen.

Erweiterte Version (1997)
  Stammen die Spieldaten von der "Erweiterten Version" (Relaunch 1997, Ordner UPGRADE), spielt der Port sie mit
  allen Neuerungen: zwölf Szenarien (darunter "B & B only" ohne Hotels), zweite Bestenliste, Spielstände löschen
  im Dateimenü und die geänderten Regeln der EXE von 1997. Spielstände beider Fassungen lassen sich laden.

Updates
  Der Starter sucht einmal am Tag auf GitHub nach einer neuen Version (abschaltbar unter "Info", dort auch
  "Jetzt suchen"). "Update … installieren" lädt das Setup der neuen Version, prüft seine Prüfsumme und
  aktualisiert; der Starter öffnet sich danach wieder. Einstellungen, Spielstände und Spieldaten bleiben.

Entfernen
  Windows-Einstellungen > Apps > "Holiday Island Port" oder Startmenü > "Holiday Island Port entfernen".
  Entfernt alles, was das Setup und der Port angelegt haben, auch die übernommenen Spieldaten und die
  Spielstände darin. Eigene Spielstände sichert das Fenster vorher nach Dokumente\Holiday Island Spielstände
  (Häkchen "Eigene Spielstände vorher sichern", vorab gesetzt; abwählen, um alles zu entfernen). Eine Installation des Originals bleibt unberührt.

Bekannt
  - Abweichungen vom Original stehen im Starter unter "Spiel" (abschaltbar mit "Originalgetreu").

[English]

What is it?
  A rebuild of Holiday Island (Sunflowers, 1996) for Windows 10 and 11. The original is a 16-bit program and only
  runs on current Windows through detours. The port plays the same island with the same rules, windows, movies,
  sounds and music - at high resolution, fullscreen or windowed.

What do I need?
  - Windows 10 or 11 (64-bit)
  - the original game: an installation (folder with DATA, GRAFIK, TEXTE) and/or the CD in a drive or a mounted
    CD image. The port ships no game files; the setup copies them (about 200 MB).

Installation
  1. Run HolidayPort_Setup.exe. No administrator rights needed; target is
     %LOCALAPPDATA%\Programs\Holiday Island Port, any other with "Change …".
  2. "Copy the game data from" shows what the setup found: the original's installation and/or the CD (movies
     missing from a minimal installation come from the CD). "Change …" picks another folder or the CD drive.
     "Install" copies the game data into the subfolder Spiel of the program folder and sets up the launcher
     for it. The original itself is not changed.
  3. Open the launcher "Holiday Island Port", "Play".
  Running the setup again updates, keeps settings and save games, and only adds missing game data.

Launcher
  Graphics        fullscreen or window, scaling (automatic: about 720 lines), VSync
  Sound           sound and music on/off. Volumes, music tracks and speech are set in the game's options,
                  as in the original.
  Game            game folder (location of the original installation); mode "As the original" turns all
                  fixes off, "With fixes" allows single ones: news after loading, keep windows on screen,
                  keep menus visible while building (in the original the build and money menus, the overview
                  and the sabotage menu disappear behind the main window when you click the map), keep sabotage
                  menu on screen (in the original it reaches past the right edge), show long file names (the
                  original does not list save games with more than 8 characters in their name); intro, edge
                  scrolling, launcher language.

Keys
  Arrow keys scroll, Q / E rotate the view, 1-8 scaling, F12 screenshot (screenshot.bmp in the program folder),
  M toggles edge scrolling. Everything else as in the original (see its manual).

Save games
  In the folder Spiel\MAPS of the program folder. They are interchangeable with the original; save games of the
  original installation are copied along when installing.

Extended version (1997)
  If the game data come from the "Erweiterte Version" (1997 relaunch, folder UPGRADE), the port plays it with all
  its additions: twelve scenarios (among them "B & B only" without hotels), a second high score list, deleting
  save games in the file menu and the changed rules of the 1997 EXE. Save games of both editions load.

Updates
  Once a day the launcher looks on GitHub for a new version (can be turned off under "About", which also has
  "Check now"). "Install update …" downloads the new version's setup, checks its checksum and updates; the
  launcher opens again afterwards. Settings, save games and game data are kept.

Uninstall
  Windows Settings > Apps > "Holiday Island Port" or Start menu > "Uninstall Holiday Island Port".
  Removes everything the setup and the port created, the copied game data and the save games in it included.
  The window backs up own save games to Documents\Holiday Island Spielstände first ("Back up my save games
  first", ticked by default; untick to remove everything).
  An installation of the original stays untouched.

Known
  - Deviations from the original are listed in the launcher under "Game" (all off with "As the original").

[Technik / Technical]
  holiday_port.exe     das Spiel (C++17, SDL3), statisch gelinkte Laufzeit / the game, static runtime
  SDL3.dll             Fenster, Eingabe, Ton / window, input, audio (zlib license)
  HolidayLauncher.exe  Starter (.NET Framework 4, in Windows 10/11 enthalten / included)
  holiday_port.ini     Einstellungen des Starters / launcher settings ([port], [fixes])
  holiday_port.log     Fehlermeldungen / error log
  uninstall.exe, install.lst   Deinstallation / uninstall
  Setup-Schalter / switches: /install /uninstall /silent /dir="..." /nodesktop /nostartmenu /lang=de|en
                             /source="..." /nodata /savesto="..."

Credits
  Made by BockwurstWilly using Claude (Anthropic).
  Holiday Island (C) 1996 Sunflowers. Lizenz / license: PolyForm Noncommercial 1.0.0 (own code), SDL3: zlib.
  Kommerzielle Nutzung nur nach Absprache / commercial use only by arrangement.
