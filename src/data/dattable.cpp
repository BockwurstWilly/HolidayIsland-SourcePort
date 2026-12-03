#include "dattable.h"
#include "files.h"
#include <cstdlib>

namespace data {

std::vector<Row> LoadTable(const std::string& name, int cols, bool keepEmpty) {
    std::vector<uint8_t> d = ReadFile("DATA\\" + name);
    std::vector<Row> rows;
    size_t i = 0;
    while (i < d.size()) {
        size_t e = i; while (e < d.size() && d[e] != '\n') e++;
        std::string line((const char*)&d[i], e - i);
        i = e + 1;
        size_t c = line.find('{'); if (c != std::string::npos) line.resize(c);
        if (line.size() > (size_t)cols * 5) line.resize((size_t)cols * 5);
        Row r; const char* p = line.c_str();
        while (*p) {
            while (*p == ' ' || *p == '\r' || *p == '\t') p++;
            if (!*p) break;
            char* end; long v = strtol(p, &end, 10);
            if (end == p) break;
            r.push_back((int)v); p = end;
        }
        if ((int)r.size() >= cols) { r.resize((size_t)cols); rows.push_back(r); }
        else if (keepEmpty) rows.push_back(Row());
    }
    return rows;
}

std::vector<int> LoadNamedBlock(const std::string& name, const std::string& blockName, int count) {
    std::vector<uint8_t> d = ReadFile("DATA\\" + name);
    std::string text((const char*)d.data(), d.size());
    size_t p = text.find(blockName + ":");
    if (p == std::string::npos) throw Error(name + ": Block " + blockName + " fehlt");
    p = text.find('\n', p);
    std::vector<int> out;
    const char* s = text.c_str() + (p == std::string::npos ? text.size() : p);
    while ((int)out.size() < count) {
        while (*s == ' ' || *s == '\r' || *s == '\n' || *s == '\t') s++;
        char* end; long v = strtol(s, &end, 10);
        if (end == s) break;                                  // naechste Ueberschrift oder Dateiende
        out.push_back((int)v); s = end;
    }
    if ((int)out.size() != count) throw Error(name + ": Block " + blockName + " hat zu wenige Zahlen");
    return out;
}

}
