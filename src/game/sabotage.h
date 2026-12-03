// Sabotage (seg21, Sabotagemenue TSabowin) und laufende Aktionen der Tabelle DS:705A. Nachbau von
//   seg21:1f65  Sabotage eines Spielers an Zelle (x, y) beginnen: Ziel pruefen je Art, dann seg21:1d5e
//   seg21:1d5e  Kosten abbuchen, Random(100) < 30: misslungen (Random(100) < 50: nur Meldung 0x1C, sonst erwischt
//               seg21:1b31: Ruf - 50 und Meldung), sonst freien Eintrag der Tabelle belegen und seg21:19d2
//   seg21:19d2  Sofortwirkung und Meldung je Art
//   seg21:1182  Tageswirkung je Art (Teilschritt 2 des Tages, aus seg21:117e), dann Resttage - 1
//   seg21:0e17  Flugzeug am sabotierten Flughafen abgestuerzt: Resttage := 1 (Meldung 0x42 am naechsten Tag)
// Arten (TEXTE\SABOTAGE.TXT): 0 Piranhas, 1 Sprengladung, 2 Stinkbombe, 3 Haitaucher, 4 Ratten, 5 Schmierseife,
// 6 Bauzeit, 7 Rufmord, 8 Strassen. Eintrag der Tabelle: Byte 0 Spieler, 1 Besitzer des Ziels, 2 Art, Word 3/5 Ort,
// Word 7 Resttage, Byte 9 aktiv. Nach dem Code uebertragen, am Original noch nicht geprueft.
#pragma once
#include "random.h"
#include "../data/gamedata.h"
#include "../data/housedata.h"
#include "../save/mapfile.h"
#include <vector>

namespace game {

struct SabotageKind {
    long cost = 0;          // Einheiten von 10 DM (DS:65BC + Art * 0x232 + 0x222)
    int targets[6] = { 255, 255, 255, 255, 255, 255 };   // erlaubte Gebaeude (+0x226), 255 = keins; nur Art 0 nutzt sie
};
// TEXTE\SABOTAGE.TXT: zwei Kopfzeilen, dann je Art Name, Bild, Beschreibung, Zieltext, Kosten, sechs Gebaeude
std::vector<SabotageKind> LoadSabotageKinds();   // wirft data::Error

// seg21:1f65(player, kind, x, y). Liefert die Meldung des Originals (seg7:232d) oder 0: 0x16 ausserhalb der Karte,
// 0x19 eigenes Gebaeude, 0x0E zu wenig Geld (nur Spieler 1), 0x1A falsches Ziel.
int StartSabotage(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                  const std::vector<SabotageKind>& kinds, Random& rng, int player, int kind, int x, int y);

// seg21:1182: ein Tag fuer die Tabelle DS:705A (Wirkungen je Art und Resttage). Liefert die Zahl fehlender Wirkungen.
int SabotageDay(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h, Random& rng);

// seg21:0e17(x, y): Flugzeug an (x, y) abgestuerzt; laeuft dort eine Schmierseife (Art 5), Resttage := 1
void SabotagePlaneCrashed(save::MapFile& map, const data::GameData& gd, int x, int y);

}
