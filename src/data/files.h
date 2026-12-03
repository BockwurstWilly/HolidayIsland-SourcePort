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

}
