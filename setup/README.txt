Holiday Island Port 1.0.0
=========================

[Deutsch]  [English below]

Was ist das?
  Ein Nachbau von Holiday Island (Sunflowers, 1996) für Windows 10 und 11. Das Original ist ein 16-Bit-Programm
  und läuft auf heutigem Windows nur mit Umwegen. Der Port spielt dieselbe Insel mit denselben Regeln, Fenstern,
  Filmen, Geräuschen und derselben Musik - in hoher Auflösung, im Vollbild oder Fenster.

Was brauche ich?
  - Windows 10 oder 11 (64 Bit)
  - eine Installation des Originalspiels (Ordner mit HOLIDAY.EXE, DATA, GRAFIK, TEXTE, am besten auch FILMHI,
    MUSIK, SOUND und SPRADEU1-3). Der Port liefert keine Spieldateien mit.
    War das Original als Minimalinstallation eingerichtet (Filme auf der CD), den Inhalt der CD in den Spielordner
    kopieren - sonst läuft das Spiel ohne Filme.

Installation
  1. HolidayPort_Setup.exe starten, "Installieren". Keine Administratorrechte nötig; Ziel ist
     %LOCALAPPDATA%\Programs\Holiday Island Port.
  2. Den Starter "Holiday Island Port" öffnen. Er sucht die Originalinstallation selbst; wenn nicht, unter
     "Spiel" > "Spielordner" den Ordner wählen.
  3. "Spielen".
  Erneutes Ausführen des Setups aktualisiert und behält die Einstellungen.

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
  Wie im Original im Ordner MAPS des Spiels. Sie sind mit dem Original austauschbar.

Entfernen
  Windows-Einstellungen > Apps > "Holiday Island Port" oder Startmenü > "Holiday Island Port entfernen".
  Entfernt alles, was das Setup und der Port angelegt haben. Das Originalspiel und seine Spielstände bleiben.

Bekannt
  - Abweichungen vom Original stehen im Starter unter "Spiel" (abschaltbar mit "Originalgetreu").

[English]

What is it?
  A rebuild of Holiday Island (Sunflowers, 1996) for Windows 10 and 11. The original is a 16-bit program and only
  runs on current Windows through detours. The port plays the same island with the same rules, windows, movies,
  sounds and music - at high resolution, fullscreen or windowed.

What do I need?
  - Windows 10 or 11 (64-bit)
  - an installation of the original game (folder with HOLIDAY.EXE, DATA, GRAFIK, TEXTE, ideally also FILMHI,
    MUSIK, SOUND and SPRADEU1-3). The port ships no game files.
    If the original was installed as a minimal installation (movies on the CD), copy the CD's contents into the
    game folder - otherwise the game runs without movies.

Installation
  1. Run HolidayPort_Setup.exe, "Install". No administrator rights needed; target is
     %LOCALAPPDATA%\Programs\Holiday Island Port.
  2. Open the launcher "Holiday Island Port". It finds the original installation by itself; if not, choose the
     folder under "Game" > "Game folder".
  3. "Play".
  Running the setup again updates and keeps the settings.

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
  As in the original, in the game's MAPS folder. They are interchangeable with the original.

Uninstall
  Windows Settings > Apps > "Holiday Island Port" or Start menu > "Uninstall Holiday Island Port".
  Removes everything the setup and the port created. The original game and its save games stay.

Known
  - Deviations from the original are listed in the launcher under "Game" (all off with "As the original").

[Technik / Technical]
  holiday_port.exe     das Spiel (C++17, SDL3), statisch gelinkte Laufzeit / the game, static runtime
  SDL3.dll             Fenster, Eingabe, Ton / window, input, audio (zlib license)
  HolidayLauncher.exe  Starter (.NET Framework 4, in Windows 10/11 enthalten / included)
  holiday_port.ini     Einstellungen des Starters / launcher settings ([port], [fixes])
  holiday_port.log     Fehlermeldungen / error log
  uninstall.exe, install.lst   Deinstallation / uninstall
  Setup-Schalter / switches: /install /uninstall /silent /dir="..." /nodesktop

Credits
  Made by BockwurstWilly using Claude (Anthropic).
  Holiday Island (C) 1996 Sunflowers. Lizenz / license: PolyForm Noncommercial 1.0.0 (own code), SDL3: zlib.
  Kommerzielle Nutzung nur nach Absprache / commercial use only by arrangement.
