// Kenndaten der 127 Gebaeudearten und die Texte dazu, so wie das Original sie beim Start einliest
// (seg10:3426 HAUSPREI.DAT, seg10:34f8 HAUSDATA.DAT, seg10:3599 HAUSNAME.TXT, seg10:36bc AUSWAHL.TXT,
// seg5:3dc4 SONSTIGE.TXT, gerufen aus seg5:3ea6, das vorher den Speicher fuer die vier Texttabellen holt).
// Alle Texte sind Windows-1252.
#pragma once
#include <string>
#include <vector>

namespace data {

struct HouseTables {
    enum { COUNT = 127 };
    // HAUSPREI.DAT (DS:736E, 16 Bytes je Haus): Preis, Unterhalt, Miete bzw. Umsatz - in Einheiten des
    // Waehrungsfaktors (angezeigt wird Wert * currencyFactor)
    struct Price { long price = 0, upkeep = 0, income = 0; };
    std::vector<Price> prices;
    // HAUSDATA.DAT (DS:7372, 10 Words je Haus). Benannt sind bisher nur die Spalten, die das Baumenue zeigt:
    //   1 Bauzeit, 2 Zeiteinheit (Index in timeUnits), 3 Kapazitaet, 5 Bauart (Baumenue-Rubrik ueber DS:00EA),
    //   6 = 1: nur einmal baubar, 7 != 0: Vorschau auf Gras statt Sand
    std::vector<std::vector<int>> info;
    std::vector<std::string> names;        // HAUSNAME.TXT, zweiter Abschnitt (DS:736A), lange Namen
    std::vector<std::string> shortNames;   // HAUSNAME.TXT, erster Abschnitt (DS:7366)
    std::vector<std::string> timeUnits;    // AUSWAHL.TXT: Tag, Tage, Woche, Wochen, Monat, Monate, Jahr, Jahre
    long currencyFactor = 1;               // SONSTIGE.TXT "Waehrungsfaktor" (DS:7346), 10 in der deutschen Fassung
    std::vector<std::string> otherTexts;   // SONSTIGE.TXT, die 24 _TXT..._-Eintraege (DS:734E); [5] = "DM"
    std::vector<std::string> errors;       // FEHLER.TXT (DS:734A), ohne die Nummer am Zeilenanfang; Meldung n = errors[n-1]
    char thousandsSep = '.';               // MODATYP.DAT "Land": D -> '.', F -> '_', sonst ',' (DS:64BE)
};

HouseTables LoadHouseTables();             // wirft data::Error

// Textdatei zeilenweise (ohne CR/LF), relativ zum Datenordner
std::vector<std::string> ReadTextLines(const std::string& relPath);

// Geldbetrag wie seg7:11a0: Wert * Waehrungsfaktor, Tausender getrennt (seg7:0fdd), ohne Einheit
std::string FormatPrice(const HouseTables& t, long value);

}
