// Zugriff auf die Originaldateien. Einzige Stelle, die den Datenordner kennt.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace data {

// Nicht behebbarer Fehler (fehlende oder unerwartete Originaldatei). main() faengt ihn und meldet ihn.
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

void SetDataDir(const std::string& dir);
const std::string& DataDir();
// Ordner der Spielstaende fuer Dateimenue und Ladeliste (Liste, Laden, Speichern): sonst <Datenordner>\MAPS, mit
// --maps-dir ein eigener (Tests, die nicht vom Inhalt des Spielordners abhaengen sollen)
void SetMapsDir(const std::string& dir);
std::string MapsDir();
std::string SaveGamePath(const std::string& name);   // "MAPS\<name>.map" bzw. <MapsDir>\<name>.map
std::vector<uint8_t> ReadFile(const std::string& relPath);   // wirft data::Error

// Extended version (1997 relaunch): the data folder has an UPGRADE\ folder. The 1997 EXE always expects it
// (path variable DS:5404 'Upgrade\', no check); the port only switches the 1997 parts on when it exists, so a
// 1996 data folder behaves exactly as before.
bool Extended();
// SONSTIGE.TXT: the 1997 EXE reads UPGRADE\SONSTIGE.TXT (seg3:3e54, old seg5:3dc4; adds "Loeschen" at the end),
// otherwise TEXTE\SONSTIGE.TXT
std::string OtherTextsPath();

}
