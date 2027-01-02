// SPDX-License-Identifier: GPL-3.0-only
// MS3 Extended: the How to Play screen's sides (display only).
// Its backdrop (twenty strips from slot 289, seen rows 17-30) is METALSLUG3 over and over: lines 24
// pixels apart, 256 before a line repeats, alternate lines half of that along. A letter has the same colours anywhere;
// the ground between letters darkens towards the window. So the margins take the letters' shapes from the two whole
// lines under the window, and every colour from the picture's own edge on the same line.
#pragma once
#include <cstdint>

namespace howto {
constexpr int kM = 108;
inline thread_local bool on = false;
inline thread_local uint64_t built = 0;        // The strips the margins were made from
inline thread_local uint8_t pens[224][2 * kM]; // left margin, then right margin; palette 0x10
inline thread_local uint32_t rgb[224][2 * kM];
// The dark area behind the window stops 18 pixels from the picture's edges (rows 8 to 213). In a wide picture it stops
// 18 from the wide picture's edges, so the margins have both shades and the picture's own outer 18 columns become dark.
constexpr int kLit = 18;
inline thread_local uint8_t deep[2 * kM + 2 * kLit][224]; // Each of those pixels as it is inside the dark area
inline thread_local uint8_t rim[224][2 * kLit];           // The picture's own outer columns: 0..17, then 302..319
inline thread_local uint32_t dark[224][2 * kM], lit[224][2 * kLit], dim[224][2 * kLit];

inline bool shaded(int y) { return y >= 8 && y < 214; }

inline int slot(int x) { return x < 0 ? x + kM : kM + x - 320; }

// ink(tile, x, y): a tile's colour number. Once a frame, before the first line.
template <class Ink> void prepare(const uint16_t *v, Ink ink) {
    on = v[0x8200 + 289] == 0x8021 && v[0x8200 + 308] == 0x8021 && (v[0x8400 + 289] >> 7) == 0 &&
        (v[0x8400 + 308] >> 7) == 304 && v[289 * 64 + 32] == 0x544b && v[289 * 64 + 33] == 0x1070 &&
        v[308 * 64 + 62] == 0x54b3 && v[308 * 64 + 63] == 0x1070;
    if (!on) return;
    // The game puts the strips up over several frames, ends first: follow what they hold.
    uint64_t key = 14695981039346656037ull;
    for (int n = 289; n < 309; n++)
        for (int i = 32; i < 64; i++) key = (key ^ v[n * 64 + i]) * 1099511628211ull;
    if (key == built) return;
    built = key;
    static thread_local uint8_t art[224][320];
    for (int y = 0; y < 224; y++)
        for (int x = 0; x < 320; x++) {
            const int a = 64 * (289 + (x >> 4)) + 2 * (17 + (y >> 4));
            const unsigned attr = v[a + 1], tile = v[a] | (attr & 0xF0) << 12;
            art[y][x] = uint8_t(ink(tile, (x & 15) ^ (attr & 1 ? 15 : 0), (y & 15) ^ (attr & 2 ? 15 : 0)));
        }
    auto lettered = [&](int x, int y) {
        const int q = (y - 161 + 480) % 48, p = q % 24;
        int u = (x + 512 + (q >= 24 ? 128 : 0)) & 255, r = 161 + p;
        if (p >= 22) return false; // between two lines
        // The window's frame covers the upper line's top
        if (p < 4) {
            u = (u + 128) & 255;
            r = 185 + p;
        }
        return art[r][u < 24 ? u + 256 : u] < 8;
    };
    for (int y = 0; y < 224; y++)
        for (int j = 0; j < 2 * kM; j++) {
            const int x = j < kM ? j - kM : 320 + j - kM;
            const bool letter = lettered(x, y);
            int pen = -1;
            // Its own edge first, then the other; the dither's phase kept as far as it can be
            for (int far = 0; far < 2 && pen < 0; far++)
                for (int step = 4; step && pen < 0; step >>= 1)
                    for (int d = 0; d < 16; d++) {
                        const int e = (x < 0) != (far != 0) ? d : 319 - d;
                        if (((e - x) & (step - 1)) == 0 && lettered(e, y) == letter) {
                            pen = art[y][e];
                            break;
                        }
                    }
            pens[y][j] = uint8_t(pen < 0 ? art[y][x < 0 ? 0 : 319] : pen);
        }
    // A line repeats after 256 pixels, so the outer columns are there twice: once lit, once dark.
    // Letters and the ground between them darken differently.
    unsigned seen[2][16][16] = {};
    for (int y = 0; y < 224; y++)
        for (int x = 0; x < kLit; x++) {
            if (y >= 162 && y < 214) { // behind the window there is no wall
                seen[lettered(x, y)][art[y][x] & 15][art[y][x + 256] & 15]++;
                seen[lettered(319 - x, y)][art[y][319 - x] & 15][art[y][63 - x] & 15]++;
            }
            rim[y][x] = art[y][x];
            rim[y][kLit + x] = art[y][320 - kLit + x];
        }
    uint8_t to[2][16];
    for (int l = 0; l < 2; l++)
        for (int i = 0; i < 16; i++) {
            int best = -1;
            for (int k = 1; k < 16; k++)
                if (seen[l][i][k] && (best < 0 || seen[l][i][k] > seen[l][i][best])) best = k;
            to[l][i] = uint8_t(best < 0 ? i : best);
        }
    for (int y = 0; y < 224; y++) {
        for (int j = 0; j < 2 * kM; j++) deep[j][y] = to[lettered(j < kM ? j - kM : 320 + j - kM, y)][pens[y][j] & 15];
        for (int x = 0; x < 2 * kLit; x++)
            deep[2 * kM + x][y] = to[lettered(x < kLit ? x : 320 - 2 * kLit + x, y)][rim[y][x] & 15];
    }
}
} // namespace howto
