#include "gamedata.h"

namespace data {

const Atlas* GameData::HouseAtlas(int wo) const {
    switch (wo) {
        case 0: return &palm;   case 1: return &haus1;  case 2: return &haus6;
        case 4: return &haus5;  case 7: return &ground; case 9: return &haus9;
        case 15: return &flug;  default: return nullptr;
    }
}

// Zuordnung per Maskentest ueber alle Zeilen von ANIMDAT1 ermittelt (docs/NOTES.md)
const Atlas* GameData::SpritePage(int page) const {
    switch (page) {
        case 3: return &buildingAnim;  case 5: return &vehicles;
        case 7: return &ground;        case 11: return &groundAnim;
        default: return nullptr;
    }
}

// Datendateien wie seg7:2e89 -> seg7:2d80 (Speicher) und seg7:2e48 (zwoelf Leser in seg10: 2dff, 2ed8, 2fbd, dann
// seg10:3098 GROUNDNR.DAT, seg10:3172 GFXPOS.DAT, seg10:3256 STRASPOS.DAT, seg10:3339 FLUSSPOS.DAT, 341c, 34ee, 387c,
// 358f, 36b2). Der Port liest die Tabellen ueber LoadTable; aus DARSTELL.DAT (seg11:271b, im Original elf Felder ab
// DS:667E) nur die drei Ansichtstabellen, die uebrigen Felder kommen aus dem Spielstand (seg11:313a).
GameData LoadGameData() {
    GameData g;
    g.ground = LoadBmp("GFXGROUN.BMP"); g.palm = LoadBmp("GFXPALM2.BMP");
    g.haus1 = LoadBmp("GFXHAUS1.BMP"); g.haus5 = LoadBmp("GFXHAUS5.BMP");
    g.haus6 = LoadBmp("GFXHAUS6.BMP"); g.haus9 = LoadBmp("GFXHAUS9.BMP");
    g.flug = LoadBmp("GFXFLUG.BMP");
    g.groundAnim = LoadBmp("GROUNDAN.BMP"); g.buildingAnim = LoadBmp("GRANIM2.BMP"); g.vehicles = LoadBmp("AUTO.BMP");
    g.animFrames = LoadTable("ANIMDAT1.DAT", 11, false);
    g.animRails = LoadTable("ANIMDAT4.DAT", 3, false);
    g.groundPos = LoadTable("GROUNPOS.DAT", 6, false);
    g.groundNr  = LoadTable("GROUNDNR.DAT", 2, false);
    g.gfxPos    = LoadTable("GFXPOS.DAT", 6, false);
    g.strasPos  = LoadTable("STRASPOS.DAT", 6, false);
    g.flussPos  = LoadTable("FLUSSPOS.DAT", 6, false);
    g.hausPos   = LoadTable("HAUSPOS.DAT", 12, true);
    g.hausNr    = LoadTable("HAUSNR.DAT", 8, false);
    g.viewShape = LoadNamedBlock("DARSTELL.DAT", "AnsichtFormkorrektur", 4 * GameData::SHAPES);
    g.viewRiver = LoadNamedBlock("DARSTELL.DAT", "AnsichtFlusskorrektur", 4 * GameData::RIVERS);
    g.viewRoad  = LoadNamedBlock("DARSTELL.DAT", "AnsichtStrassenkorrektur", 4 * GameData::ROADS);
    return g;
}

}
