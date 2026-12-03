// Bewegung der Sprites (seg19:5293 mit seg20:109f, seg19:2ce5, seg18 Fahrzeuge). Wird in den Rumpf von Ctx
// (sprites.cpp) eingebunden. Uebertragen aus Ghidra-Dekompilat und Assembler; am Original noch NICHT geprueft.
// Feldbedeutung je Art: docs/NOTES.md, Abschnitt Sprite-System.

    // ------------------------------------------------------------------ Datensegment-Konstanten und Karten
    static int DsW(int a) {
        using namespace dsconst;
        if (a >= LO && a + 1 < HI) return (int16_t)(kBlob[a - LO] | kBlob[a - LO + 1] << 8);
        if (a >= LO2 && a + 1 < HI2) return (int16_t)(kBlob2[a - LO2] | kBlob2[a - LO2 + 1] << 8);
        return 0;
    }
    static int DsB(int a) { using namespace dsconst; return (a >= LO && a < HI) ? kBlob[a - LO] : 0; }
    // DS:3C2E (im Spielstand): Schritt je Fahrtrichtung 0..4 der Fahrzeuge
    int RoadDx(int d) const { const save::Bytes& t = map.game.Ds(0x3c2e); return (int16_t)(t[(size_t)d * 4] | t[(size_t)d * 4 + 1] << 8); }
    int RoadDy(int d) const { const save::Bytes& t = map.game.Ds(0x3c2e); return (int16_t)(t[(size_t)d * 4 + 2] | t[(size_t)d * 4 + 3] << 8); }
    // DS:3660: Schritt je Richtung 0..7 (Schiffe, Flugzeuge, Wale)
    static int StepX(int d) { return DsW(0x3660 + d * 4); }
    static int StepY(int d) { return DsW(0x3662 + d * 4); }
    static int Wrap8(int d) { return d < 8 ? (d < 0 ? d + 8 : d) : d - 8; }               // seg20:0497

    int32_t L(int slot, int o) const { return (int32_t)((uint32_t)(uint16_t)W(slot, o) | (uint32_t)(uint16_t)W(slot, o + 2) << 16); }
    int Kind(int slot) const { return spr[(size_t)slot * REC + SPR_KIND]; }

    int Ground(int x, int y) const { return Inner(x, y) ? ground[(size_t)x * MAPN + y] : 2; }     // seg1:3e0d
    int Shape(int x, int y) const { return Inner(x, y) ? shape[(size_t)x * MAPN + y] : 0x10; }    // seg1:3e8d
    int SprAt(int x, int y) const { return Inner(x, y) ? cellMap[(size_t)x * MAPN + y] : 0; }     // seg1:3d54(0, y, x)
    // Lesen/Schreiben der Karten 551C/5520 ohne Pruefung wie im Original (ausserhalb der Karte: 0xFF bzw. ausgelassen)
    static int Get(const save::Bytes& m, int x, int y) {
        const long c = (long)x * MAPN + y;
        return (c >= 0 && (size_t)c < m.size()) ? m[(size_t)c] : 0xff;
    }
    static void Put(save::Bytes& m, int x, int y, int v) {
        const long c = (long)x * MAPN + y;
        if (c >= 0 && (size_t)c < m.size()) m[(size_t)c] = (uint8_t)v;
    }
    int ViewShape(int x, int y) const {                                                       // seg18:4bfa
        const save::Bytes& t = map.game.Ptr(0x667e);
        const size_t k = (size_t)view * 19 + (size_t)Shape(x, y);
        return k < t.size() ? t[k] : 0;
    }
    int CornerHeight(int x, int y) const {                                                    // seg18:4c27 -> seg11:075e
        if (x < 0 || x > 250 || y < 0 || y > 250) return 0;
        switch (view) {
        case 0: return height[(size_t)x * MAPN + y];
        case 1: return x < 1 ? 0 : height[(size_t)(x - 1) * MAPN + y];
        case 2: return (x < 1 || y < 1) ? 0 : height[(size_t)(x - 1) * MAPN + y - 1];
        default: return y < 1 ? 0 : height[(size_t)x * MAPN + y - 1];
        }
    }
    int FrameW(int f) const { return (f >= 0 && (size_t)f < gd.animFrames.size() && gd.animFrames[(size_t)f].size() > 1) ? gd.animFrames[(size_t)f][1] : 0; }
    int FrameH(int f) const { return (f >= 0 && (size_t)f < gd.animFrames.size() && !gd.animFrames[(size_t)f].empty()) ? gd.animFrames[(size_t)f][0] : 0; }
    // Ptr(0x6FC6) = ANIMDAT4: Schiene r, Punkt p, Spalte c (x, y, Richtung)
    int Rail(int r, int p, int c) const {
        const long k = (long)r * 16 + p;
        return (k >= 0 && (size_t)k < gd.animRails.size() && gd.animRails[(size_t)k].size() > (size_t)c) ? gd.animRails[(size_t)k][(size_t)c] : 0;
    }
    // Ptr(0x6FE2): Bahn b, Punkt p, Word c (Flugzeuge, Art 0x2E)
    int Path(int b, int p, int c) const {
        const save::Bytes& t = map.game.Ptr(DS_PATHS_2E);
        const long o = (long)b * 0xba + (long)p * 6 + c * 2;
        return (o >= 0 && (size_t)o + 1 < t.size()) ? (int16_t)(t[(size_t)o] | t[(size_t)o + 1] << 8) : 0;
    }
    // Ptr(0x6FDA): Fahrweg r, Punkt p, Byte c (Versatz x, y, Richtung, Kennzeichen)
    int Way(int r, int p, int c) const {
        const save::Bytes& t = map.game.Ptr(0x6fda);
        const long o = (long)r * 0xbc + (long)p * 4 + c;
        return (o >= 0 && (size_t)o < t.size()) ? t[(size_t)o] : 0;
    }
    // Ptr(0x6FDE): naechster Fahrweg je Strassenstueck (Bodentyp - 10) und Richtung
    int NextWay(int g, int d) const {
        const save::Bytes& t = map.game.Ptr(0x6fde);
        const long o = (long)(g - 10) * 4 + d;
        return (o >= 0 && (size_t)o < t.size()) ? t[(size_t)o] : 0;
    }
    static int Look(int v, int d) { return DsW(0x33f0 + v * 16 + d * 2); }                    // DS:33F0

    // seg11:245b: liegt die Zelle (x, y) im sichtbaren Ausschnitt? (Ursprung DS:5530/5532, Groesse DS:5534)
    bool Visible(int x, int y) const {
        const save::Bytes& vo = map.game.Ds(0x5530); const int ox = (int16_t)(vo[0] | vo[1] << 8), oy = (int16_t)(vo[2] | vo[3] << 8), s = (int16_t)map.game.U16(0x5534);
        const int dx = x - ox, dy = y - oy;
        int a, b, c, d;                               // Reihenfolge wie die Argumente an seg11:21b7: a..d, dann zweimal h
        switch (view) {
        case 0: a = dx - dy + s - 1; b = a + 1; c = dx + dy + 1; d = c; break;
        case 2: { const int t = dx - dy + s - 1, u = dx + dy + 1; a = 0x13 - (t + 1); b = 0x13 - t; c = 0x1a - u; d = 0x1a - u; break; }
        case 1: { a = dy + dx - 1; b = a + 1; const int t = dx - dy + s - 1; d = 0x13 - t; c = d - 1; break; }
        default: { const int t = dx + dy - 1; a = 0x19 - (t + 1); b = 0x19 - t; c = dx - dy + s - 1; d = c + 1; break; }
        }
        const int h = MaxHeight(x, y);
        // seg11:21b7(a, b, c, d, h, h): a <= 0x13, b >= 0, h*9/32 + 1 <= d, h*9/32 + 0x2a >= c
        return a <= 0x13 && b >= 0 && h * 9 / 32 + 1 <= d && h * 9 / 32 + 0x2a >= c;
    }

    // ------------------------------------------------------------------ Freigeben (seg18:2df2)
    void Free(int i) {
        const int k = Kind(i);
        if (k == 7 || k == 8 || k == 9 || k == 0x2e) {
            B(i, SPR_KIND) = 0;
            if (i + PARTNER < 1601) B(i + PARTNER, SPR_KIND) = 0;
        } else if (k >= 0x11 && k <= 0x16) {
            const int hx = W(i, SPR_HOME_X), hy = W(i, SPR_HOME_Y);
            int m = Get(cellMap, hx, hy);
            if (m != 0) Put(cellMap, hx, hy, --m);
            if (Get(cellMap, hx, hy) == 0) Put(cellMap, hx, hy, 0xff);
            ClearWayCell(i);
        } else if (k == 0x20 || k == 0x21) {
            const int hx = W(i, SPR_HOME_X), hy = W(i, SPR_HOME_Y);
            int m = Get(cellMap, hx, hy);
            if (m != 0) Put(cellMap, hx, hy, --m);
            if (Get(cellMap, hx, hy) == 0) Put(cellMap, hx, hy, 0xff);
        } else if (k != 0 && Inner(W(i, SPR_X), W(i, SPR_Y))) {
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
            Put(cellMap2, W(i, SPR_X), W(i, SPR_Y), 0xff);
        }
        B(i, SPR_KIND) = 0;
    }
    // seg18:5841: Belegung des Fahrzeugs in seiner Zelle bzw. der Nachbarzelle laut Fahrweg aufheben
    void ClearWayCell(int i) {
        int x = W(i, SPR_X), y = W(i, SPR_Y);
        switch (Way(W(i, SPR_STATE), (int)L(i, SPR_COUNT), 3)) {
        case 10: x++; break;
        case 11: x--; break;
        case 12: y--; break;
        case 13: y++; break;
        default: break;
        }
        const int st = W(i, SPR_STATE);
        if (Get(cellMap, x, y) == (st & 0xffff)) Put(cellMap, x, y, 0xff);
        if (Get(cellMap2, x, y) == (st & 0xffff)) Put(cellMap2, x, y, 0xff);
        Put(cellMap, x, y, 0xff); Put(cellMap2, x, y, 0xff);
    }

    // Zustand + 1; ist die Lebensdauer (Longint 0x1A) erreicht, wird der Datensatz frei. Liefert true, wenn er lebt.
    bool Age(int i) {
        SetW(i, SPR_STATE, W(i, SPR_STATE) + 1);
        if (L(i, SPR_COUNT) <= (int32_t)W(i, SPR_STATE)) { Free(i); return false; }
        return true;
    }
    static int PasMod(int a, int b) { return a % b; }        // Pascal mod: Vorzeichen des Dividenden wie in C++
    static int PasDiv(int a, int b) { return a / b; }

    // Richtung zum Ziel (0x1E/0x20): Index in DS:3792
    int GoalIndex(int i) const {
        const int x = W(i, SPR_X), y = W(i, SPR_Y), gx = W(i, SPR_GOAL_X), gy = W(i, SPR_GOAL_Y);
        return (gx < x) + 2 * (x < gx) + 4 * (gy < y) + 8 * (y < gy);
    }

    // ------------------------------------------------------------------ seg20:109f, eine Art je Takt
    void MoveOne(int i) {
        if (map.game.U8(DS_SPRITES_ON) != 0) {
            const int k = Kind(i);
            switch (k) {
            case 2: MoveWhale(i); break;
            case 3:
                SetW(i, SPR_STATE, W(i, SPR_STATE) + 1);
                if (L(i, SPR_COUNT) <= (int32_t)W(i, SPR_STATE)) {
                    Free(i); AddDs(0x6ff0, -1);
                    Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
                } else SetW(i, SPR_FRAME, DsW(0x3bb2 + (PasMod(W(i, SPR_STATE) + W(i, SPR_X) + W(i, SPR_Y), 12) + 10) * 2) + 0x18);
                break;
            case 4:
                if (Age(i)) SetW(i, SPR_FRAME, DsW(0x3bb2 + PasMod(W(i, SPR_STATE) + W(i, SPR_X) + W(i, SPR_Y), 10) * 2) + 0x18);
                break;
            case 0x1a:
                if (Age(i)) {
                    SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0xe3);
                    if (W(i, SPR_STATE) == 7) { SetW(i, SPR_OFF_X, -11); SetW(i, SPR_OFF_Y, -13); }
                }
                break;
            case 0x1b: if (Age(i)) SetW(i, SPR_FRAME, PasDiv(W(i, SPR_STATE), 2) + 0xef); break;
            case 0x1c: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x103); break;
            case 0x1d:
                if (W(i, SPR_STATE) == 0 && Visible(W(i, SPR_X), W(i, SPR_Y))) audio::Sound(audio::SND_LOEWE);   // seg20:1627
                if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x10b);
                break;
            case 0x1e: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x113); break;
            case 0x1f: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x11b); break;
            case 0x20: case 0x21: MoveBoat(i); break;
            case 0x22: case 0x23: case 0x24: MoveShip(i); break;
            case 0x26: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x153); break;
            case 0x27: if (Age(i)) SetW(i, SPR_FRAME, PasDiv(W(i, SPR_STATE), 2) + 0x167); break;
            case 0x28: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 8) + 0x16c); break;
            case 0x29: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x174); break;
            case 0x2e: Move2e(i); break;
            case 0x30: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x1b0); break;
            case 0x31: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x1b6); break;
            case 0x32: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x1bf); break;
            case 0x33: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x1c6); break;
            case 0x34:
                if (Age(i)) {
                    SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x1cd);
                    if (W(i, SPR_STATE) == 6) { SetW(i, SPR_OFF_X, 8); SetW(i, SPR_OFF_Y, 3); }
                }
                break;
            case 0x35: case 0x36: case 0x37: case 0x38: case 0x39: case 0x3a: MoveRunway(i, k); break;
            case 0x3b: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 2) + 0x1f6); break;
            case 0x3c: if (Age(i)) SetW(i, SPR_FRAME, PasDiv(W(i, SPR_STATE), 2) + 0x1f8); break;
            case 0x3d: if (Age(i)) SetW(i, SPR_FRAME, PasDiv(W(i, SPR_STATE), 2) + 0x202); break;
            case 0x3e: if (Age(i)) SetW(i, SPR_FRAME, PasDiv(W(i, SPR_STATE), 2) + 0x20c); break;
            case 0x3f: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x215); break;
            case 0x40: if (Age(i)) SetW(i, SPR_FRAME, PasDiv(W(i, SPR_STATE), 2) + 0x21f); break;
            case 0x41: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x229); break;
            case 0x42: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x233); break;
            case 0x43: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x23d); break;
            case 0x44: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x247); break;
            case 0x45: if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x251); break;
            case 0x47: if (Age(i)) { SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x25b); MinigolfHole(i); } break;
            case 0x48: if (Age(i)) { SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x265); MinigolfHole(i); } break;
            case 0x49: if (Age(i)) { SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x26f); MinigolfHole(i); } break;
            case 0x4a: if (Age(i)) { SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x279); MinigolfHole(i); } break;
            case 0x4b: if (Age(i)) { SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x283); MinigolfHole(i); } break;
            case 0x4c: if (Age(i)) { SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x28d); MinigolfHole(i); } break;
            case 0x4d: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x297); break;
            case 0x4e: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x2a1); break;
            case 0x4f: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x297); break;
            case 0x50: if (Age(i)) SetW(i, SPR_FRAME, PasMod(W(i, SPR_STATE), 10) + 0x297); break;
            default: break;
            }
        }
        // Nachlauf ohne Pruefung von DS:0055
        const int k = Kind(i);
        if (k == 0x2a || k == 0x46) Age(i);
        else if (k == 0x19) { if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0xdb); }
        else if (k == 0x25) { if (Age(i)) SetW(i, SPR_FRAME, W(i, SPR_STATE) + 0x14b); }
        else if (k == 1) {
            SetW(i, SPR_OFF_Y, W(i, SPR_OFF_Y) - 1);
            if (W(i, SPR_OFF_Y) == 0) Free(i);
        } else if (k >= 0x2b && k <= 0x2d) {
            SetW(i, SPR_STATE, W(i, SPR_STATE) + 1);
            if (L(i, SPR_COUNT) <= (int32_t)W(i, SPR_STATE)) SetW(i, SPR_STATE, 0);
            SetW(i, SPR_FRAME, (k - 0x2b) * 3 + 399 + PasDiv(W(i, SPR_STATE), 10));
        }
    }
    void AddDs(uint16_t a, int d) {
        save::Bytes& b = map.game.Ds(a);
        const int v = (int16_t)(b[0] | b[1] << 8) + d;
        b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8);
    }

    // Art 2: Wal, wandert alle 28 Takte eine Zelle
    void MinigolfHole(int i) {                         // seg20:328b ff.: Ball im Loch (Zustand 9), sichtbar
        if (W(i, SPR_STATE) == 9 && Visible(W(i, SPR_X), W(i, SPR_Y))) audio::Sound(audio::SND_HOLE_IN);
    }
    void MoveWhale(int i) {
        SetW(i, SPR_STATE, W(i, SPR_STATE) + 1);
        if (L(i, SPR_COUNT) <= (int32_t)W(i, SPR_STATE)) {
            Free(i); AddDs(0x6fee, -1);
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
            return;
        }
        const int s = W(i, SPR_STATE);
        SetW(i, SPR_FRAME, DsW(0x3bb2 + (PasMod(s, 0x1c) + 0x16) * 2) + 0x18);
        if (PasMod(s, 0x1c) != 0) return;
        const int nx = W(i, SPR_X) + DsW(0x3cd4 + view * 4), ny = W(i, SPR_Y) + DsW(0x3cd6 + view * 4);
        if (nx < 1 || nx > 0xf9 || ny < 1 || ny > 0xf9) {
            AddDs(0x6fee, -1); Free(i);
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
        } else if (Ground(nx, ny) == 2 && Shape(nx, ny) == 0x10 && SprAt(nx, ny) == 0xff) {
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
            SetW(i, SPR_Y, ny); SetW(i, SPR_X, nx);
            Put(cellMap, nx, ny, 2);
            if (Visible(nx, ny)) audio::Sound(audio::SND_WAAL);   // seg20:12e0
        } else {
            AddDs(0x6fee, -1); Free(i);
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
        }
    }

    // Arten 0x35..0x3A (Rollbahn-Sprites aus seg19:2373)
    void MoveRunway(int i, int k) {
        SetW(i, SPR_STATE, W(i, SPR_STATE) + 1);
        if (L(i, SPR_COUNT) <= (int32_t)W(i, SPR_STATE)) {
            if (k <= 0x38) {
                SetW(i, SPR_GOAL_Y, W(i, SPR_GOAL_Y) - 1);
                RunwayOffset(i, k);
                if (W(i, SPR_GOAL_Y) == 0) {
                    if (k == 0x35 || k == 0x37) SetW(i, SPR_Y, W(i, SPR_Y) - 1); else SetW(i, SPR_X, W(i, SPR_X) - 1);
                    SetW(i, SPR_GOAL_X, W(i, SPR_GOAL_X) - 1);
                    SetW(i, SPR_GOAL_Y, k <= 0x36 ? 4 : 2);
                }
            } else {
                if (k == 0x39) SetW(i, SPR_Y, W(i, SPR_Y) - 1); else SetW(i, SPR_X, W(i, SPR_X) - 1);
                SetW(i, SPR_GOAL_X, W(i, SPR_GOAL_X) - 1);
            }
            if (W(i, SPR_GOAL_X) == 0) Free(i);
            SetW(i, SPR_STATE, 1);
        }
        SetW(i, SPR_FRAME, DsW(0x33c0 + view * 12 + (k - 0x35) * 2) + W(i, SPR_STATE));
    }
    // seg20:0745 / 0a14 / 0ce3 / 0e6d: Versatz je Blickrichtung und Rest (Feld 0x20)
    void RunwayOffset(int i, int k) {
        const int r = W(i, SPR_GOAL_Y);
        static const int8_t a35[4][4][2] = {                                    // [view][r] = (x, y), r = 0..3
            { { 0, 14 }, { 24, 1 }, { 16, 5 }, { 8, 9 } },    { { 28, 14 }, { 4, 1 }, { 12, 4 }, { 20, 9 } },
            { { 24, 1 }, { 0, 14 }, { 8, 9 }, { 16, 5 } },    { { 4, 1 }, { 28, 14 }, { 20, 9 }, { 12, 4 } } };
        static const int8_t a36[4][4][2] = {
            { { 28, 14 }, { 4, 1 }, { 12, 4 }, { 20, 9 } },   { { 24, 1 }, { 0, 14 }, { 8, 9 }, { 16, 5 } },
            { { 4, 1 }, { 28, 14 }, { 20, 9 }, { 12, 4 } },   { { 0, 14 }, { 24, 1 }, { 16, 5 }, { 8, 9 } } };
        static const int8_t a37[4][2][2] = {                                    // r = 0..1
            { { 7, 11 }, { 22, 2 } }, { { 25, 11 }, { 10, 2 } }, { { 22, 2 }, { 7, 11 } }, { { 10, 2 }, { 25, 11 } } };
        static const int8_t a38[4][2][2] = {
            { { 26, 12 }, { 11, 3 } }, { { 23, 3 }, { 8, 12 } }, { { 11, 3 }, { 26, 12 } }, { { 8, 12 }, { 23, 3 } } };
        const int8_t* p = nullptr;
        if (k == 0x35 && r >= 0 && r < 4) p = a35[view][r];
        else if (k == 0x36 && r >= 0 && r < 4) p = a36[view][r];
        else if (k == 0x37 && r >= 0 && r < 2) p = a37[view][r];
        else if (k == 0x38 && r >= 0 && r < 2) p = a38[view][r];
        if (p) { SetW(i, SPR_OFF_X, p[0]); SetW(i, SPR_OFF_Y, p[1]); }
    }

    // Art 0x2E (Hubschrauber o. ae., Gebaeude 0x17): Phase in Feld 0x1E
    void Move2e(int i) {
        switch (W(i, SPR_GOAL_X)) {
        case 0:
            audio::Sound(audio::SND_HUBLOP);                   // seg20:2321: Steigen, jeden Takt (Sperre 50 Takte)
            if (W(i, SPR_EXTRA) < 0xdc) SetW(i, SPR_EXTRA, W(i, SPR_EXTRA) + 3);
            else {
                SetW(i, SPR_GOAL_X, 2); SetW(i, SPR_GOAL_Y, 8); SetW(i, SPR_HOME_Y, 0);
                SetW(i, SPR_STATE, rng.Int(5) + 3);
                SetW(i, SPR_HOME_X, W(i, SPR_STATE));
            }
            break;
        case 1:
            if (W(i, SPR_EXTRA) > 0) {
                SetW(i, SPR_EXTRA, W(i, SPR_EXTRA) - 3);
                if (W(i, SPR_EXTRA) < 1) { SetW(i, SPR_EXTRA, 0); SetW(i, SPR_GOAL_X, 4); SetW(i, SPR_STATE, 0x14); }
            }
            break;
        case 2: {
            SetL(i, SPR_COUNT, L(i, SPR_COUNT) + 1);
            const int d = W(i, SPR_DIR);
            if ((int32_t)DsW(0x3620 + d * 4) < L(i, SPR_COUNT)) {
                SetL(i, SPR_COUNT, 0);
                SetW(i, SPR_X, W(i, SPR_X) + StepX(d)); SetW(i, SPR_Y, W(i, SPR_Y) + StepY(d));
                SetW(i + PARTNER, SPR_X, W(i, SPR_X)); SetW(i + PARTNER, SPR_Y, W(i, SPR_Y));
            }
            const int c = (int)L(i, SPR_COUNT);
            if (Path(W(i, SPR_DIR), c, 0) == 0x1f && Path(W(i, SPR_DIR), c, 1) == 0xf) {
                SetW(i, SPR_HOME_Y, W(i, SPR_HOME_Y) + 1);
                if (W(i, SPR_HOME_Y) == W(i, SPR_HOME_X)) {
                    SetW(i, SPR_HOME_Y, 0);
                    SetW(i, SPR_DIR, Wrap8(W(i, SPR_DIR) + 1));
                    SetW(i, SPR_GOAL_Y, W(i, SPR_GOAL_Y) - 1);
                    if (W(i, SPR_GOAL_Y) == 0) SetW(i, SPR_GOAL_X, 1);
                }
                SetL(i, SPR_COUNT, DsW(0x3622 + W(i, SPR_DIR) * 4));
            }
            break;
        }
        case 3:
            SetW(i, SPR_STATE, W(i, SPR_STATE) - 1);
            if (W(i, SPR_STATE) == 0) SetW(i, SPR_GOAL_X, 0);
            break;
        case 4:
            SetW(i, SPR_STATE, W(i, SPR_STATE) - 1);
            if (W(i, SPR_STATE) == 0) { Free(i); Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff); }
            break;
        default: break;
        }
        Place2e(i);
    }

    // ------------------------------------------------------------------ Arten 0x20/0x21 (Boote, seg21)
    bool FreeWater(int x, int y) const {                                                       // seg20:01c0
        return Ground(x, y) == 2 && Shape(x, y) == 0x10 && SprAt(x, y) == 0xff && Obj(x, y) == 0xff;
    }
    void NewBoatGoal(int i, int n, int m) {                                                    // seg20:03b3
        if (n < 0) return;
        for (int k = 0;; k++) {
            const int half = (m - 1) / 2;
            const int gx = W(i, SPR_X) + rng.Int((uint16_t)m) - half;
            const int gy = W(i, SPR_Y) + rng.Int((uint16_t)m) - half;
            if (FreeWater(gx, gy)) { SetW(i, SPR_GOAL_X, gx); SetW(i, SPR_GOAL_Y, gy); break; }
            if (k == n) { Free(i); break; }
        }
    }
    void BoatDirection(int i) {
        const int d = DsB(0x3792 + GoalIndex(i));
        if (d == 0xff) NewBoatGoal(i, 0x14, 5);
        else { SetW(i, SPR_DIR, d); SetL(i, SPR_COUNT, DsW(0x3c64 + d * 2)); }
    }
    void MoveBoat(int i) {
        SetL(i, SPR_COUNT, L(i, SPR_COUNT) + 1);
        if (L(i, SPR_COUNT) > 15) {
            SetL(i, SPR_COUNT, 0);
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
            const int d = W(i, SPR_DIR);
            SetW(i, SPR_X, W(i, SPR_X) + StepX(d)); SetW(i, SPR_Y, W(i, SPR_Y) + StepY(d));
            Put(cellMap, W(i, SPR_X), W(i, SPR_Y), Kind(i));
        }
        const int c = (int)L(i, SPR_COUNT);
        if (Rail(W(i, SPR_DIR), c, 0) == 0x1f && Rail(W(i, SPR_DIR), c, 1) == 0xf) {
            BoatDirection(i);
            const int d = W(i, SPR_DIR);
            if (!FreeWater(W(i, SPR_X) + StepX(d), W(i, SPR_Y) + StepY(d))) {
                NewBoatGoal(i, 0x14, 5);
                BoatDirection(i);
                const int d2 = W(i, SPR_DIR);
                if (!FreeWater(W(i, SPR_X) + StepX(d2), W(i, SPR_Y) + StepY(d2))) Free(i);
            }
        }
        BoatFrame(i);
    }
    void BoatFrame(int i) {                                                                    // seg18:6ee7: Bild und Versatz
        const int k = Kind(i), d = W(i, SPR_DIR), cnt = (int)L(i, SPR_COUNT);
        const int f = Look(view, Rail(d, cnt, 2)) + (k == 0x20 ? 0x123 : k == 0x21 ? 0x12b : 0);
        if (k == 0x20 || k == 0x21) SetW(i, SPR_FRAME, f);
        const int r = Look(view, d), fr = W(i, SPR_FRAME);
        SetW(i, SPR_OFF_X, Rail(r, cnt, 0) - FrameW(fr) / 2);
        SetW(i, SPR_OFF_Y, Rail(r, cnt, 1) - FrameH(fr) / 2);
    }

    // ------------------------------------------------------------------ Arten 0x22..0x24 (Schiffe)
    bool ShipBlocked(int i, int d, bool checkSprites) {                                       // seg20:0217 / 02c3
        if (d < 0 || d > 7) { Free(i); return false; }
        const int x = W(i, SPR_X) + StepX(d), y = W(i, SPR_Y) + StepY(d);
        const bool free = Ground(x, y) == 2 && Shape(x, y) == 0x10 && Obj(x, y) == 0xff && (!checkSprites || SprAt(x, y) == 0xff);
        return !free;
    }
    int HarbourDirection(int i) {                                                               // seg20:0002
        const int x = W(i, SPR_X), y = W(i, SPR_Y);
        auto harbour = [&](int a, int b) { const int o = Obj(a, b); return o > 0x57 && o < 0x6c; };
        if (harbour(x + 1, y) || harbour(x - 1, y)) return 2;
        if (harbour(x, y - 1) || harbour(x, y + 1)) return 0;
        Free(i);
        return W(i, SPR_DIR);       // im Original eine nicht gesetzte lokale Variable (seg20:0002, offen)
    }
    void ShipEvade(int i) {                                                                     // seg20:04f9
        bool found = false;
        const int r = rng.Int(8);
        for (int k = 0; k <= 5 && !found; k++) {
            const int nd = Wrap8(W(i, SPR_DIR) + DsW(0x3c74 + r * 12 + k * 2));
            bool ok = true;
            for (int s = 0; s <= 9; s++) {
                const int x = W(i, SPR_X) + StepX(nd) * s, y = W(i, SPR_Y) + StepY(nd) * s;
                if (Ground(x, y) != 2 || Shape(x, y) != 0x10 || !Inner(x, y)) { ok = false; break; }   // seg20:04ca = ausserhalb 1..249
            }
            if (ok) { SetW(i, SPR_EXTRA, 9); SetW(i, SPR_DIR, nd); found = true; }
        }
        const int r2 = rng.Int(8);
        if (!found) {
            const int x = W(i, SPR_X), y = W(i, SPR_Y);
            if (Ground(x, y) == 2 && Shape(x, y) == 0x10 && Inner(x, y)) {           // prueft fuenfmal dieselbe Zelle
                SetW(i, SPR_EXTRA, 4);
                SetW(i, SPR_DIR, Wrap8(W(i, SPR_DIR) + DsW(0x3c74 + r2 * 12)));
            } else Free(i);
        }
        if (rng.Int(50) == 1) Free(i);
    }
    void ShipFrame(int i) {                                                                     // seg18:6cba
        const int k = Kind(i);
        if (k < 0x22 || k > 0x24) return;
        const int d = W(i, SPR_DIR), cnt = (int)L(i, SPR_COUNT);
        const int f = Look(view, Rail(d, cnt, 2)) + (k == 0x22 ? 0x133 : k == 0x23 ? 0x13b : 0x143);
        SetW(i, SPR_FRAME, f);
        const int r = Look(view, d);
        SetW(i, SPR_OFF_X, Rail(r, cnt, 0) - FrameW(f) / 2);
        SetW(i, SPR_OFF_Y, Rail(r, cnt, 1) - FrameH(f) / 2);
    }
    void MoveShip(int i) {
        if (W(i, SPR_STATE) == 0) {
            SetL(i, SPR_COUNT, L(i, SPR_COUNT) + 1);
            if (L(i, SPR_COUNT) > 15) {
                SetL(i, SPR_COUNT, 0);
                Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
                const int d = W(i, SPR_DIR);
                SetW(i, SPR_X, W(i, SPR_X) + StepX(d)); SetW(i, SPR_Y, W(i, SPR_Y) + StepY(d));
                Put(cellMap, W(i, SPR_X), W(i, SPR_Y), Kind(i));
            }
            const int c = (int)L(i, SPR_COUNT);
            if (Rail(W(i, SPR_DIR), c, 0) == 0x1f && Rail(W(i, SPR_DIR), c, 1) == 0xf) {
                if (W(i, SPR_EXTRA) == 0) {
                    const int d = DsB(0x3792 + GoalIndex(i));
                    if (d == 0xff) {
                        if (W(i, SPR_X) == W(i, SPR_GOAL_X) && W(i, SPR_Y) == W(i, SPR_GOAL_Y)) {
                            SetW(i, SPR_GOAL_X, W(i, SPR_HOME_X)); SetW(i, SPR_GOAL_Y, W(i, SPR_HOME_Y));
                            SetW(i, SPR_STATE, 100);
                            SetW(i, SPR_DIR, HarbourDirection(i));
                            if (Visible(W(i, SPR_X), W(i, SPR_Y))) audio::Sound(audio::SND_NEBEL);   // seg20:1fe2
                        }
                        if (W(i, SPR_X) == W(i, SPR_HOME_X) && W(i, SPR_Y) == W(i, SPR_HOME_Y)) Free(i);
                    } else { SetW(i, SPR_DIR, d); SetL(i, SPR_COUNT, DsW(0x3c64 + d * 2)); }
                    if (ShipBlocked(i, W(i, SPR_DIR), true)) ShipEvade(i);
                } else if (ShipBlocked(i, W(i, SPR_DIR), false)) Free(i);
                else {
                    const int d = W(i, SPR_DIR), nx = W(i, SPR_X) + StepX(d), ny = W(i, SPR_Y) + StepY(d);
                    if (nx < 1 || nx > 0xf9 || ny < 1 || ny > 0xf9) Free(i);
                    else {
                        Put(cellMap, W(i, SPR_X), W(i, SPR_Y), 0xff);
                        Put(cellMap, nx, ny, Kind(i));
                        SetW(i, SPR_EXTRA, W(i, SPR_EXTRA) - 1);
                    }
                }
            }
        } else {
            SetW(i, SPR_STATE, W(i, SPR_STATE) - 1);
            ShipFrame(i);
        }
        ShipFrame(i);
    }

    // ------------------------------------------------------------------ seg19:2ce5, Flugzeuge (Arten 7..9)
    int PlaneFrame(int i) const {                       // Bild aus Bahnpunkt (Richtung in Ptr(0x6FE2))
        return (Kind(i) - 7) * 8 + 0x6b + Look(view, Path(W(i, SPR_STATE), (int)L(i, SPR_COUNT), 2));
    }
    int PlaneFrameDirect(int i) const { return (Kind(i) - 7) * 8 + 0x6b + Look(view, W(i, SPR_STATE)); }
    void PlaneSetPath(int i, int ph, int path, bool fromPath, bool resetCount) {
        SetW(i, SPR_DIR, ph);
        if (resetCount) SetL(i, SPR_COUNT, 0);
        SetW(i, SPR_STATE, path);
        if (!resetCount) SetL(i, SPR_COUNT, DsW(0x3622 + path * 4));
        SetW(i, SPR_FRAME, fromPath ? PlaneFrame(i) : PlaneFrameDirect(i));
    }
    void PlaneToCorner(int i) {                         // Abflug: Ziel naechste Kartenecke, Phase 0x1E
        int cx, cy;
        Corner(W(i, SPR_X), W(i, SPR_Y), cx, cy);
        SetW(i, SPR_GOAL_X, cx); SetW(i, SPR_GOAL_Y, cy);
        PlaneSetPath(i, 0x1e, 3, true, true);
    }
    // seg19:2c1f: ist die Heimatzelle ein Ende einer Landebahn?
    bool AtRunwayEnd(int i) const {
        const int hx = W(i, SPR_HOME_X), hy = W(i, SPR_HOME_Y);
        const int o = Obj(hx, hy);
        if (o < 0x28 || o > 0x33) return false;
        int ax, ay;
        Anchor(hx, hy, ax, ay);
        const int b = 0x36a0 + (o - 0x28) * 0x12;
        return (DsW(b) + ax == hx && DsW(b + 2) + ay == hy) || DsW(b + 10) + ax == hx || DsW(b + 12) + ay == hy;
    }
    // Landung bzw. Weiterflug am Ende des Anflugs (Phasen 0x19/0x1F/0x18/0x3C)
    void PlaneArrive(int i, int landPhase, int landPath, int busyPhase, int busyPath) {
        if (!AtRunwayEnd(i)) { PlaneToCorner(i); return; }
        const int hx = W(i, SPR_HOME_X), hy = W(i, SPR_HOME_Y);
        if (Get(cellMap, hx, hy) == 0xff) {
            Put(cellMap, hx, hy, 0);
            PlaneSetPath(i, landPhase, landPath, true, false);
        } else PlaneSetPath(i, busyPhase, busyPath, false, false);
    }
    int GroundLevel(int x, int y) const { return (MaxHeight(x, y) - 1) * 9 + DsW(0xac + Shape(x, y) * 2); }
    bool PlaneSabotage(int x, int y) const {            // seg21:0ec8(5, x, y): Aktion der Art 5 an diesem Gebaeude?
                                                         // (Ortsvergleich ueber seg21:0002, ebenso in seg21:0e17)
        int ax = x, ay = y;
        if (!(DsB(0x1358 + (Obj(x, y) >> 3)) & (1 << (Obj(x, y) & 7)))) Anchor(x, y, ax, ay);
        const save::Bytes& t = map.game.Ptr(0x705a);
        for (int k = 0; k < 5; k++) {
            const size_t o = (size_t)k * 10;
            if (o + 10 > t.size()) break;
            const int px = (int16_t)(t[o + 3] | t[o + 4] << 8), py = (int16_t)(t[o + 5] | t[o + 6] << 8);
            if (px == ax && py == ay && t[o + 2] == 5) return true;
        }
        return false;
    }
    bool OnRunway(int i, int lo, int hi) const {
        const int x = W(i, SPR_X), y = W(i, SPR_Y), o = Obj(x, y);
        const int b = 0x36a0 + (o - 0x28) * 0x12;
        return Var(x, y) == DsW(b + lo) || Var(x, y) == DsW(b + hi);
    }
    // Landeanflug am Boden (Phasen 0x1A/0x20). endOfSeg: Ende eines Bahnstuecks erreicht. Liefert true fuer goto 4dfa.
    void PlaneDescend(int i, bool endOfSeg, bool& crash) {
        const int x = W(i, SPR_X), y = W(i, SPR_Y), lvl = GroundLevel(x, y);
        if (lvl < W(i, SPR_EXTRA) - 3) { SetW(i, SPR_EXTRA, W(i, SPR_EXTRA) - 3); return; }
        if (endOfSeg) {
            B(i, SPR_FLAG_B) = 0; B(i + PARTNER, SPR_FLAG_B) = 0;
            SetW(i, SPR_EXTRA, lvl);
            if (Visible(x, y)) audio::Sound(audio::SND_BREMS);   // seg19:3e76 (Zuordnung vermutet)
            return;
        }
        const int o = Obj(x, y);
        if (o < 0x28 || o > 0x33) {
            Create(0x19, x, y);
            crash = true;
            Free(i);
            return;
        }
        B(i, SPR_FLAG_B) = 0; B(i + PARTNER, SPR_FLAG_B) = 0;
        SetW(i, SPR_EXTRA, lvl);
        if (Visible(x, y)) audio::Sound(audio::SND_BREMS);       // seg19:43ac: Aufsetzen (Zuordnung vermutet)
        if (!OnRunway(i, 4, 14)) return;
        const int ph = W(i, SPR_DIR);
        const bool sab = PlaneSabotage(x, y);
        if (ph == 0x1a) PlaneSetPath(i, sab ? 0x3d : 0x1c, sab ? 0 : 9, true, true);
        else if (ph == 0x20) PlaneSetPath(i, sab ? 0x3e : 0x21, sab ? 2 : 0xc, true, true);
    }
    // Start (Phasen 0x1D/0x22)
    void PlaneClimb(int i, bool canCrash, bool& crash) {
        const int x = W(i, SPR_X), y = W(i, SPR_Y), lvl = GroundLevel(x, y);
        if (lvl < W(i, SPR_EXTRA) - 3) {
            SetW(i, SPR_EXTRA, W(i, SPR_EXTRA) + 3);
            if (W(i, SPR_EXTRA) > 0xdb) { SetW(i, SPR_EXTRA, 0xdc); PlaneSetPath(i, 0x1e, 3, true, true); }
            return;
        }
        if (canCrash) {
            const int o = Obj(x, y);
            if (o < 0x28 || o > 0x33) { Create(0x19, x, y); Free(i); crash = true; return; }
        }
        if (!OnRunway(i, 6, 16)) return;
        Put(cellMap, W(i, SPR_HOME_X), W(i, SPR_HOME_Y), 0xff);
        Put(cellMap, x, y, 0xff);
        B(i, SPR_FLAG_B) = 1; B(i + PARTNER, SPR_FLAG_B) = 1;
        SetW(i, SPR_EXTRA, W(i, SPR_EXTRA) + 3);
        if (Visible(x, y)) audio::Sound(audio::SND_FLIEGST);     // seg19:411a / 4aee: Abheben
    }
    void MovePlane(int i) {
        if (map.game.U8(DS_SPRITES_ON) == 0) return;
        const int k = Kind(i);
        if (k != 7 && k != 8 && k != 9) return;
        bool crash = false;
        SetL(i, SPR_COUNT, L(i, SPR_COUNT) + 1);
        int ph = W(i, SPR_DIR);
        if (ph == 0x1b || ph == 0x23) {
            if (L(i, SPR_COUNT) > 100) {
                SetW(i, SPR_DIR, ph == 0x1b ? 0x1d : 0x22);
                SetW(i, SPR_STATE, ph == 0x1b ? 10 : 0xd);
                SetL(i, SPR_COUNT, DsW(0x3622 + W(i, SPR_STATE) * 4));
                int cx, cy;
                Corner(W(i, SPR_X), W(i, SPR_Y), cx, cy);
                SetW(i, SPR_GOAL_X, cx); SetW(i, SPR_GOAL_Y, cy);
                SetW(i, SPR_FRAME, PlaneFrame(i));
            }
        } else {
            const int path = W(i, SPR_STATE);
            if (ph == 0x19 || ph == 0x1a || (ph >= 0 && ph < 0x19) || (ph >= 0x1d && ph <= 0x20) || (ph > 0x23 && ph < 0x3d) || ph == 0x22) {
                if ((int32_t)DsW(0x3620 + path * 4) < L(i, SPR_COUNT)) {
                    SetL(i, SPR_COUNT, 0);
                    SetW(i, SPR_X, W(i, SPR_X) + StepX(path)); SetW(i, SPR_Y, W(i, SPR_Y) + StepY(path));
                    SetW(i + PARTNER, SPR_X, W(i, SPR_X)); SetW(i + PARTNER, SPR_Y, W(i, SPR_Y));
                }
            } else if (ph == 0x3d) { if ((int32_t)DsW(0x3620) < L(i, SPR_COUNT)) crash = true; }
            else if (ph == 0x3e) { if ((int32_t)DsW(0x3630) < L(i, SPR_COUNT)) crash = true; }
            else if (ph == 0x1c) { if ((int32_t)DsW(0x3644) < L(i, SPR_COUNT)) { SetW(i, SPR_DIR, 0x1b); SetL(i, SPR_COUNT, 0); } }
            else if (ph == 0x21) { if ((int32_t)DsW(0x3650) < L(i, SPR_COUNT)) { SetW(i, SPR_DIR, 0x23); SetL(i, SPR_COUNT, 0); } }

            const int cnt = (int)L(i, SPR_COUNT);
            const bool endOfSeg = Path(W(i, SPR_STATE), cnt, 0) == 0x1f && Path(W(i, SPR_STATE), cnt, 1) == 0xf;
            ph = W(i, SPR_DIR);
            if (endOfSeg) {
                if (ph < 0 || ph > 0x18) {
                    if (ph < 0x24 || ph > 0x3c) {
                        if (ph == 0x19 || ph == 0x1e || ph == 0x1f) {
                            const int d = DsB(0x3792 + GoalIndex(i));
                            if (d == 0xff) {
                                if (ph == 0x19) PlaneArrive(i, 0x1a, 0, 0, 2);
                                else if (ph == 0x1e) Free(i);
                                else PlaneArrive(i, 0x20, 2, 0x24, 2);
                            } else {
                                SetW(i, SPR_STATE, d);
                                SetL(i, SPR_COUNT, DsW(0x3622 + d * 4));
                                SetW(i, SPR_FRAME, PlaneFrameDirect(i));
                            }
                        } else if (ph == 0x1a || ph == 0x20) PlaneDescend(i, true, crash);
                        else if (ph == 0x1d || ph == 0x22) PlaneClimb(i, true, crash);
                        else if (ph == 0x1c) { SetW(i, SPR_DIR, 0x1b); SetL(i, SPR_COUNT, 0); }
                        else if (ph == 0x21) { SetW(i, SPR_DIR, 0x23); SetL(i, SPR_COUNT, 0); }
                    } else {
                        SetW(i, SPR_DIR, ph + 1);
                        if (ph + 1 == 0x3c) {
                            if (!AtRunwayEnd(i)) PlaneToCorner(i);
                            else if (Get(cellMap, W(i, SPR_HOME_X), W(i, SPR_HOME_Y)) == 0xff) {
                                Put(cellMap, W(i, SPR_HOME_X), W(i, SPR_HOME_Y), 0);
                                PlaneSetPath(i, 0x20, 2, false, false);
                            } else {
                                SetW(i, SPR_DIR, 0x24);
                                SetW(i, SPR_STATE, DsB(0x3754 + 0x24));
                                SetL(i, SPR_COUNT, DsW(0x3622 + W(i, SPR_STATE) * 4));
                                SetW(i, SPR_FRAME, PlaneFrameDirect(i));
                            }
                        } else {
                            SetW(i, SPR_STATE, DsB(0x3754 + ph + 1));
                            SetL(i, SPR_COUNT, DsW(0x3622 + W(i, SPR_STATE) * 4));
                            SetW(i, SPR_FRAME, PlaneFrameDirect(i));
                        }
                    }
                } else {
                    SetW(i, SPR_DIR, ph + 1);
                    if (ph + 1 == 0x18) {
                        if (!AtRunwayEnd(i)) PlaneToCorner(i);
                        else if (Get(cellMap, W(i, SPR_HOME_X), W(i, SPR_HOME_Y)) == 0xff) {
                            Put(cellMap, W(i, SPR_HOME_X), W(i, SPR_HOME_Y), 0);
                            PlaneSetPath(i, 0x1a, 0, false, false);
                        } else {
                            SetW(i, SPR_DIR, 0);
                            SetW(i, SPR_STATE, DsB(0x3778));
                            SetL(i, SPR_COUNT, DsW(0x3622 + W(i, SPR_STATE) * 4));
                            SetW(i, SPR_FRAME, PlaneFrameDirect(i));
                        }
                    } else {
                        SetW(i, SPR_STATE, DsB(0x3778 + ph + 1));
                        SetL(i, SPR_COUNT, DsW(0x3622 + W(i, SPR_STATE) * 4));
                        SetW(i, SPR_FRAME, PlaneFrameDirect(i));
                    }
                }
            } else {
                if (ph == 0x1a || ph == 0x20) PlaneDescend(i, false, crash);
                else if (ph != 0x3d && ph != 0x3e) {
                    if (ph == 0x1c) { SetW(i, SPR_STATE, 9); SetW(i, SPR_FRAME, PlaneFrame(i)); }
                    else if (ph == 0x21) { SetW(i, SPR_STATE, 0xc); SetW(i, SPR_FRAME, PlaneFrame(i)); }
                    else if (ph == 0x1d || ph == 0x22) PlaneClimb(i, false, crash);
                }
            }
        }
        // LAB_1090_4dfa
        ph = W(i, SPR_DIR);
        if (ph == 0x1b || ph == 0x23 || crash) {
            if (crash && (ph == 0x3d || ph == 0x3e)) {
                // Absturz durch Sabotage (seg19:50cf): seg21:0e17, Heimatzelle frei, eine Zelle weiter Explosion
                // und Abriss (seg16:280b, Spieler 0) dort, Datensatz frei
                SabotagePlaneCrashed(map, gd, W(i, SPR_X), W(i, SPR_Y));
                Put(cellMap, W(i, SPR_HOME_X), W(i, SPR_HOME_Y), 0xff);
                if (ph == 0x3d) SetW(i, SPR_X, W(i, SPR_X) - 1); else SetW(i, SPR_Y, W(i, SPR_Y) - 1);
                Create(0x19, W(i, SPR_X), W(i, SPR_Y));
                if (houses) Demolish(map, gd, *houses, rng, 0, W(i, SPR_X), W(i, SPR_Y));
                else st.incomplete++;
                Free(i);
            }
            return;
        }
        const int fr = W(i, SPR_FRAME), hw = FrameW(fr) / 2, hh = FrameH(fr) / 2;
        const int b = DsW(0x3430 + view * 32 + W(i, SPR_STATE) * 2), cnt = (int)L(i, SPR_COUNT);   // DS:3430: Bahn je Blickrichtung
        const int px = Path(b, cnt, 0), py = Path(b, cnt, 1);
        const int x = W(i, SPR_X), y = W(i, SPR_Y);
        SetW(i, SPR_OFF_X, px - hw);
        SetW(i, SPR_OFF_Y, py - W(i, SPR_EXTRA) - 5 + (CornerHeight(x, y) - 1) * 9 + DsW(0xac + ViewShape(x, y) * 2) - hh);
        const int j = i + PARTNER;
        SetW(j, SPR_FRAME, (Kind(i) - 7) * 8 + 0x83 + Look(view, Path(W(i, SPR_STATE), cnt, 2)));
        SetW(j, SPR_OFF_X, px - hw);
        SetW(j, SPR_OFF_Y, py - hh);
    }

    // ------------------------------------------------------------------ Fahrzeuge 0x11..0x16 (seg19:5293, seg18)
    // seg18:4e18: ist die Nachbarzelle in Richtung d befahrbar (Strasse oder Bruecke 0x0B/0x34)?
    bool RoadAhead(int i, int d) const {
        const int x = W(i, SPR_X) + RoadDx(d), y = W(i, SPR_Y) + RoadDy(d);
        const int g = Ground(x, y);
        if (g < 10) return false;
        if (g > 0x3a && Obj(x, y) != 0xb && Obj(x, y) != 0x34) return false;
        return true;
    }
    void VehicleLeave(int i) {                                                             // seg18:571e
        const int x = W(i, SPR_X), y = W(i, SPR_Y), s = W(i, SPR_STATE) & 0xffff;
        if (Get(cellMap, x, y) == s) Put(cellMap, x, y, 0xff);
        if (Get(cellMap2, x, y) == s) Put(cellMap2, x, y, 0xff);
        Put(cellMap, x, y, 0xff); Put(cellMap2, x, y, 0xff);
    }
    void VehicleEnter(int i) {                                                             // seg18:5e73
        const int x = W(i, SPR_X), y = W(i, SPR_Y);
        if (Get(cellMap, x, y) == 0xff) Put(cellMap, x, y, W(i, SPR_STATE));
        else if (Get(cellMap2, x, y) == 0xff) Put(cellMap2, x, y, W(i, SPR_STATE));
    }
    // seg18:4f4f: passt der Verkehr in der Nachbarzelle zur eigenen Fahrspur?
    bool LaneFits(int i, int d, int p1, int p2, int p3, int p4, int p5, int p6) const {
        const int x = W(i, SPR_X) + RoadDx(d), y = W(i, SPR_Y) + RoadDy(d);
        const int m0 = Get(cellMap, x, y), m1 = Get(cellMap2, x, y);
        bool ok = false;
        if (m1 == 0xff) {
            ok = m0 == p5 || m0 == p6;
            if (m0 == p4 || m0 == p3 || m0 == p2 || m0 == p1) ok = true;
        }
        if (m0 == 0xff) {
            if (m1 == p6 || m1 == p5 || m1 == p4 || m1 == p3 || m1 == p2 || m1 == p1) ok = true;
        }
        return ok;
    }
    // seg18:5386: ist die Weiterfahrt in Richtung d versperrt?
    bool Blocked(int i, int d) const {
        const int x = W(i, SPR_X) + RoadDx(d), y = W(i, SPR_Y) + RoadDy(d);
        if (Get(cellMap, x, y) == 0xff && Get(cellMap2, x, y) == 0xff) return false;
        const int g = Ground(x, y);
        switch (W(i, SPR_STATE)) {
        case 0: case 9: case 10: case 0xc: case 0x10: case 0x16:
            return !LaneFits(i, d, 0x17, 0x11, (g == 0x12 || g == 0x21) ? 6 : 0xd, 0xb, 5, 1);
        case 1: case 5: case 6: case 0xd: case 0x11: case 0x17:
            return !LaneFits(i, d, 0x16, 0x10, (g == 0x14 || g == 0x23) ? 10 : 0xc, 9, 7, 0);
        case 2: case 4: case 0xb: case 0xe: case 0x13: case 0x15:
            return !LaneFits(i, d, 0x14, 0x12, (g == 0x13 || g == 0x22) ? 8 : 0xf, 7, 5, 3);
        case 3: case 7: case 8: case 0xf: case 0x12: case 0x14:
            return !LaneFits(i, d, 0x15, 0x13, (g == 0x11 || g == 0x20) ? 4 : 0xe, 0xb, 9, 2);
        default: return false;
        }
    }
    // seg18:5f3e: Nachbarzelle in Richtung d reservieren, eigene Zelle freigeben
    void Reserve(int d, int i) {
        const int x = W(i, SPR_X), y = W(i, SPR_Y), nx = x + RoadDx(d), ny = y + RoadDy(d);
        if (Get(cellMap, nx, ny) == 0xff) {
            const int g = Ground(nx, ny);
            if (g > 9) Put(cellMap, nx, ny, NextWay(g, d));
        } else if (Get(cellMap2, nx, ny) == 0xff) {
            const int g = Ground(nx, ny);
            if (g > 9) Put(cellMap2, nx, ny, NextWay(g, d));
        }
        Put(cellMap, x, y, 0xff); Put(cellMap2, x, y, 0xff);
        const int s = W(i, SPR_STATE) & 0xffff;
        if (Get(cellMap, x, y) == s) Put(cellMap, x, y, 0xff);
        else if (Get(cellMap2, x, y) == s) Put(cellMap2, x, y, 0xff);
    }
    void SwitchWay(int a, int b, int i) {                                                  // seg18:6769
        if (!RoadAhead(i, a)) {
            if (b == 5 || b == 7 || b == 9 || b == 0xb) {
                if (rng.Int(100) < 0x3c) { VehicleLeave(i); SetW(i, SPR_STATE, b); VehicleEnter(i); }
            } else { VehicleLeave(i); SetW(i, SPR_STATE, b); VehicleEnter(i); }
        } else {
            const int x = W(i, SPR_X), y = W(i, SPR_Y), s = W(i, SPR_STATE) & 0xffff;
            if (((Get(cellMap, x, y) == 0xff && Get(cellMap2, x, y) == s) || (Get(cellMap2, x, y) == 0xff && Get(cellMap, x, y) == s))
                && rng.Int(100) < 0x32) {
                VehicleLeave(i); SetW(i, SPR_STATE, b); VehicleEnter(i);
            }
        }
    }
    void Honk(int i) {                                                                     // seg18:68f1
        if (rng.Int(100) == 1) Free(i);
        const int k = Kind(i);
        // seg18:6935 ff.: 0x11 hupe3, 0x12 (0x2B) und 0x13/0x14 hupe, 0x15/0x16 Random(3): 0 und 2 (0x2C) chikli, 1 bike
        if (k == 0x11) audio::Sound(audio::SND_HUPE3);
        else if (k >= 0x12 && k <= 0x14) audio::Sound(audio::SND_HUPE);
        else if (k == 0x15 || k == 0x16) audio::Sound(rng.Int(3) == 1 ? audio::SND_BIKE : audio::SND_CHIKLI);
    }
    void VehicleFrame(int i) {                                                             // seg18:4c55
        const int s = W(i, SPR_STATE), c = (int)L(i, SPR_COUNT);
        const int f = Look(view, Way(s, c, 2)) + 0x9b + (Kind(i) - 0x11) * 8;
        SetW(i, SPR_FRAME, f);
        const int w = DsW(0x34e0 + view * 0x50 + s * 2);
        SetW(i, SPR_OFF_X, Way(w, c, 0) - FrameW(f) / 2);
        SetW(i, SPR_OFF_Y, Way(w, c, 1) - FrameH(f) / 2);
        const int g = Ground(W(i, SPR_X), W(i, SPR_Y));
        if (g == 0x60 || g == 0x61 || g == 99 || g == 100) SetW(i, SPR_OFF_Y, W(i, SPR_OFF_Y) - 9);
    }
    void MoveVehicle(int i) {
        SetL(i, SPR_COUNT, L(i, SPR_COUNT) + 1);
        const int g = Ground(W(i, SPR_X), W(i, SPR_Y));
        const int flag = Way(W(i, SPR_STATE), (int)L(i, SPR_COUNT), 3);
        auto in = [&](std::initializer_list<int> l) { for (int v : l) if (v == g) return true; return false; };
        switch (flag) {
        case 0: VehicleFrame(i); break;
        case 1: {
            static const int8_t turn[0x18][2] = {        // Zustand -> (Richtung fuer 4e18, neuer Zustand), -1 = keiner
                { 0, 0x18 }, { 1, 0x19 }, { 2, 0x1a }, { 3, 0x1b }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 },
                { -1, 0 }, { -1, 0 }, { -1, 0 }, { -1, 0 }, { 0, 0x1c }, { 1, 0x1d }, { 2, 0x1e }, { 3, 0x1f },
                { 0, 0x20 }, { 1, 0x21 }, { 3, 0x22 }, { 2, 0x23 }, { 3, 0x24 }, { 2, 0x25 }, { 0, 0x26 }, { 1, 0x27 } };
            const int s = W(i, SPR_STATE);
            if (s >= 0 && s < 0x18 && turn[s][0] >= 0 && !RoadAhead(i, turn[s][0])) {
                VehicleLeave(i);
                SetW(i, SPR_STATE, turn[s][1]);
                SetL(i, SPR_COUNT, 0);
            }
            int d = -1;
            switch (W(i, SPR_STATE)) {
            case 0: case 9: case 10: case 0xc: case 0x10: case 0x16: d = 0; break;
            case 1: case 5: case 6: case 0xd: case 0x11: case 0x17: d = 1; break;
            case 2: case 4: case 0xb: case 0xe: case 0x13: case 0x15: d = 2; break;
            case 3: case 7: case 8: case 0xf: case 0x12: case 0x14: d = 3; break;
            default: break;
            }
            if (d >= 0) {
                if (!Blocked(i, d)) Reserve(d, i);
                else if (L(i, SPR_COUNT) != 0) {
                    SetL(i, SPR_COUNT, L(i, SPR_COUNT) - 1);
                    if (Visible(W(i, SPR_X), W(i, SPR_Y))) Honk(i);
                }
            }
            break;
        }
        case 2: if (in({ 0xc, 0xd, 0x10, 0x1b, 0x1c, 0x1f }) && !Blocked(i, 3)) SwitchWay(0, 7, i); VehicleFrame(i); break;
        case 3: if (in({ 0xc, 0xf, 0x10, 0x1b, 0x1e, 0x1f }) && (!RoadAhead(i, 0) || !Blocked(i, 2))) SwitchWay(0, 4, i); VehicleFrame(i); break;
        case 4: if (in({ 0xe, 0xf, 0x10, 0x1d, 0x1e, 0x1f }) && !Blocked(i, 2)) SwitchWay(1, 0xb, i); VehicleFrame(i); break;
        case 5: if (in({ 0xd, 0xe, 0x10, 0x1c, 0x1d, 0x1f }) && (!RoadAhead(i, 1) || !Blocked(i, 3))) SwitchWay(1, 8, i); VehicleFrame(i); break;
        case 6: if (in({ 0xe, 0xd, 0x10, 0x1d, 0x1c, 0x1f }) && !Blocked(i, 0)) SwitchWay(2, 9, i); VehicleFrame(i); break;
        case 7: if (in({ 0xd, 0xc, 0x10, 0x1c, 0x1b, 0x1f }) && (!RoadAhead(i, 2) || !Blocked(i, 1))) SwitchWay(2, 6, i); VehicleFrame(i); break;
        case 8: if (in({ 0xc, 0xf, 0x10, 0x1b, 0x1e, 0x1f }) && !Blocked(i, 1)) SwitchWay(3, 5, i); VehicleFrame(i); break;
        case 9: if (in({ 0xe, 0xf, 0x10, 0x1d, 0x1e, 0x1f }) && (!RoadAhead(i, 3) || !Blocked(i, 0))) SwitchWay(3, 10, i); VehicleFrame(i); break;
        case 10: case 11: case 12: case 13: VehicleFrame(i); break;
        case 0xff: {
            const int c = (int)L(i, SPR_COUNT), dir = Way(W(i, SPR_STATE), c, 2);
            if (dir <= 3) {
                if (RoadAhead(i, dir)) {
                    const int nx = W(i, SPR_X) + RoadDx(dir), ny = W(i, SPR_Y) + RoadDy(dir);
                    SetW(i, SPR_STATE, NextWay(Ground(nx, ny), dir));
                    SetW(i, SPR_X, nx); SetW(i, SPR_Y, ny);
                } else { Create(0x19, W(i, SPR_X), W(i, SPR_Y)); Free(i); }
                SetL(i, SPR_COUNT, 0);
            } else if (dir <= 0x13) {
                static const uint8_t way[0x10][2] = {
                    { 1, 0xf }, { 0, 0xf }, { 3, 0xf }, { 2, 0xe }, { 0xd, 0xf }, { 0xc, 0xf }, { 0xf, 0xf }, { 0xe, 0xf },
                    { 0x11, 0xe }, { 0x10, 0xe }, { 0x13, 0xe }, { 0x12, 0xf }, { 0x15, 0xf }, { 0x14, 0xf }, { 0x17, 0xf }, { 0x16, 0xf } };
                SetW(i, SPR_STATE, way[dir - 4][0]);
                SetL(i, SPR_COUNT, way[dir - 4][1]);
            }
            VehicleFrame(i);
            break;
        }
        default: break;
        }
    }

    // ------------------------------------------------------------------ seg18:7a14, Blickrichtung gewechselt
    // seg18:70ab(i): Bild eines Flugzeugs (Arten 7..9) und seines Schattens (Datensatz + 100). Richtung aus dem
    // Bahnpunkt; in den Phasen 0x1B und 0x23 aus dem ersten Punkt der Bahnen 10 bzw. 13.
    void PlaneReframe(int i) {
        const int k = Kind(i);
        if (k < 7 || k > 9) return;
        const int ph = W(i, SPR_DIR);
        const int d = ph == 0x1b ? Path(10, 0, 2) : ph == 0x23 ? Path(13, 0, 2)
                                 : Path(W(i, SPR_STATE), (uint16_t)L(i, SPR_COUNT), 2);
        SetW(i, SPR_FRAME, Look(view, d) + 0x6b + (k - 7) * 8);
        if (i + PARTNER <= 0x640) SetW(i + PARTNER, SPR_FRAME, Look(view, d) + 0x83 + (k - 7) * 8);
    }
    // seg18:7a14: alle Datensaetze 0..1600 auf die Blickrichtung DS:007C umstellen (Sprungtabelle cs:7980 ueber die
    // Art 7..0x50). Stehende Sprites an Gebaeuden: Zelle = Anker (seg7:154c der bisherigen Zelle) + Versatz der
    // Blickrichtung (DS:34B0, drei Paare je Richtung); bewegte Sprites ueber ihre Bildroutine.
    void Reorient() {
        for (int i = 0; i <= 0x640; i++) {
            const int k = Kind(i);
            int pair = -1;
            switch (k) {
            case 0x1a: case 0x1b: case 0x28: case 0x31: case 0x3b: case 0x3f: case 0x44: case 0x45:
            case 0x47: case 0x48: case 0x49: case 0x4a: case 0x4b: case 0x4c: pair = 0; break;
            case 0x1c: case 0x1d: case 0x1e: case 0x1f: case 0x32: case 0x34: case 0x3c: case 0x3d: case 0x40:
            case 0x4d: case 0x4e: case 0x4f: case 0x50: pair = 1; break;
            case 0x3e: pair = 2; break;
            case 0x2a: case 0x46: SetW(i, SPR_FRAME, ViewShape(W(i, SPR_X), W(i, SPR_Y)) + 0x17c); break;   // seg18:4bfa
            case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: VehicleFrame(i); break;        // seg18:4c55
            case 0x20: case 0x21: BoatFrame(i); break;                                                        // seg18:6ee7
            case 0x22: case 0x23: case 0x24: ShipFrame(i); break;                                             // seg18:6cba
            case 7: case 8: case 9: PlaneReframe(i); break;                                                   // seg18:70ab
            case 0x2e: Place2e(i); break;                                                                     // seg18:75de
            case 0x35: case 0x36: case 0x37: case 0x38:                    // seg20:0745 / 0a14 / 0ce3 / 0e6d, dann das Bild
                RunwayOffset(i, k);
                SetW(i, SPR_FRAME, DsW(0x3356 + view * 12 + k * 2) + W(i, SPR_STATE));
                break;
            case 0x39: case 0x3a: SetW(i, SPR_FRAME, DsW(0x3356 + view * 12 + k * 2) + W(i, SPR_STATE)); break;
            case 0x33: case 0x41: {                                        // Versatz je Gebaeude der bisherigen Zelle
                const int x = W(i, SPR_X), y = W(i, SPR_Y);
                if (x < 0 || x > 250 || y < 0 || y > 250) break;           // das Original prueft hier nicht
                int ax, ay;
                Anchor(x, y, ax, ay);
                const int o = Obj(x, y);
                const int base = k == 0x33 ? 0x31e0 + view * 16 : 0x3a58 + view * 8;
                SetW(i, SPR_X, DsW(base + o * 4) + ax); SetW(i, SPR_Y, DsW(base + 2 + o * 4) + ay);
                break; }
            default: break;
            }
            if (pair >= 0) {
                const int x = W(i, SPR_X), y = W(i, SPR_Y);
                if (x < 0 || x > 250 || y < 0 || y > 250) continue;       // das Original prueft hier nicht
                int ax, ay;
                Anchor(x, y, ax, ay);
                SetW(i, SPR_X, DsW(0x34b0 + view * 12 + pair * 4) + ax);
                SetW(i, SPR_Y, DsW(0x34b2 + view * 12 + pair * 4) + ay);
            }
        }
    }

    // ------------------------------------------------------------------ seg19:5293
    void MoveAll() {
        audio::TickCooldowns();                          // DS:723E ff.: Sperrzaehler der 42 Geraeusche (seg19:52a6)
        for (int i = 0x24; i <= 0x640; i++) {
            MoveOne(i);                                  // seg20:109f
            MovePlane(i);                                // seg19:2ce5
            if (map.game.U8(DS_SPRITES_ON) != 0) {
                const int k = Kind(i);
                if (k >= 0x11 && k <= 0x16) MoveVehicle(i);
            }
        }
    }
