// What a recorded run was made with, and why it can't be played now (all six games). The words are shown over the
// picture.
#pragma once
#include "slug_screen.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace slugrun {
constexpr int kVersion = 1; // To be raised when a new release plays differently: older runs are then refused

struct Facts {
    std::string game; // "mslug2t"
    int version = kVersion;
    int console = 0, full = 0; // The machine; the play area
    int width = 320, fast = 0; // fast: Optimized
    std::string dips, more;    // MSLUG_DIPS and SLUG_DIPS_MORE: what the go-between set as the game started

    std::string Text() const {
        return "slug.game=" + game + "\nslug.version=" + std::to_string(version) +
            "\nslug.console=" + std::to_string(console) + "\nslug.full=" + std::to_string(full) +
            "\nslug.width=" + std::to_string(width) + "\nslug.fast=" + std::to_string(fast) + "\nslug.dips=" + dips +
            "\nslug.more=" + more + "\n";
    }
};

inline std::string Env(const char *name) {
    const char *e = getenv(name);
    return e ? e : "";
}

inline Facts Read(const std::string &text) {
    Facts f;
    f.version = 0;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "slug.game")
            f.game = value;
        else if (key == "slug.version")
            f.version = atoi(value.c_str());
        else if (key == "slug.console")
            f.console = atoi(value.c_str());
        else if (key == "slug.full")
            f.full = atoi(value.c_str());
        else if (key == "slug.width")
            f.width = atoi(value.c_str());
        else if (key == "slug.fast")
            f.fast = atoi(value.c_str());
        else if (key == "slug.dips")
            f.dips = value;
        else if (key == "slug.more")
            f.more = value;
    }
    return f;
}

// "": it can be played
inline std::string Refusal(const Facts &made, const Facts &now) {
    if (made.game != now.game) return "THIS RUN IS FROM ANOTHER GAME";
    if (made.version != now.version) return "THIS RUN IS FROM ANOTHER VERSION OF THE GAME";
    const auto needs = [](const std::string &what, const std::string &value) {
        return "THIS RUN NEEDS " + what + ": " + value;
    };
    if (made.console != now.console) return needs("MACHINE", made.console ? "HOME CONSOLE" : "ARCADE");
    if (made.full != now.full) return needs("PLAY AREA", made.full ? "FULL WIDTH" : "ORIGINAL");
    if (made.width != now.width)
        return needs("SCREEN SHAPE", slug_screen_label(made.width));
    if (made.fast && now.fast && made.fast != now.fast) return "THIS RUN WAS MADE WITH AN OLDER VERSION";
    if (made.fast != now.fast) return needs("SPEED", made.fast ? "OPTIMIZED" : "ARCADE");
    const auto words = [](const std::string &s) {
        std::istringstream in(s);
        std::vector<std::string> list;
        for (std::string w; in >> w;) list.push_back(w);
        return list;
    };
    const auto onOff = [](const std::string &v) { return std::string(v == "0" ? "OFF" : "ON"); };
    const auto differs = [](const std::vector<std::string> &a, const std::vector<std::string> &b, size_t n) {
        return (n < a.size() ? a[n] : "") != (n < b.size() ? b[n] : "");
    };
    const auto a = words(made.dips), b = words(now.dips), c = words(made.more), d = words(now.more);
    const std::string again = " (AND A NEW START)";
    if (differs(a, b, 0)) return needs("FREE PLAY", onOff(a.size() > 0 ? a[0] : "")) + again;
    if (differs(a, b, 1)) return needs("DIFFICULTY", a.size() > 1 ? a[1] : "?") + again;
    if (differs(a, b, 2)) return needs("LIVES", a.size() > 2 ? a[2] : "?") + again;
    if (differs(a, b, 3)) return needs("CONTINUE", onOff(a.size() > 3 ? a[3] : "")) + again;
    if (differs(a, b, 4)) return needs("TIME LIMIT", a.size() > 4 ? a[4] : "?") + again;
    if (differs(a, b, 5)) return "THIS RUN NEEDS ANOTHER CHOICE OF SHOW LEVEL" + again;
    static const char *const rest[] = {"DEMO SOUND", "HOW TO PLAY", "BLOOD", "GAME LANGUAGE"};
    for (size_t n = 0; n < 4; n++)
        if (differs(c, d, n)) return std::string("THIS RUN NEEDS ANOTHER CHOICE OF ") + rest[n] + again;
    return "";
}

inline std::string Clock(double seconds) {
    char t[24];
    snprintf(t, sizeof t, "%d:%02d", static_cast<int>(seconds) / 60, static_cast<int>(seconds) % 60);
    return t;
}
} // namespace slugrun
