// Kompass (Formular TKompassform, seg8:2c04 ff., DS:6620). Oeffnet sich ueber den Eckknopf unten rechts
// (Umschalter Haupt+0x40C, seg5:0456: an -> seg8:314f, aus -> seg8:3243 Hoehe 0).
// Fenster 60 x 76 (FormCreate: Left = DS:54FC - 60, Top 0), Grundbild KOMP.BMP, Schliessfeld 16 x 16 bei 0,0
// (Knopfkomponente, Ton 8/0x0A, seg8:2b5b schliesst und loest den Eckknopf). Vier Radioknoepfe 20 x 20
// (seg25:0559/0666, Ton 9 beim Einrasten, seg3:15d2): unten KOMPSU = Richtung 0, links KOMPWE = 1, oben KOMPNO = 2,
// rechts KOMPOS = 3 (seg8:29e3/2afd/2a9f/2a41 -> seg3:254d); eingerastet die Fassung ...PR.
// Ziehen an der Leiste links (x 0..15, y ab 16, seg8:3329): das Fenster klappt dabei auf 16 Pixel zusammen.
// Tasten: FormKeyDown seg8:3557 reicht alles an den Hauptschirm weiter (seg5:2e09) - im Port nimmt main die Tasten
// bei offenem Kompass direkt. Maus: BildMouseDown/Move/Up seg8:3329/346f/34fc.
#pragma once
#include "font.h"
#include "../data/files.h"

namespace ui {

struct KompassData {
    data::Atlas back, close, closePressed;
    data::Atlas button[4], buttonPressed[4];   // je Richtung 0..3
};

KompassData LoadKompass();                     // wirft data::Error

struct Kompass {
    bool visible = false;
    bool placed = false;                       // Lage gesetzt (FormCreate)
    int left = 0, top = 0;
    int pressed = 0;                           // 1 Schliessfeld gedrueckt
    bool dragging = false; int grabX = 0, grabY = 0;
};

void OpenKompass(Kompass& k, int screenW);     // seg8:314f
void CloseKompass(Kompass& k);                 // seg8:3243

struct KompassEvents { bool mouseOver = false; bool closed = false; int rotate = -1; };
// rot: aktuelle Blickrichtung (DS:007C), bestimmt den eingerasteten Knopf (seg8:3256)
KompassEvents UpdateKompass(Kompass& k, int rot, int mx, int my, bool pressed, bool released, bool leftDown,
                            int screenW, int screenH);
void DrawKompass(render::Framebuffer& fb, const Kompass& k, const KompassData& d, int rot);

}
