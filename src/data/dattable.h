// Texttabellen aus DATA\*.DAT: Zahlenspalten zu je 5 Zeichen, Kommentare in {...} oder dahinter.
#pragma once
#include <string>
#include <vector>

namespace data {

typedef std::vector<int> Row;

// keepEmpty = true: Zeilennummer bleibt Tabellenindex (HAUSPOS.DAT), ungueltige Zeilen werden leer.
// keepEmpty = false: nur Zeilen mit mindestens `cols` Zahlen.
std::vector<Row> LoadTable(const std::string& name, int cols, bool keepEmpty);

// Benannter Zahlenblock aus einer Datei im Stil von DARSTELL.DAT ("Name:array[...] of ... =" und danach
// Zahlen ueber beliebig viele Zeilen). Liefert genau `count` Zahlen, wirft data::Error sonst.
std::vector<int> LoadNamedBlock(const std::string& name, const std::string& blockName, int count);

}
