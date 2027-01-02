// SPDX-License-Identifier: GPL-3.0-only
// The scenery of scenes no map is found for: up to three rings of strips, each followed by its own movement and kept as
// it leaves the picture. Also which pixels are objects' (overlay).
#pragma once
#include "../edge.h"
#include "../select.h"

// Diagnostic/display state only. Kept out of the emulated machine and its saves.
namespace ms3edge {
constexpr int B=128, W=320+2*B, H=224;
struct Ring {
    // A complete set of 32 consecutive sprite strips repeats every 512 pixels.
    // Track how many different slots support each origin, not how many pixels.
    unsigned votes[512]{};
    int world = 0, vertical = 0, phaseY = 0;
    unsigned verticalVotes[16]{};
    int phase=-1, lo=0, hi=319;
    bool live=false;
    uint32_t index[H][W]{};
    uint32_t tail[H][B+32]{};
    uint32_t head[H][B+32]{};
    int saved=0,ahead=0;
    // What widen() last took for each side and 8-row band of the art: the distance, the rows' offset, and how much
    // of the join was solid against clear then. Kept while the ring is followed: see widen().
    struct Pick { int shift=0,dy=0,row=0,odd=0; } pick[2][64];
    int tall=0,tallOdd=0;
    void forget(){for(auto& side:pick)for(auto& p:side)p=Pick{};tall=0;}
    void step();
};
struct Streams {
    Ring ring[3];
    uint16_t plane[3][512]{};
    uint16_t fore[512]{};
    uint16_t debris[512]{};
    bool overlay[H][W]{};
    // Scrolling caches keep palette indices, never the previous frame's RGB.
    // Sample the palette and the shadow table once per live scanline.
    std::vector<uint16_t> palette;
    const uint32_t *lut[H]{};
    const uint16_t *pens60[H]{}, *from60 = nullptr;
    uint64_t at60 = 0;

    void map(int row, const uint16_t *pal, const uint32_t *table) {
        if (palette.empty()) palette.resize(H * 4096);
        if (row && pal == from60 && at60 == palettes60)
            pens60[row] = pens60[row - 1];
        else {
            std::copy_n(pal, 4096, palette.data() + row * 4096);
            pens60[row] = palette.data() + row * 4096;
            from60 = pal;
            at60 = palettes60;
        }
        lut[row] = table;
    }

    uint32_t shade(int y, uint32_t index) const {
        return index && index < 4096 && lut[y] ? lut[y][pens60[y][index]] : 0;
    }
    bool active=false;
    void open(bool first){
        if (first)
            for (auto &r : ring) {
                std::fill_n(r.votes, 512, 0u);
                std::fill_n(r.verticalVotes, 16, 0u);
            }
        for(auto& a:plane)std::fill_n(a,512,0);
        std::fill_n(fore,512,0);
        std::fill_n(debris,512,0);
    }

    int extra = -1;

    void choose(const uint16_t *v) {
        int pick = -1, best = 17;
        for (int base : margin::game.farRings) {
            unsigned char count[512] = {};
            for (int j = 0; j < 32; j++) {
                int n = j + base;
                int ctl = v[0x8200 + n] & 127;
                if (ctl < 2 || ctl > 33 || (v[0x8000 + n] & 4095) != 4095) continue;
                int sx = v[0x8400 + n] >> 7;
                if (sx > 335 && sx < 496) continue;
                int hits = ++count[(sx - 16 * j) & 511];
                if (hits > best || (hits == best && hits >= 18 && base == extra)) {
                    pick = base;
                    best = hits;
                }
            }
        }
        if (pick != extra) ring[2].phase = -1;
        extra = pick;
    }

    int layer(int n) const {
        if (extra >= 0 && n >= extra && n < extra + 32) return 2;
        constexpr const auto &ring = margin::game.ring;
        if (n >= ring[0] && n < ring[0] + 32) return 0;
        if ((n >= ring[1] && n < ring[1] + 32) || (n >= ring[2] && n < ring[2] + 32)) return 1;
        return -1;
    }

    int mark(int n, int x, int zoom, int y) {
        int side=layer(n);
        if(side>=0&&zoom==15){
            int i = side == 2 ? n - extra
                              : n -
                    (n >= margin::game.ring[2] ? margin::game.ring[2]
                            : side             ? margin::game.ring[1]
                                               : margin::game.ring[0]);
            ring[side].votes[(x-16*i)&511]|=1u<<i;
            ring[side].verticalVotes[y & 15] |= 1u << i;
        }
        return side;
    }
    void dot(int side,int x,uint16_t color) {
        x&=511;
        if(side>=0)plane[side][x]=color;
        // Loose objects that may be part of the near layer (Mission 1's beach): Scene::props says which.
        if (side < 0 && (color >> 4) == margin::game.propPalette) debris[x] = color;
        fore[x]=(side<0);
    }
    void finish();
};
static thread_local Streams streams;
static void publish(Streams&);
static int right(Ring&,int,int);
}
