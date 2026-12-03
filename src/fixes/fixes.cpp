#include "fixes.h"
#include <cstring>

namespace fixes {

// Neue Eintraege: { "kurzer_name", "Beschreibung", Standardwert, Standardwert }
static std::vector<Fix> g_fixes = {
    { "meldung_nach_laden",
      "Ein Spielstand, der mit offenem Meldungsfenster gespeichert wurde (DS:0067 = 1), laedt im Original angehalten "
      "und ohne Fenster; das Spiel laesst sich dann nicht fortsetzen. Der Port zeigt das Meldungsfenster mit der "
      "aktuellen Meldung, das Schliessen setzt das Spiel fort.", true, true },
    { "fenster_im_bild",
      "Gespeicherte Fensterlagen (seg3:08d7) stammen vom Desktop des Speichernden und werden im Original nur nach "
      "rechts/unten und mit der Hoehe beim Laden (oft 0) begrenzt; Fenster koennen so teilweise ausserhalb des Bildes "
      "liegen. Der Port holt sie ganz ins Bild.", true, true },
    { "fenster_vorn_halten",
      "Im Original aktiviert Windows bei jedem Mausklick das angeklickte Fenster: ein Klick auf Karte oder Rahmen holt "
      "den Hauptschirm vor Baumenue, Geldmenue, Uebersicht und Sabotagemenue (sie bleiben offen, sind aber verdeckt, "
      "bis ihr Knopf sie wieder holt); ein Klick in eines dieser Fenster holt es vor die anderen. Am Original gemessen "
      "(26.11.). Ebenso holt das Spiel beim Zurueckkehren ins Programm (z. B. nach Alt+Tab) alle Fenster und zuletzt den "
      "Hauptschirm nach vorn (seg3:2a5a). Der Port laesst die Fenster sichtbar und holt den Hauptschirm nur dort nach vorn, wo das Spiel es "
      "selbst tut.", true, true },
    { "sabotage_im_bild",
      "Das Sabotagemenue (TSabowin) steht im Original fest bei Left 300, Top 167 und ist 411 Pixel breit; in einem 640 "
      "Pixel breiten Bild ragt es 71 Pixel ueber den rechten Rand, bis man es zieht (seg6:2ecc begrenzt erst dann). "
      "Der Port holt es beim Oeffnen ganz ins Bild.", true, true },
    { "lange_dateinamen",
      "Das Original (Win16) findet nur Dateien mit 8.3-Namen: ein Spielstand, dessen Name laenger als acht Zeichen ist "
      "(z. B. von Hand umbenannt), fehlt in Dateimenue und Ladeliste (am Original gemessen, 27.11.). Der Port zeigt ihn "
      "und kuerzt den Namen in der Anzeige auf die Listenbreite.", true, true },
    { "tutorial_ende_1996",
      "Gewinnt man das Tutorial mit den Daten von 1996, schreibt das Original den Bestenlisten-Eintrag hinter seine "
      "Tabelle (seg9:1c2f) und stuerzt mit einer Schutzverletzung ab: kein Schlussbild, das Spiel laeuft weiter (am "
      "Original gemessen, 03.12.). Der Port zeigt das Schlussbild ohne Eintrag, wie die EXE von 1997.", true, true },
};
static bool g_original = false;

std::vector<Fix>& All() { return g_fixes; }

bool Enabled(const char* id) {
    if (g_original) return false;
    for (const Fix& f : g_fixes) if (!strcmp(f.id, id)) return f.enabled;
    return false;
}

bool Set(const std::string& id, bool on) {
    for (Fix& f : g_fixes) if (id == f.id) { if (!g_original) f.enabled = on; return true; }
    return false;
}

void SetOriginalMode(bool on) { g_original = on; }

}
