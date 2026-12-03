#include "werkzeugmarken.h"
#include "../game/actions.h"
#include "../game/build.h"
#include "../game/road.h"
#include "../render/sprite_draw.h"
#include <algorithm>

namespace ui {

namespace {

enum { REC = 40, FRAME_OK = 76, FRAME_BAD = 0x17c };   // DS:120B, seg19:0f04 / 0x17C

bool InSet1358(int o) { return o == 0x0c || o == 0x24 || o == 0xff; }                         // Palme, Strandleben, leer
bool InSet13F8(int g) { return g > 0x3a && g <= 0x5e && !(g >= 0x3b && g <= 0x3e); }        // Fluesse
bool InMapCheck(int x, int y) { return x >= 0 && x <= 250 && y >= 0 && y <= 250; }          // seg7:1fc2

struct Ctx {
    save::MapFile& map;
    const data::GameData& gd;
    int rot;
    save::Bytes& spr;
    int count = 0;                                                     // DS:6FCE
    size_t At(int x, int y) const { return (size_t)x * save::MAPN + (size_t)y; }
    // seg1:3dc9 / 3e0d / 3e8d / 3f15: Objekt, Boden, Hangform, Besitzer; ausserhalb 1..249 0xFF, 2, 0x10, 0
    static bool Inner(int x, int y) { return x >= 1 && x <= 249 && y >= 1 && y <= 249; }
    int Obj(int x, int y) const { return Inner(x, y) ? map.object[At(x, y)] : 0xff; }
    int Gnd(int x, int y) const { return Inner(x, y) ? map.ground[At(x, y)] : 2; }
    int Shp(int x, int y) const { return Inner(x, y) ? map.shape[At(x, y)] : 0x10; }
    int Owner(int x, int y) const { return Inner(x, y) ? map.owner[At(x, y)] : 0; }
    // seg18:4bfa: Hangform der Zelle in der angezeigten Blickrichtung
    int ViewShape(int x, int y) const {
        int s = Shp(x, y);
        if (s < data::GameData::SHAPES) s = gd.viewShape[(size_t)(rot & 3) * data::GameData::SHAPES + s];
        return s & 0xff;
    }
    void W16(size_t p, int v) { if (p + 2 <= spr.size()) { spr[p] = (uint8_t)v; spr[p + 1] = (uint8_t)((unsigned)v >> 8); } }
    void B(size_t p, int v) { if (p < spr.size()) spr[p] = (uint8_t)v; }
    // ein Hilfssprite Art 6 an (x, y) (seg19:0e7f ff.)
    void Mark(int k, int x, int y, int frame) {
        const size_t p = (size_t)k * REC;
        if (p + REC > spr.size()) return;
        W16(p, x); W16(p + 2, y); W16(p + 4, 0); W16(p + 6, 0);
        B(p + 0x14, 1); B(p + 0x15, 1);
        W16(p + 0xa, frame + ViewShape(x, y));
        B(p + 0x16, 1); B(p + 0x17, 6);
        render::PlaceSprite(map, gd, k);                               // seg18:3496
        count++;
    }
    void Cursor(int x, int y, int ox, int oy, int frame, int kind) {   // Satz 0 (seg19:124f)
        if (spr.size() < REC) return;
        W16(0, x); W16(2, y); W16(4, ox); W16(6, oy);
        B(0x14, 1); B(0x15, 1);
        W16(0xa, frame); B(0x17, kind); B(0x16, 1);
        render::PlaceSprite(map, gd, 0);                               // seg18:3496
    }
};

int Blocks(const data::GameData& gd, int b, int col) {
    return b >= 0 && (size_t)b < gd.hausNr.size() && gd.hausNr[(size_t)b].size() > (size_t)col ? gd.hausNr[(size_t)b][(size_t)col] : 1;
}

// seg19:0014 ohne die Strassenvorschau beim Ziehen
void Marks(Ctx& c, const data::HouseTables& h, const std::vector<game::SabotageKind>& kinds, const ToolMarkInput& in) {
    const int tool = in.tool;
    int x0 = std::max(0, std::min(0xfa, in.cellX)), y0 = std::max(0, std::min(0xfa, in.cellY));
    int b = 0;
    if (tool == 8 || tool == 0x15) {
        const int o = c.Obj(in.cellX, in.cellY);
        if (o < 0xff && o != 0x0c) {                                   // seg7:154c: Anker, DS:6FF2 = Objekt
            int ax = x0, ay = y0;
            if (game::BuildingAnchor(c.map, c.gd, in.cellX, in.cellY, ax, ay)) { x0 = ax; y0 = ay; }
            b = o;
        }
    }
    bool bad = false;                                                  // [bp-0xB]: Bild 0x17C statt DS:120B
    if (tool == 0x10) {
        b = 0;
        if (!InMapCheck(x0, y0)) bad = true;
        else if ((!game::BridgeCellAllowed(c.map, c.gd, h, x0, y0) && !game::RoadHereAllowed(c.map, c.gd, h, x0, y0)) ||
                 game::Money(c.map, 1) < game::RoadBuildCost()) bad = true;
        else {
            const int g = c.Gnd(x0, y0);
            bad = g >= 0x37 && g <= 0x5e && !InSet13F8(g);
        }
    } else if (tool == 0x15) {
        bad = true;
        const int k = in.sabotageKind;
        if (InMapCheck(x0, y0) && c.Owner(x0, y0) != 1 && k >= 0 && (size_t)k < kinds.size() &&
            kinds[(size_t)k].cost <= game::Money(c.map, 1)) {
            const int o = c.Obj(x0, y0), g = c.Gnd(x0, y0);
            switch (k) {
            case 0: if (!InSet1358(o)) for (int t : kinds[(size_t)k].targets) if (o == t) bad = false; break;
            case 1: case 2: case 4: case 7: bad = InSet1358(o); break;
            case 3: if (c.Shp(x0, y0) == 0x10 && g == 2) bad = false; break;
            case 5: if (!InSet1358(o) && o < (int)h.info.size() && h.info[(size_t)o].size() > 5 && h.info[(size_t)o][5] == 9) bad = false; break;
            case 6: bad = o != 0x1f; break;
            case 8: if (g > 9 && g < 0x3b) bad = false; break;
            default: break;
            }
        }
    } else if (tool != 8) {                                            // Baurubrik: seg7:04e3
        b = in.building;
        bad = game::CheckBuild(c.map, c.gd, h, 1, b, x0, y0).error != 0;
    }
    const int wx = Blocks(c.gd, b, 3), wy = Blocks(c.gd, b, 4);
    if ((tool == 8 || tool == 0x15) && InSet1358(c.Obj(x0, y0))) return;   // nur ueber einem Gebaeude
    for (int dx = 0; dx < wx; dx++)
        for (int dy = 0; dy < wy; dy++)
            c.Mark(dy + 1 + wy * dx, x0 + dx, y0 + dy, bad ? FRAME_BAD : FRAME_OK);
}

}

void UpdateToolMarks(save::MapFile& map, const data::GameData& gd, const data::HouseTables& h,
                     const std::vector<game::SabotageKind>& kinds, int rot, ToolMarks& st, const ToolMarkInput& in) {
    const int tool = in.tool;
    st.tool = tool; st.count = 0;
    if (!((tool >= 6 && tool <= 7) || (tool >= 8 && tool <= 0x15))) return;
    Ctx c{ map, gd, rot, map.game.Ptr(0x6fd6) };
    if (c.spr.size() < REC) return;
    c.spr[0x17] = 0;                                                   // Satz 0 frei, DS:6FCE = 0
    if (tool == 6 || tool == 7) {                                      // Zelle 16 Pixel ueber der Maus (seg4:3dad)
        st.anim = (st.anim + 1) & 7;
        if (tool == 6) c.Cursor(in.cellX, in.cellY, 0x19, 6, st.anim + 0x10, 0x0e);
        else c.Cursor(in.cellX, in.cellY, 0x19, 6, st.anim + 8, 0x0f);
        return;
    }
    if (tool == 0x10 && in.roadDrag) {                                 // seg19:0018: Vorschau beim Ziehen
        int k = 1;
        for (const auto& cell : in.roadCells) c.Mark(k++, cell.first, cell.second, FRAME_OK);
    } else {
        Marks(c, h, kinds, in);
    }
    st.count = c.count;
    if (tool == 8) { st.anim = (st.anim + 1) & 7; c.Cursor(in.cellX, in.cellY, 0x10, 0, st.anim + 0x3c, 0x0d); }
    if (tool == 0x15) { st.anim = (st.anim + 1) & 7; c.Cursor(in.cellX, in.cellY, 0x16, 0, st.anim + 0x44, 0x10); }
}

}
