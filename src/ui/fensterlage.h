// Fensterlagen im Spielstand (seg3:08d7). Der Abschnitt hinter seg3:0d4c enthaelt fuer die Formulare der Tabelle
// DS:646C (17 Eintraege, ohne Eintrag 2) je 10 Bytes: Top, Left, Width, Height (Word), Sichtbar, ein weiteres Byte.
// Beim Laden setzt das Original Top/Left/Width/Height nur fuer Formulare, die nicht in der Menge DS:148E stehen
// (2, 3, 8, 10, 11, 14), und begrenzt danach (ausser 10/11): Top = min(Top, DS:54FE - max(Height, 16)),
// Left = min(Left, DS:54FC - Width) - nur nach rechts/unten, nicht nach links/oben.
// Die Werte stammen vom Desktop des Spielers beim Speichern; der Port setzt den Bildschirm (DS:54FC/54FE) seiner
// Bildgroesse gleich, wie ein Original, das bildschirmfuellend laeuft.
// Formulare (DS:646C[k], seg3:0688 ff.): 0 DS:6544, 1 Baumenue (DS:6516), 2 Dateimenue (DS:6600), 4 Geldmenue (DS:6F04), 13 Hauptschirm (DS:6532), 15 Gebaeudeuebersicht (DS:6FB4),
// 16 Uebersichtskarte (DS:723A); die uebrigen sind noch nicht zugeordnet.
#pragma once
#include "../save/savegame.h"

namespace ui {

enum { FORM_BAUMENUE = 1, FORM_GELDMENUE = 4, FORM_HAUPTSCHIRM = 13, FORM_GEBAEUDE = 15, FORM_UEBERSICHT = 16 };

// Lage des Formulars k nach dem Laden; false, wenn das Original sie nicht uebernimmt (Menge DS:148E, Eintrag fehlt)
bool SavedWindowPos(const save::SaveGame& g, int form, int screenW, int screenH, int& left, int& top);

}
