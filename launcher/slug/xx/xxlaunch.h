// SPDX-License-Identifier: GPL-3.0-only
// Prepares the player's copy of Metal Slug XX once, and reads and changes the game's settings. The copying itself is in
// xxcopy.h, the list of settings in metalslugxx_rows.h.
#pragma once
#include "xxcopy.h"
#include "metalslugxx_rows.h"

namespace xxlaunch {
namespace fs = std::filesystem;

struct Folders {
    fs::path program; // metalslugxx.exe, its libraries and shaders/
    fs::path tables;  // our scenery tables (art/*.map *.obj *.soft)
    fs::path game;    // the unpacked copy (made by Prepare), or the folder the player picked
    fs::path player;  // saves, options.txt, metalslugxx.ini, wide/, Recordings/ (made by Prepare)

    fs::path OptionsTxt() const { return player / "options.txt"; }
};

// A copy of another version, unpacked by an earlier GunRun, doesn't count.
inline bool HasGame(const Folders &folders) {
    return xxcopy::IsGameFolder(folders.game) && xxcopy::LookInFolder(folders.game).kind != xxcopy::Kind::kNothing;
}

// Which tables the scenery was made from: names and sizes, kept in wide/ready. An update with other tables makes it again
inline std::string TablesMark(const Folders &folders) {
    std::error_code error;
    uint64_t sum = 0;
    for (const auto &entry : fs::directory_iterator(folders.tables, error)) {
        uint64_t one = 14695981039346656037ull;
        for (const unsigned char letter : entry.path().filename().string() + ' ' + std::to_string(entry.file_size(error)))
            one = (one ^ letter) * 1099511628211ull;
        sum += one;
    }
    return std::to_string(sum);
}

inline std::string SceneryMark(const Folders &folders, bool ultra) {
    return (ultra ? "21x9-v3-" : "") + TablesMark(folders);
}

inline bool HasScenery(const Folders &folders, bool ultra = false) {
    std::error_code error;
    const fs::path ready = folders.player / (ultra ? "uw21" : "wide") / "ready";
    if (!fs::is_regular_file(ready, error)) return false;
    const auto mark = xxcopy::ReadAll(ready);
    return std::string(mark.begin(), mark.end()) == SceneryMark(folders, ultra);
}

inline void MakeScenery(const Folders &folders, const xxcopy::Progress &progress, bool ultra = false) {
    const fs::path out = folders.player / (ultra ? "uw21" : "wide");
    xxcopy::Scenery(folders.game, folders.tables, out, progress, ultra);
    const std::string mark = SceneryMark(folders, ultra);
    xxcopy::WriteAll(out / "ready", {mark.begin(), mark.end()});
}

// Unpacks a package (a folder is used where it is) and makes the scenery for the sides of the wide picture. progress is
// called with 0 to 100. When it returns false, the work stops. What was finished before is not done again. Throws
// xxcopy::Error with a text for the player.
inline void Prepare(Folders &folders, const xxcopy::Found &found, const xxcopy::Progress &progress = {}) {
    const auto part = [&](int from, int to) {
        return [=, &progress](int percent) { return !progress || progress(from + percent * (to - from) / 100); };
    };
    xxcopy::Need(found.kind != xxcopy::Kind::kNothing, "No Metal Slug XX chosen.");
    if (found.kind == xxcopy::Kind::kFolder)
        folders.game = found.where;
    else if (!HasGame(folders))
        xxcopy::Package(found.where).Unpack(folders.game, part(0, 40));
    fs::create_directories(folders.player);
    if (!HasScenery(folders)) MakeScenery(folders, part(40, 100));
}

// Which choice of a setting is on
inline int Chosen(const metalslugxx::Options &options, const metalslugxx::Row &row) {
    const auto at = options.find(row.setting);
    for (size_t i = 0; at != options.end() && i < row.values.size(); ++i)
        if (row.values[i] == at->second) return int(i);
    return 0;
}

// Changes a setting. The first choice is the game's default and is not written. widescreen always is, because the game
// alone would start in 4:3.
inline void Choose(metalslugxx::Options &options, const metalslugxx::Row &row, int choice) {
    if ((choice > 0 && size_t(choice) < row.values.size()) || std::string(row.setting) == "widescreen")
        options[row.setting] = row.values[size_t(choice)];
    else
        options.erase(row.setting);
}
} // namespace xxlaunch
