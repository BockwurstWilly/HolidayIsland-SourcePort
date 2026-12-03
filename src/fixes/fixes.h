// Tabelle aller bewussten Abweichungen vom Verhalten des Originals.
// Regel: Code, der etwas anders macht als HOLIDAY.EXE, fragt hier einen benannten Schalter ab.
// Im Modus "originalgetreu" (original=1 in holiday_port.ini) sind alle Schalter aus.
#pragma once
#include <string>
#include <vector>

namespace fixes {

struct Fix {
    const char* id;          // Schluessel in holiday_port.ini, Abschnitt [fixes]
    const char* text;        // was der Schalter aendert und warum
    bool byDefault;
    bool enabled;
};

std::vector<Fix>& All();
bool Enabled(const char* id);                       // unbekannte id = false
bool Set(const std::string& id, bool on);           // false, wenn es die id nicht gibt
void SetOriginalMode(bool on);                      // true: alle Schalter aus, Set() wird ignoriert

}
