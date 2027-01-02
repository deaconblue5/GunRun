// SPDX-License-Identifier: GPL-3.0-only
// Everything the launcher does with the player's own copy of Metal Slug XX (Xbox 360):
//   Look      finds out what a file or folder is: the original package, or a folder with the game's files
//   Package   unpacks the package into such a folder, and checks every block against the package's own checksums
//   Scenery   makes the scenery beyond the ends of the maps (wide/<map>.bin) from the game's pictures and our tables,
//             which say what goes where and contain no pictures
// The files may be damaged. So every offset is checked, and every error is an exception with a text for the player.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace xxcopy {
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
using Progress = std::function<bool(int percent)>; // false = the player pressed Cancel

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

constexpr uint32_t kTitle = 0x58410972;

// Numbers of n bytes, big-endian and little-endian
inline uint32_t Be(const uint8_t *bytes, int n = 4) {
    uint32_t value = 0;
    while (n--) value = value << 8 | *bytes++;
    return value;
}

inline uint32_t Le(const uint8_t *bytes, int n = 4) {
    uint32_t value = 0;
    while (n--) value = value << 8 | bytes[n];
    return value;
}

inline void Need(bool ok, const char *text) {
    if (!ok) throw Error(text);
}

inline Bytes ReadAll(const fs::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    Need(bool(file), "A file could not be opened.");
    Bytes data(size_t(file.tellg()));
    file.seekg(0);
    Need(bool(file.read(reinterpret_cast<char *>(data.data()), std::streamsize(data.size()))),
        "A file could not be read.");
    return data;
}

// Writes the whole file, or leaves the old one as it was.
inline void WriteAll(const fs::path &path, const Bytes &data) {
    const fs::path unfinished = fs::path(path).concat(".part");
    {
        std::ofstream file(unfinished, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char *>(data.data()), std::streamsize(data.size()));
        file.flush();
        if (!file) {
            file.close();
            std::error_code ignored;
            fs::remove(unfinished, ignored);
            throw Error("Could not write. Is the disk full?");
        }
    }
    fs::rename(unfinished, path);
}

inline std::array<uint8_t, 20> Sha1(const uint8_t *data, size_t size) {
    uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
    Bytes tail(data + size / 64 * 64, data + size);
    tail.push_back(0x80);
    while (tail.size() % 64 != 56) tail.push_back(0);
    for (int i = 7; i >= 0; --i) tail.push_back(uint8_t(uint64_t(size) * 8 >> i * 8));
    const auto rol = [](uint32_t v, int s) { return v << s | v >> (32 - s); };
    const auto block = [&](const uint8_t *p) {
        uint32_t w[80], a = h[0], b = h[1], c = h[2], e = h[3], g = h[4];
        for (int i = 0; i < 16; ++i) w[i] = Be(p + i * 4);
        for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        for (int i = 0; i < 80; ++i) {
            const uint32_t f = i < 20 ? (b & c) | (~b & e)
                : i < 40              ? b ^ c ^ e
                : i < 60              ? (b & c) | (b & e) | (c & e)
                                      : b ^ c ^ e;
            const uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
            const uint32_t v = rol(a, 5) + f + g + k + w[i];
            g = e;
            e = c;
            c = rol(b, 30);
            b = a;
            a = v;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += e;
        h[4] += g;
    };
    for (size_t i = 0; i + 64 <= size; i += 64) block(data + i);
    for (size_t i = 0; i < tail.size(); i += 64) block(tail.data() + i);
    std::array<uint8_t, 20> result;
    for (int i = 0; i < 20; ++i) result[i] = uint8_t(h[i / 4] >> (24 - i % 4 * 8));
    return result;
}

constexpr uint32_t kXexStart = 0x8000; // Enough for all that OtherVersion reads

// The start of a default.xex, looked at before anything is unpacked: the translated code fits only one version of the
// game. Returns nothing for that one, else a text for the player. The build of 10 February 2010 is fine too: the game
// turns it into that one as it starts (TurnXex in the engine).
inline std::string OtherVersion(const Bytes &start) {
    constexpr uint32_t kEntry = 0x8242CF68, kVersion = 0x00000101; // 0.0.1.1, the first code that runs
    constexpr uint32_t kEarlier = 0x8242C958;
    Need(start.size() >= 24 && !std::memcmp(start.data(), "XEX2", 4), "The game's program (default.xex) is damaged.");
    uint32_t entry = 0, version = 0, built = 0;
    for (uint32_t i = 0, count = Be(&start[20]); i < count && 32 + uint64_t(i) * 8 <= start.size(); ++i) {
        const uint32_t key = Be(&start[24 + i * 8]), value = Be(&start[28 + i * 8]);
        if (key == 0x10100) entry = value;
        if (key == 0x18002 && uint64_t(value) + 8 <= start.size()) built = Be(&start[value + 4]);
        if (key == 0x40006 && uint64_t(value) + 8 <= start.size()) version = Be(&start[value + 4]);
    }
    if ((entry == kEntry && (!version || version == kVersion)) || entry == kEarlier) return {};
    // There are at least two, of the same size: 10 and 22 February 2010. The date tells them apart.
    std::string shown;
    const std::time_t when = built;
    if (const std::tm *day = built ? std::gmtime(&when) : nullptr) {
        char text[32];
        if (std::strftime(text, sizeof text, "%Y-%m-%d", day)) shown = std::string(", built on ") + text;
    }
    return "This is a different version of Metal Slug XX" + shown +
        ". GunRun needs the one built on 2010-02-22, usually named Metal Slug XX (World) (XBLA).";
}

inline std::string OtherVersion(const fs::path &xex) {
    std::ifstream file(xex, std::ios::binary);
    Bytes start(kXexStart);
    file.read(reinterpret_cast<char *>(start.data()), std::streamsize(start.size()));
    start.resize(size_t(file.gcount()));
    return OtherVersion(start);
}

// ---- The package --------------------------------------------------------------------------------
class Package {
public:
    struct File {
        std::string name;
        bool folder, straight;
        uint32_t blocks, start, size;
        int parent;
    };

    std::vector<File> files;

    explicit Package(const fs::path &path) : file_(path, std::ios::binary | std::ios::ate) {
        Need(bool(file_), "Couldn't open the file.");
        size_ = uint64_t(file_.tellg());
        Open();
    }

    // For a package that is already in memory (out of a zip).
    explicit Package(Bytes data) : memory_(std::move(data)) {
        size_ = memory_.size();
        Open();
    }

    uint32_t title() const { return title_; }

    uint32_t type() const { return type_; } // 2 = an add-on

    const std::string &id() const { return id_; } // 40 hex digits, the start of its file name on the console

    // Whether the game is in it, and in which version: empty for the right one, else a text for the player
    std::string OtherGame() {
        for (size_t i = 0; i < files.size(); ++i)
            if (const File &file = files[i]; !file.folder && PathOf(i) == "default.xex") {
                Bytes start;
                for (uint32_t block = file.start; start.size() < std::min(file.size, kXexStart);
                     block = file.straight ? block + 1 : Next(block)) {
                    const Bytes data = Data(block);
                    start.insert(start.end(), data.begin(), data.end());
                }
                return OtherVersion(start);
            }
        return "The game isn't in this package.";
    }

    // The contents of one small file. most: the largest size that is accepted.
    Bytes Contents(size_t index, uint32_t most) {
        const File &file = files.at(index);
        Need(!file.folder && file.size <= most && uint64_t(file.blocks) * 4096 >= file.size,
            "The package is damaged (sizes).");
        Bytes all;
        for (uint32_t block = file.start; all.size() < file.size; block = file.straight ? block + 1 : Next(block)) {
            const Bytes data = Data(block);
            all.insert(all.end(), data.begin(), data.begin() + std::min<size_t>(4096, file.size - all.size()));
        }
        return all;
    }

    // Only plain names are accepted, so that nothing is written outside the folder.
    fs::path PathOf(size_t index) const {
        fs::path path;
        for (int depth = 0;; ++depth) {
            Need(depth < 16, "The package is damaged (folders).");
            const File &file = files[index];
            Need(file.name != "." && file.name != ".." && file.name.back() != '.' && file.name.back() != ' ',
                "The package has a file name that is not allowed.");
            for (const unsigned char letter : file.name)
                Need(letter >= 32 && letter < 127 && !std::strchr("\\/:*?\"<>|", letter),
                    "The package has a file name that is not allowed.");
            path = path.empty() ? fs::path(file.name) : fs::path(file.name) / path;
            if (file.parent < 0) return path;
            Need(size_t(file.parent) < files.size() && files[file.parent].folder, "The package is damaged (folders).");
            index = size_t(file.parent);
        }
    }

    void Unpack(const fs::path &out, const Progress &progress = {}) {
        uint64_t total = 0, done = 0;
        for (const File &file : files)
            if (!file.folder) total += file.size;
        Need(total < uint64_t(1) << 32, "The package is damaged (sizes).");
        fs::create_directories(out);
        // default.xex comes last. So a folder that has it is complete, even if the work was stopped before.
        std::vector<size_t> order;
        for (size_t i = 0; i < files.size(); ++i)
            if (PathOf(i) != "default.xex") order.push_back(i);
        for (size_t i = 0; i < files.size(); ++i)
            if (PathOf(i) == "default.xex") order.push_back(i);
        for (const size_t i : order) {
            const File &file = files[i];
            const fs::path target = out / PathOf(i);
            if (file.folder) {
                fs::create_directories(target);
                continue;
            }
            Need(uint64_t(file.blocks) * 4096 >= file.size, "The package is damaged (sizes).");
            fs::create_directories(target.parent_path());
            const fs::path unfinished = fs::path(target).concat(".part");
            std::ofstream written(unfinished, std::ios::binary | std::ios::trunc);
            uint32_t block = file.start;
            bool cancel = false;
            try {
                for (uint32_t left = file.size; left;) {
                    const Bytes data = Data(block);
                    const uint32_t size = std::min<uint32_t>(left, 4096);
                    written.write(reinterpret_cast<const char *>(data.data()), size);
                    Need(bool(written), "Could not write. Is the disk full?");
                    left -= size;
                    done += size;
                    if (left) block = file.straight ? block + 1 : Next(block);
                    if (progress && (done >> 12) % 256 == 0 && !progress(int(done * 100 / total))) {
                        cancel = true;
                        break;
                    }
                }
                written.close();
                Need(bool(written), "Could not write. Is the disk full?");
                Need(!cancel, "Cancelled.");
                fs::rename(unfinished, target);
            } catch (...) {
                written.close();
                std::error_code ignored;
                fs::remove(unfinished, ignored);
                throw;
            }
        }
        if (progress) progress(100);
    }

private:
    void Open() {
        // Check this first, so that a short text file isn't called "not complete".
        Bytes header = size_ < 4 ? Bytes(4) : Read(0, 4);
        Need(!std::memcmp(header.data(), "LIVE", 4) || !std::memcmp(header.data(), "PIRS", 4) ||
                !std::memcmp(header.data(), "CON ", 4),
            "This is not an Xbox 360 file.");
        header = Read(0, 0x1000);
        title_ = Be(&header[0x360]);
        type_ = Be(&header[0x344]);
        for (int i = 0; i < 20; ++i)
            id_ += "0123456789ABCDEF"[header[0x32C + i] >> 4], id_ += "0123456789ABCDEF"[header[0x32C + i] & 15];
        base_ = (uint64_t(Be(&header[0x340])) + 0xFFF) & ~uint64_t(0xFFF);
        Need(Be(&header[0x3A9]) == 0, "This package is of another kind (not a downloaded game).");
        const uint8_t *volume = &header[0x379];
        shift_ = volume[2] & 1 ? 0 : 1;
        uint32_t block = Le(volume + 5, 3);
        const uint32_t count = Le(volume + 3, 2);
        Need(count <= 64, "The package is damaged (list of files).");
        for (uint32_t table = 0; table < count; ++table) {
            const Bytes data = Data(block);
            for (int entry = 0; entry < 64; ++entry) {
                const uint8_t *bytes = &data[entry * 64];
                const int name_size = bytes[0x28] & 0x3F;
                if (!name_size) continue;
                Need(name_size <= 40, "The package is damaged (a file name).");
                files.push_back({std::string(reinterpret_cast<const char *>(bytes), name_size),
                    bool(bytes[0x28] & 0x80), bool(bytes[0x28] & 0x40), Le(bytes + 0x29, 3), Le(bytes + 0x2F, 3),
                    Be(bytes + 0x34), int16_t(Be(bytes + 0x32, 2))});
            }
            if (table + 1 < count) block = Next(block);
        }
    }

    std::ifstream file_;
    Bytes memory_;
    uint64_t size_ = 0, base_ = 0;
    uint32_t title_ = 0, type_ = 0;
    std::string id_;
    int shift_ = 0;
    uint64_t table_ = ~uint64_t(0);
    Bytes sums_;

    Bytes Read(uint64_t offset, uint32_t size) {
        Need(offset <= size_ && size <= size_ - offset, "The file is not complete.");
        if (!memory_.empty())
            return Bytes(memory_.begin() + std::ptrdiff_t(offset), memory_.begin() + std::ptrdiff_t(offset + size));
        Bytes data(size);
        file_.clear();
        file_.seekg(std::streamoff(offset));
        Need(bool(file_.read(reinterpret_cast<char *>(data.data()), size)), "The file could not be read.");
        return data;
    }

    // Where a block is in the file. There are tables of checksums between the blocks: one for every 0xAA blocks, and
    // more for every 0x70E4 and 0x4AF768.
    uint64_t At(uint32_t block) const {
        uint64_t place = block + (uint64_t((block + 0xAA) / 0xAA) << shift_);
        if (block >= 0xAA) place += uint64_t((block + 0x70E4) / 0x70E4) << shift_;
        if (block >= 0x70E4) place += uint64_t((block + 0x4AF768) / 0x4AF768) << shift_;
        return base_ + (place << 12);
    }

    const uint8_t *Sum(uint32_t block) {
        const uint64_t table = At(block / 0xAA * 0xAA) - (0x1000u << shift_);
        if (table != table_) {
            sums_ = Read(table, 0x1000);
            table_ = table;
        }
        return &sums_[block % 0xAA * 0x18];
    }

    uint32_t Next(uint32_t block) { return Be(Sum(block) + 21, 3); }

    Bytes Data(uint32_t block) {
        Bytes data = Read(At(block), 0x1000);
        const auto sum = Sha1(data.data(), data.size());
        Need(!std::memcmp(sum.data(), Sum(block), 20), "The package is damaged (a block does not match its sum).");
        return data;
    }
};

enum class Kind { kNothing, kFolder, kPackage };

// What the player chose. where: the folder with default.xex, or the package. text: what to show.
struct Found {
    Kind kind = Kind::kNothing;
    fs::path where;
    std::string text;
};

inline bool IsGameFolder(const fs::path &folder) {
    std::error_code error;
    return fs::is_regular_file(folder / "default.xex", error) &&
        fs::is_regular_file(folder / "media" / "__gmdat.xzp", error) &&
        fs::is_regular_file(folder / "media" / "xui.xzp", error);
}

inline Found LookInFolder(const fs::path &folder) {
    try {
        const std::string why = OtherVersion(folder / "default.xex");
        if (!why.empty()) return {Kind::kNothing, {}, why};
    } catch (const std::exception &problem) {
        return {Kind::kNothing, {}, problem.what()};
    }
    return {Kind::kFolder, folder, "Metal Slug XX, unpacked"};
}

inline Found Look(const fs::path &path) {
    std::error_code error;
    if (fs::is_directory(path, error)) {
        if (IsGameFolder(path)) return LookInFolder(path);
        std::string why = "No Metal Slug XX in this folder.";
        // Also look where a console keeps it: 58410972/000D0000/<package>.
        for (const char *sub : {"", "000D0000", "58410972/000D0000", "Content/0000000000000000/58410972/000D0000"}) {
            const fs::path folder = *sub ? path / sub : path;
            if (!fs::is_directory(folder, error)) continue;
            for (const auto &entry : fs::directory_iterator(folder, error)) {
                std::error_code ignored;
                if (!entry.is_regular_file(ignored) || entry.file_size(ignored) < 0x2000) continue;
                const Found found = Look(entry.path());
                if (found.kind != Kind::kNothing) return found;
                if (found.text.find("different version") != std::string::npos) why = found.text;
            }
        }
        return {Kind::kNothing, {}, why};
    }
    if (path.filename() == "default.xex" && IsGameFolder(path.parent_path()))
        return LookInFolder(path.parent_path());
    try {
        Package package(path);
        if (package.title() != kTitle) return {Kind::kNothing, {}, "This is the package of another game."};
        bool has_game = false;
        for (size_t i = 0; i < package.files.size(); ++i) has_game |= package.PathOf(i) == "default.xex";
        if (!has_game) return {Kind::kNothing, {}, "This package does not hold the game (an add-on?)."};
        if (const std::string why = package.OtherGame(); !why.empty()) return {Kind::kNothing, {}, why};
        return {Kind::kPackage, path, "Metal Slug XX, Xbox 360 package"};
    } catch (const std::exception &problem) {
        return {Kind::kNothing, {}, problem.what()};
    }
}

// ---- Scenery past the ends of the maps ----------------------------------------------------------
// The game's data file (.xzp): a list of files with a name, an offset and a size.
class Archive {
public:
    explicit Archive(const fs::path &path) : data_(ReadAll(path)) {
        Need(data_.size() > 22, "The game's data file is damaged.");
        const uint64_t list_size = Be(&data_[16]), count = Be(&data_[20], 2), body = 22 + list_size;
        Need(body <= data_.size(), "The game's data file is damaged.");
        uint64_t at = 22;
        for (uint64_t entry = 0; entry < count; ++entry) {
            Need(at + 9 <= body, "The game's data file is damaged.");
            const uint64_t size = Be(&data_[at]), offset = body + Be(&data_[at + 4]), chars = data_[at + 8];
            at += 9;
            Need(at + chars * 2 <= body && offset <= data_.size() && size <= data_.size() - offset,
                "The game's data file is damaged.");
            std::string name;
            for (uint64_t letter = 0; letter < chars; ++letter) name += char(data_[at + letter * 2 + 1]);
            at += chars * 2;
            files_[name] = {offset, size};
        }
    }

    bool Has(const std::string &name) const { return files_.count(name) != 0; }

    // Some levels only need extra scenery for 21:9, so have no table for the narrower shapes.
    std::vector<std::string> Maps() const {
        std::vector<std::string> maps;
        for (const auto &file : files_) {
            const std::string &name = file.first;
            if (name.size() != 14 || name.compare(0, 6, "MS7MST") || name.compare(10, 4, ".tex")) continue;
            const auto number = name.substr(6, 4);
            if (number.find_first_not_of("0123456789") == std::string::npos && Has("MS7MST" + number + ".pal"))
                maps.push_back(number);
        }
        return maps;
    }

    Bytes Get(const std::string &name) const {
        const auto found = files_.find(name);
        Need(found != files_.end(), "The game's data file misses a map.");
        return Bytes(data_.begin() + std::ptrdiff_t(found->second.first),
            data_.begin() + std::ptrdiff_t(found->second.first + found->second.second));
    }

private:
    Bytes data_;
    std::map<std::string, std::pair<uint64_t, uint64_t>> files_;
};

// One map of the game: up to three layers of pages (128 x 128 pixels, 256 colours), and the palettes.
class Map {
    struct Page {
        int bank = -1;
        const uint8_t *px = nullptr;
    };

    struct Layer {
        int columns = 0, rows = 0;
        std::vector<int32_t> pages; // column by column
    };

    using Rgba = std::vector<uint32_t>;   // 0xAABBGGRR, 0 is transparent
    static constexpr int64_t kClear = -1; // a new pixel that has to be transparent
    using New = std::map<std::pair<int, int>, int64_t>;
    Bytes textures_, palettes_;
    std::map<char, Layer> layers_;
    // From the head of the texture file: [1] the first animated page (or -1), [2] the number of frames,
    // [3] the pages in one frame, [4] 1 if the animation is a glow the game draws over the map
    int32_t animation_[5];

    // The page with this number. px is null if there is none.
    Page At(int64_t number) const {
        if (number < 0) return {};
        Need(uint64_t(number) * 4 + 36 <= textures_.size(), "A map of the game is damaged.");
        const uint32_t entry = Le(&textures_[32 + size_t(number) * 4]);
        if (entry == 0xFFFFFFFF) return {};
        const uint64_t offset = uint64_t(entry & 0xFFFFFF) * 16384 + 8224;
        Need(offset + 16384 <= textures_.size() && (uint64_t(entry >> 24) + 1) * 1024 <= palettes_.size(),
            "A map of the game is damaged.");
        return {int(entry >> 24), &textures_[offset]};
    }

    const uint8_t *Colour(int bank, int index) const { return &palettes_[size_t(bank) * 1024 + size_t(index) * 4]; }

    // Whether the page is animated. The page of the next frame is animation_[3] numbers later.
    bool Moves(int64_t number) const {
        return animation_[1] <= number && number < int64_t(animation_[1]) + animation_[3];
    }

    // A whole layer as one picture, in one frame of the animation
    Rgba Canvas(const Layer &layer, int frame) const {
        const size_t width = size_t(layer.columns) * 128;
        Rgba picture(width * size_t(layer.rows) * 128);
        for (int column = 0; column < layer.columns; ++column)
            for (int row = 0; row < layer.rows; ++row) {
                int64_t number = layer.pages[size_t(column * layer.rows + row)];
                if (frame && animation_[1] >= 0 && Moves(number) && At(number + int64_t(frame) * animation_[3]).px)
                    number += int64_t(frame) * animation_[3];
                const Page page = At(number);
                if (!page.px) continue;
                uint32_t colours[256];
                for (int index = 0; index < 256; ++index) {
                    const uint8_t *colour = Colour(page.bank, index);
                    colours[index] = colour[3] > 127 ? 0xFF000000u | colour[2] << 16 | colour[1] << 8 | colour[0] : 0;
                }
                for (size_t y = 0; y < 128; ++y)
                    for (size_t x = 0; x < 128; ++x)
                        picture[(size_t(row) * 128 + y) * width + size_t(column) * 128 + x] =
                            colours[page.px[y * 128 + x]];
            }
        return picture;
    }

    // A colour as one number, and one part of it (0 red, 1 green, 2 blue)
    static int64_t Rgb(int r, int g, int b) { return r | g << 8 | b << 16; }

    static int Part(int64_t colour, int part) { return int(colour >> part * 8 & 255); }

    // The page a pixel is on; also right for negative pixels
    static int Down(int pixel) { return pixel >= 0 ? pixel / 128 : -((127 - pixel) / 128); }

public:
    Map(const Archive &archive, const std::string &number)
        : textures_(archive.Get("MS7MST" + number + ".tex")), palettes_(archive.Get("MS7MST" + number + ".pal")) {
        Need(textures_.size() >= 8224, "A map of the game is damaged.");
        for (int k = 0; k < 5; ++k) animation_[k] = int32_t(Le(&textures_[size_t(k) * 4]));
        Need(animation_[2] < 64 && animation_[3] >= 0 && animation_[3] < 4096, "A map of the game is damaged.");
        for (const char letter : {'A', 'B', 'C'}) {
            const std::string k = "map_MS7MST" + number + letter + "H";
            if (!archive.Has(k + "inf.bin")) continue;
            const Bytes info = archive.Get(k + "inf.bin"), table = archive.Get(k + "tbl.bin");
            Need(info.size() >= 24, "A map of the game is damaged.");
            Layer layer;
            layer.columns = int(Le(&info[16]));
            layer.rows = int(Le(&info[20]));
            Need(layer.columns > 0 && layer.rows > 0 && layer.columns < 512 && layer.rows < 512 &&
                    size_t(layer.columns * layer.rows) * 4 <= table.size(),
                "A map of the game is damaged.");
            for (size_t at = 0; at + 4 <= table.size(); at += 4) layer.pages.push_back(int32_t(Le(&table[at])));
            layers_[letter] = std::move(layer);
        }
    }

    // One of our tables. The name is the file's, for example 0201L_A-c.map: map, side, layers.
    struct Table {
        std::string name;
        Bytes data;
    };

    // Returns the contents of wide/<map>.bin. Each pixel beyond the end of the map is copied from a place in the map
    // that our tables name, and its colour is corrected a little. The result is cut into pages of 128 x 128 with the
    // map's own palettes.
    Bytes Pack(std::vector<Table> tables, bool ultra = false) const {
        std::sort(tables.begin(), tables.end(), [](const Table &a, const Table &b) { return a.name < b.name; });

        struct Src {
            int x, y, change[3];
        };

        std::map<char, std::map<std::pair<int, int>, Src>> from;
        std::string soft, objects, lamps;
        for (const Table &table : tables) {
            const std::string rest = table.name.substr(4);
            if (rest == ".soft") {
                soft.assign(table.data.begin(), table.data.end());
                continue;
            }
            if (rest == ".glow") {
                lamps.assign(table.data.begin(), table.data.end());
                continue;
            }
            if (rest == ".obj") {
                objects.assign(table.data.begin(), table.data.end());
                continue;
            }
            const char side = rest[0];
            const std::string layers =
                rest.size() > 1 && rest[1] == '_' ? rest.substr(2, rest.find_first_of("-.") - 2) : "ABC";
            Need(table.data.size() >= 20, "One of our scenery tables is damaged.");
            int head[5];
            for (int i = 0; i < 5; ++i) head[i] = int32_t(Le(&table.data[size_t(i) * 4]));
            const int height = head[1], edge = head[2], outside = head[3], overlap = head[4], width = outside + overlap;
            Need(width > 0 && height > 0 && width < 65536 && height < 65536 &&
                    table.data.size() == 20 + size_t(width) * size_t(height) * 7,
                "One of our scenery tables is damaged.");
            const int left = side == 'L' ? edge - overlap : edge - outside;
            const uint8_t *source = &table.data[20], *change = source + size_t(width) * size_t(height) * 4;
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x, source += 4, change += 3) {
                    const Src pixel{int16_t(Le(source, 2)), int16_t(Le(source + 2, 2)),
                        {int8_t(change[0]), int8_t(change[1]), int8_t(change[2])}};
                    if (pixel.x >= 0)
                        for (const char layer : layers) from[layer][{left + x, y}] = pixel;
                }
        }
        const int frames = animation_[1] >= 0 && animation_[4] != 1 ? std::max(1, animation_[2]) : 1;

        struct Cell {
            uint8_t layer, frames;
            int column, row, page;
        };

        std::vector<Cell> cells;
        std::vector<std::pair<int, Bytes>> pages;
        std::map<std::pair<int, int64_t>, std::pair<int, int>> nearest;
        for (const char letter : {'C', 'B', 'A'}) {
            const auto at = layers_.find(letter);
            if (at == layers_.end()) continue;
            const Layer &layer = at->second;
            const int64_t width = layer.columns * 128, height = layer.rows * 128;
            bool moves = false;
            if (frames > 1)
                for (const int32_t page : layer.pages) moves |= Moves(page);
            const int frame_count = moves ? frames : 1;
            std::vector<Rgba> canvas;
            for (int v = 0; v < frame_count; ++v) canvas.push_back(Canvas(layer, v));
            const auto pick = [&](int frame, int64_t x, int64_t y) {
                const int64_t at = y * width + x;
                Need(at >= 0 && at < width * height, "Our scenery tables do not fit this copy of the game.");
                return canvas[size_t(frame)][size_t(at)];
            };
            std::vector<New> added(static_cast<size_t>(frame_count));
            for (const auto &[place, source] : from[letter])
                for (int frame = 0; frame < frame_count; ++frame) {
                    const uint32_t old = pick(frame, source.x, source.y);
                    const auto part = [&](int i) {
                        return std::clamp(int(old >> i * 8 & 255) + source.change[i], 1, 255);
                    };
                    added[size_t(frame)][place] = old ? Rgb(part(0), part(1), part(2)) : kClear;
                }
            // At a soft left end, the first pixels change over gradually to the map's own.
            if (soft.find(letter) != std::string::npos)
                for (int y = 0; y < height; ++y) {
                    int last = -1;
                    std::vector<int> columns;
                    for (int x = 0; x < 16; ++x) {
                        const auto pixel = added[0].find({x, y});
                        if (pixel != added[0].end() && pixel->second != kClear) {
                            columns.push_back(x);
                            last = x;
                        }
                    }
                    for (const int x : columns) {
                        const double weight = double(x + 1) / (last + 2);
                        bool similar = true;
                        for (int frame = 0; frame < frame_count && similar; ++frame) {
                            const auto pixel = added[size_t(frame)].find({x, y});
                            const uint32_t old = pick(frame, x, y);
                            similar = pixel != added[size_t(frame)].end() && pixel->second != kClear && old;
                            if (!similar) break;
                            int difference = 0;
                            for (int i = 0; i < 3; ++i)
                                difference += std::abs(int(old >> i * 8 & 255) - Part(pixel->second, i));
                            similar = difference < 150;
                        }
                        if (similar)
                            for (int frame = 0; frame < frame_count; ++frame) {
                                int64_t &pixel = added[size_t(frame)][{x, y}];
                                const uint32_t old = pick(frame, x, y);
                                const auto part = [&](int i) {
                                    return int(
                                        std::nearbyint((old >> i * 8 & 255) * weight + Part(pixel, i) * (1 - weight)));
                                };
                                pixel = Rgb(part(0), part(1), part(2));
                            }
                    }
                }
            // The objects to copy. A line has: layer, x, y, source x, source y, width, height, then "flip" (or
            // nothing), then "-" or a polygon (x,y ...).
            for (size_t at = 0; at < objects.size();) {
                const size_t end = std::min(objects.find('\n', at), objects.size());
                std::string line = objects.substr(at, end - at);
                at = end + 1;
                line = line.substr(0, line.find('#'));
                char object_layer;
                int to_x, to_y, from_x, from_y, object_width, object_height, used = 0;
                if (std::sscanf(line.c_str(), " %c %d %d %d %d %d %d%n", &object_layer, &to_x, &to_y, &from_x, &from_y,
                        &object_width, &object_height, &used) != 7 ||
                    object_layer != letter)
                    continue;
                const bool flip = line.find("flip") != std::string::npos;
                std::vector<std::pair<int, int>> polygon;
                const char *rest = line.c_str() + used;
                if (flip) rest = std::strstr(rest, "flip") + 4;
                for (int a, b, length = 0; std::sscanf(rest, " %d,%d%n", &a, &b, &length) == 2; rest += length)
                    polygon.push_back({a, b});
                for (int y = 0; y < object_height; ++y)
                    for (int x = 0; x < object_width; ++x) {
                        bool inside = polygon.empty();
                        for (size_t corner = 0; corner < polygon.size(); ++corner) {
                            const auto [x1, y1] = polygon[corner ? corner - 1 : polygon.size() - 1];
                            const auto [x2, y2] = polygon[corner];
                            if ((y2 > y + .5) != (y1 > y + .5) &&
                                x + .5 < (x2 - x1) * (y + .5 - y1) / double(y2 - y1) + x1)
                                inside = !inside;
                        }
                        if (!inside) continue;
                        for (int frame = 0; frame < frame_count; ++frame) {
                            const uint32_t old = pick(frame, from_x + (flip ? object_width - 1 - x : x), from_y + y);
                            if (old)
                                added[size_t(frame)][{to_x + x, to_y + y}] =
                                    Rgb(old & 255, old >> 8 & 255, old >> 16 & 255);
                        }
                    }
            }
            // Past the end of the map, keep any scenery from our tables. Fill the rest of the outer page
            // by reflecting the nearest strip. Use the same source positions for each animation frame.
            if (ultra && width >= 128 && layer.rows * frame_count <= 48) {
                for (int direction : {-1, 1}) {
                    const int start = direction > 0 ? int(width) : -1;
                    for (int y = 0; y < height; ++y) {
                        int edge = start;
                        while (std::abs(edge - start) < 128 && added[0].count({edge, y})) edge += direction;
                        const int left = 128 - std::abs(edge - start);
                        if (!left) continue;
                        const auto sample = [&](int frame, int x) -> int64_t {
                            if (x >= 0 && x < width) {
                                const uint32_t colour = pick(frame, x, y);
                                return colour ? int64_t(colour & 0xffffffu) : kClear;
                            }
                            const auto &made = added[size_t(frame)];
                            const auto found = made.find({x, y});
                            return found == made.end() ? kClear : found->second;
                        };
                        if (sample(0, edge - direction) == kClear && sample(0, edge - 2 * direction) == kClear)
                            continue;
                        for (int d = 0; d < left; ++d) {
                            const int x = edge + direction * d;
                            if (added[0].count({x, y})) continue;
                            for (int frame = 0; frame < frame_count; ++frame) {
                                const int64_t value = sample(frame, edge - direction * (1 + d));
                                if (value != kClear) added[size_t(frame)].emplace(std::pair{x, y}, value);
                            }
                        }
                    }
                }
            }
            std::set<std::pair<int, int>> where;
            for (const auto &pixel : added[0]) where.insert({Down(pixel.first.first), Down(pixel.first.second)});
            std::set<int> all_banks;
            for (const int32_t number : layer.pages)
                if (const Page page = At(number); page.px) all_banks.insert(page.bank);
            if (all_banks.empty()) continue;
            for (const auto &[column, row] : where) {
                const int64_t old = column >= 0 && column < layer.columns && row >= 0 && row < layer.rows
                    ? layer.pages[size_t(column * layer.rows + row)]
                    : -2;
                // In these maps the game draws a glow over this page number. The page keeps its number and gets a new
                // picture.
                const bool glow = animation_[4] == 1 && Moves(old);
                if (glow) {
                    size_t uses = 0;
                    for (const auto &other : layers_)
                        uses += size_t(std::count(other.second.pages.begin(), other.second.pages.end(), int32_t(old)));
                    if (uses != 1) continue;
                }
                // -2: nothing new at this pixel
                const auto want = [&](int frame, int x, int y) -> int64_t {
                    const auto found = added[size_t(frame)].find({column * 128 + x, row * 128 + y});
                    return found == added[size_t(frame)].end() ? -2 : found->second;
                };
                bool anything_new = old >= 0;
                for (int y = 0; y < 128 && !anything_new; ++y)
                    for (int x = 0; x < 128 && !anything_new; ++x) anything_new = want(0, x, y) >= 0;
                if (!anything_new) continue;
                cells.push_back(glow
                        ? Cell{255, 1, int(old), 0, int(pages.size())}
                        : Cell{uint8_t(letter - 'A'), uint8_t(frame_count), column, row, int(pages.size())});
                for (int frame = 0; frame < frame_count; ++frame) {
                    Page page;
                    if (old >= 0)
                        page = At(old +
                            (moves && Moves(old) && At(old + int64_t(frame) * animation_[3]).px
                                    ? int64_t(frame) * animation_[3]
                                    : 0));
                    std::vector<int64_t> wanted(16384);
                    for (int y = 0; y < 128; ++y)
                        for (int x = 0; x < 128; ++x) wanted[size_t(y * 128 + x)] = want(frame, x, y);
                    std::vector<int> banks(all_banks.begin(), all_banks.end());
                    if (page.px) banks = {page.bank};
                    int64_t best = -1;
                    std::pair<int, Bytes> best_page;
                    for (const int bank : banks) {
                        int transparent = -1;
                        for (int i = 255; i >= 0; --i)
                            if (Colour(bank, i)[3] < 128) transparent = i;
                        Bytes px =
                            page.px ? Bytes(page.px, page.px + 16384) : Bytes(16384, uint8_t(std::max(transparent, 0)));
                        int64_t difference = 0;
                        for (size_t i = 0; i < wanted.size(); ++i) {
                            if (wanted[i] == -2) continue;
                            if (wanted[i] == kClear) {
                                Need(transparent >= 0, "Our scenery tables do not fit this copy of the game.");
                                px[i] = uint8_t(transparent);
                                continue;
                            }
                            auto [match, is_new] = nearest.try_emplace({bank, wanted[i]}, INT32_MAX, 0);
                            if (is_new)
                                for (int index = 0; index < 256; ++index) {
                                    const uint8_t *colour = Colour(bank, index);
                                    if (colour[3] < 128) continue;
                                    const int red = colour[0] - Part(wanted[i], 0),
                                              green = colour[1] - Part(wanted[i], 1),
                                              blue = colour[2] - Part(wanted[i], 2),
                                              distance = red * red * 3 + green * green * 4 + blue * blue * 2;
                                    if (distance < match->second.first) match->second = {distance, index};
                                }
                            px[i] = uint8_t(match->second.second);
                            difference += match->second.first;
                        }
                        if (best < 0 || difference < best) {
                            best = difference;
                            best_page = {bank, std::move(px)};
                        }
                    }
                    pages.push_back(std::move(best_page));
                }
                // The lamps' light over a changed picture: the same light, with the new picture under it. It fades out
                // between the first two columns and is gone right of the third below the fourth line.
                int light[4];
                if (!glow || letter != 'A' ||
                    std::sscanf(lamps.c_str(), "%d %d %d %d", &light[0], &light[1], &light[2], &light[3]) != 4 ||
                    light[1] <= light[0])
                    continue;
                const Page under = At(old);
                for (int frame = 1; frame < 4 && under.px; ++frame) {
                    const int64_t number = old + int64_t(frame) * animation_[3];
                    const Page lit = At(number);
                    if (!lit.px) continue;
                    int transparent = 255;
                    for (int i = 255; i >= 0; --i)
                        if (Colour(lit.bank, i)[3] < 128) transparent = i;
                    Bytes px(lit.px, lit.px + 16384);
                    bool changed = false;
                    for (int y = 0; y < 128; ++y)
                        for (int x = 0; x < 128; ++x) {
                            const size_t i = size_t(y * 128 + x);
                            const int64_t fresh = want(0, x, y);
                            const int to_x = column * 128 + x, to_y = row * 128 + y, fade = light[1] - light[0];
                            const uint8_t *bright = Colour(lit.bank, lit.px[i]), *dark = Colour(under.bank, under.px[i]);
                            if (bright[3] < 128 || (fresh < 0 && to_x < light[0])) continue;
                            changed = true;
                            const int part = to_x >= light[2] && to_y >= light[3] ? 0 : std::clamp(light[1] - to_x, 0, fade);
                            if (part * 100 < fade * 15) {
                                px[i] = uint8_t(transparent);
                                continue;
                            }
                            int wanted[3], nearest_index = 0, least = INT32_MAX;
                            for (int c = 0; c < 3; ++c) {
                                const int from_colour = fresh >= 0 ? Part(fresh, c) : dark[c],
                                          twice = 2 * (bright[c] - dark[c]) * part + fade;
                                wanted[c] = std::clamp(from_colour +
                                        (twice >= 0 ? twice / (2 * fade) : -((2 * fade - 1 - twice) / (2 * fade))), 1, 255);
                            }
                            for (int index = 0; index < 256; ++index) {
                                const uint8_t *colour = Colour(lit.bank, index);
                                if (colour[3] < 128) continue;
                                const int red = colour[0] - wanted[0], green = colour[1] - wanted[1], blue = colour[2] - wanted[2],
                                          distance = red * red * 3 + green * green * 4 + blue * blue * 2;
                                if (distance < least) least = distance, nearest_index = index;
                            }
                            px[i] = uint8_t(nearest_index);
                        }
                    if (!changed) continue;
                    cells.push_back({255, 1, int(number), 0, int(pages.size())});
                    pages.push_back({lit.bank, std::move(px)});
                }
            }
        }
        // Leave room for the original map. If the extra page will not fit, keep the regular margins.
        if (ultra && pages.size() > 280) return Pack(std::move(tables));
        Need(pages.size() <= 1024 - 720, "Too much scenery for one map.");
        Bytes out{'X', 'X', 'W', 'D'};
        const auto put = [&](int value) {
            out.push_back(uint8_t(value));
            out.push_back(uint8_t(value >> 8));
        };
        put(int(cells.size()));
        put(int(pages.size()));
        for (const Cell &cell : cells) {
            out.push_back(cell.layer);
            out.push_back(cell.frames);
            put(cell.column);
            put(cell.row);
            put(cell.page);
        }
        for (const auto &[bank, px] : pages) {
            out.push_back(uint8_t(bank));
            out.insert(out.end(), 3, 0);
            out.insert(out.end(), px.begin(), px.end());
        }
        return out;
    }
};

// Makes the scenery of all maps. game: the folder with default.xex. tables: our .map, .obj, .soft and .glow files. out: the
// folder wide/ or uw21/.
inline int Scenery(const fs::path &game, const fs::path &tables, const fs::path &out, const Progress &progress = {},
    bool ultra = false) {
    std::map<std::string, std::vector<fs::path>> by_map;
    for (const auto &entry : fs::directory_iterator(tables)) {
        const std::string name = entry.path().filename().string(), extension = entry.path().extension().string();
        if (name.size() > 7 &&
            std::all_of(
                name.begin(), name.begin() + 4, [](unsigned char letter) { return letter >= '0' && letter <= '9'; }) &&
            (extension == ".map" || extension == ".obj" || extension == ".soft" || extension == ".glow"))
            by_map[name.substr(0, 4)].push_back(entry.path());
    }
    Need(!by_map.empty(), "Our scenery tables are missing.");
    const Archive archive(game / "media" / "__gmdat.xzp");
    if (ultra)
        for (const auto &name : archive.Maps()) by_map.try_emplace(name);
    fs::create_directories(out);
    int done = 0;
    for (const auto &[name, files] : by_map) {
        Need(!progress || progress(done * 100 / int(by_map.size())), "Cancelled.");
        std::vector<Map::Table> map_tables;
        for (const fs::path &file : files) map_tables.push_back({file.filename().string(), ReadAll(file)});
        WriteAll(out / (name + ".bin"), Map(archive, name).Pack(std::move(map_tables), ultra));
        ++done;
    }
    if (progress) progress(100);
    return done;
}

// The game's own save, in the player's folder. The launcher only reads the last mission from it (slug/xxgame.h).
constexpr const char *kOptionsFile = "B13EBABEBABEBABE/58410972/00000001/MetalSlugXX.sav/ML_XBLA_Options";
} // namespace xxcopy
