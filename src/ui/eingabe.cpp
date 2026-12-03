#include "eingabe.h"
#include <algorithm>

namespace ui {

namespace {

// seg25:1cc1: Zeichen an der Schreibmarke einfuegen, solange die Hoechstlaenge nicht erreicht ist
void Insert(TextInput& t, char c) {
    if ((int)t.text.size() >= t.maxLen) return;
    // Pascal Insert: hinter dem Textende wird angehaengt (die Marke kann nach der Uebernahme aus der Liste dort stehen)
    t.text.insert(t.text.begin() + std::min(t.cursor, (int)t.text.size()), c);
    t.cursor++;
}

}

InputKey TextInputKey(TextInput& t, int vk, bool shift) {
    if (!t.active || vk == 0) return InputKey::None;
    if (vk >= 'A' && vk <= 'Z') { Insert(t, (char)(shift ? vk : vk + 0x20)); return InputKey::Changed; }
    switch (vk) {                                           // deutsche Tastatur: ae, oe, ue, ss (mit Umschalt ?)
    case 0xde: Insert(t, (char)(shift ? 0xc4 : 0xe4)); return InputKey::Changed;
    case 0xc0: Insert(t, (char)(shift ? 0xd6 : 0xf6)); return InputKey::Changed;
    case 0xba: Insert(t, (char)(shift ? 0xdc : 0xfc)); return InputKey::Changed;
    case 0xdb: Insert(t, (char)(shift ? 0x3f : 0xdf)); return InputKey::Changed;
    }
    if ((vk >= '0' && vk <= '9') || vk == ' ') { Insert(t, (char)vk); return InputKey::Changed; }
    if (vk >= 0x60 && vk <= 0x69) { Insert(t, (char)(vk - 0x30)); return InputKey::Changed; }   // Ziffernblock
    switch (vk) {
    case 8:                                                 // Ruecktaste: Zeichen vor der Marke
        if (t.cursor > 0) { if (t.cursor <= (int)t.text.size()) t.text.erase((size_t)t.cursor - 1, 1); t.cursor--; }
        return InputKey::Changed;
    case 0x24: t.cursor = 0; return InputKey::Changed;                       // Pos1
    case 0x23: t.cursor = (int)t.text.size(); return InputKey::Changed;     // Ende
    case 0x2e:                                              // Entf: Zeichen hinter der Marke
        if (t.cursor < (int)t.text.size()) t.text.erase((size_t)t.cursor, 1);
        return InputKey::Changed;
    case 0x25: if (t.cursor > 0) t.cursor--; return InputKey::Changed;
    case 0x27: if (t.cursor < (int)t.text.size()) t.cursor++; return InputKey::Changed;
    case 13: t.active = false; return InputKey::Enter;      // VMT+8 (Aktion des Formulars), dann inaktiv
    }
    return InputKey::None;
}

bool TextInputClick(TextInput& t, int mx, int my) {
    const bool in = mx >= t.x && my >= t.y && mx <= t.x + t.w && my <= t.y + t.h;   // seg25:006b (Raender eingeschlossen)
    if (in && !t.active) { t.active = true; return true; }
    if (t.active) { t.active = false; return true; }
    return false;
}

void DrawTextInput(render::Framebuffer& fb, const Font& font, const TextInput& t, int ox, int oy) {
    const int y = oy + t.y + (t.h - 12) / 2;                // seg3:172f: y + (Hoehe - 12) / 2, mittig
    if (t.active) {
        std::string s = t.text;
        s.insert(s.begin() + std::min(t.cursor, (int)s.size()), '|');
        DrawTextBox(fb, font, ox + t.x, y, t.w, 1, s, t.activeColor);
    } else {
        DrawTextBox(fb, font, ox + t.x, y, t.w, 1, t.text, t.color);
    }
}

}
