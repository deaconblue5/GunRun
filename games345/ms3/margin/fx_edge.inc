// Display-only continuation. Match two adjacent strips in the current picture;
// never borrow animation from an earlier frame or consume a hardware slot.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace fxedge {
struct Strip {
    int x, y, rows;
    const uint16_t *words;

    bool same(const Strip &strip) const {
        return rows && rows == strip.rows && !std::memcmp(words, strip.words, 4 * rows);
    }
};

// lines: which of the first 32 are drawn; made: 48 columns of its own pixels instead of tiles; own: its own colours;
// soft: it is fading, so much of 255 is left
struct Extra {
    int x, y, rows, priority;
    uint16_t words[64];
    uint32_t lines = ~0u;
    const uint8_t *made = nullptr;
    const uint32_t *own = nullptr;
    uint8_t soft = 0;
};

// Right then left, including the eight masked pixels on either side.
constexpr int sideSlots = 108 + 8;
constexpr int slots = sideSlots * 2;
inline int outside() { return ms3edge::width() == 536 ? 108 : 40; }
inline int slot(int x) {
    if (x >= 312 && x < 320 + outside()) return x - 312;
    return x >= -outside() && x < 8 ? sideSlots + x + outside() : -1;
}

inline thread_local int owner[2][slots];
inline thread_local Extra extra[96];
inline thread_local int count;
inline thread_local uint32_t rgb[224][slots];
inline thread_local int pri[224][slots], live[224][slots];
// A fading pixel (0: solid), and what lies under it
inline thread_local uint8_t soft[224][slots];
inline thread_local uint32_t under[224][slots];
inline thread_local int underPri[224][slots];
// ridge(): the closing piece's place in the picture before, and the sand's
inline thread_local int duneLast = 1 << 20, duneSand = 0;
inline thread_local Extra pre[96];
inline thread_local int npre;

// Static multi-strip object anchored to a measured scenery layer. Require a
// current matching strip whenever any part intersects the original picture.
// Once fully outside, the verified world position carries it out of the margin.
template <class Word>
inline void fixed(const uint16_t *v, Word word, uint32_t address, int x, int y, int attr, int first, int end) {
    // -216: the dunes' closing piece is eleven columns
    if (x < -216 || x >= 360 || first < 1 || end > 381 || first >= end) return;
    const int groups = word(address) >> 8;
    if (groups < 1 || groups > 8) return;
    Extra parts[12]{};
    int size = 0, priority = first, visible = 0, shift = 0;
    address += 2;
    for (int g = 0; g < groups; g++) {
        const int dx = int16_t(word(address)), dy = int16_t(word(address + 2));
        const int dims = word(address + 4), cols = dims >> 8, rows = dims & 255;
        if (!cols || !rows || rows > 8 || size + cols > 12) return;
        address += 6;
        for (int c = 0; c < cols; c++) {
            auto &part = parts[size++];
            part.x = x + dx + 16 * c;
            part.y = (y - dy) & 511;
            part.rows = rows;
            for (int k = 0; k < rows; k++, address += 2) {
                part.words[2 * k] = word(address);
                part.words[2 * k + 1] = attr;
            }
            if (part.x + 16 <= 8 || part.x >= 312) continue;
            // The foreground can shake ahead of its map. Resolve a common
            // vertical offset from the live object, not a previous picture.
            int found = 0, best = 17;
            for (int n = first; n < end; n++) {
                if ((v[0x8200 + n] & 127) != rows || (v[0x8000 + n] & 4095) != 4095) continue;
                if ((v[0x8400 + n] >> 7) != (part.x & 511)) continue;
                const int delta = ((256 - (v[0x8200 + n] >> 7) - part.y) & 511) - 256;
                if (std::abs(delta) > 16 || (visible && delta != shift) || std::abs(delta) > best) continue;
                if (std::memcmp(v + 64 * n, part.words, 4 * rows)) continue;
                found = n;
                best = std::abs(delta);
                shift = delta;
            }
            if (!found) return;
            priority = std::max(priority, found);
            visible++;
        }
    }
    if (count + size - visible > 96) return;
    for (int i = 0; i < size; i++) {
        auto &part = parts[i];
        if (part.x + 16 <= -40 || part.x >= 360 || (part.x + 16 > 8 && part.x < 312)) continue;
        part.priority = priority;
        part.y = (part.y + shift) & 511;
        extra[count++] = part;
    }
}

// The M4 foreground is a separate row of sprite groups, moving faster than
// the sand. Find its phase from unique live columns, not the camera word.
template <class Word> inline void ridge(const uint16_t *v, Word word, int sandX, bool loop = false) {
    constexpr uint32_t group[] = {
        0x2a2172, 0x2a218a, 0x2a21ae, 0x2a21da, 0x2a2206, 0x2a222a, 0x2a2242, 0x2a2262, 0x2a2282};
    constexpr int heads[] = {0xfa81, 0xfa89, 0xfa90, 0xfa98, 0xfaa7, 0xfab1, 0xfab9, 0xfac0, 0xfaca};
    int phase = 0, best = 0;
    for (int n = 137; n < 381; n++) {
        if (v[64 * n + 1] != 0x1730 || !(v[0x8200 + n] & 63)) continue;
        for (int k = 0; k < 8; k++)
            if (v[64 * n] == heads[k]) {
                const int origin = ((v[0x8400 + n] >> 7) - 64 * k + 256) & 511;
                int hits = 0;
                for (int m = 137; m < 381; m++) {
                    if (v[64 * m + 1] != 0x1730 || !(v[0x8200 + m] & 63)) continue;
                    const int u = ((v[0x8400 + m] >> 7) + 256 - origin) & 511;
                    if (!(u & 63) && v[64 * m] == heads[u / 64]) hits++;
                }
                if (hits > best) {
                    best = hits;
                    phase = origin - 256;
                }
            }
    }
    // The closing piece, once all of it is past the right edge: at the end of the row it is all there is left, so
    // the place is taken from its own columns, and for the last steps, all in the strip, from the sand's.
    int &last = duneLast, &lastSand = duneSand;
    int tail = 1 << 20, votes = 0;
    if (!(word(group[8]) >> 8 < 1 || word(group[8]) >> 8 > 8)) {
        int tile[12], at[12], size = 0;
        uint32_t a = group[8] + 2;
        for (int g = word(group[8]) >> 8; g > 0 && size < 12; g--) {
            const int dx = int16_t(word(a)), dims = word(a + 4);
            a += 6;
            for (int c = 0; c < dims >> 8; c++, a += 2 * (dims & 255))
                if (size < 12) tile[size] = word(a), at[size++] = dx + 16 * c;
        }
        auto place = [&](int n, int c) { return (((v[0x8400 + n] >> 7) - at[c] + 216) & 511) - 216; };
        for (int n = 137; n < 381; n++) {
            if (v[64 * n + 1] != 0x1730 || !(v[0x8200 + n] & 63)) continue;
            for (int c = 0; c < size; c++)
                if (v[64 * n] == tile[c]) {
                    const int x = place(n, c);
                    int hits = 0;
                    for (int m = 137; m < 381; m++) {
                        if (v[64 * m + 1] != 0x1730 || !(v[0x8200 + m] & 63)) continue;
                        for (int d = 0; d < size; d++)
                            if (v[64 * m] == tile[d] && place(m, d) == x) {
                                hits++;
                                break;
                            }
                    }
                    if (hits > votes) {
                        votes = hits;
                        tail = x;
                    }
                }
        }
        if (votes < 2 && tail + 176 > 40) votes = 0;
    }
    if (votes && tail < 136) {
        last = tail;
        lastSand = sandX;
    } else if (!best && last <= -120 && std::abs(sandX - lastSand) < 40) {
        tail = last + 5 * (sandX - lastSand) / 3;
        votes = 1;
    } else {
        last = 1 << 20;
        votes = 0;
    }
    if (best < 3 && !votes) return;
    // The final repeat ends in an eleven-column taper rather than wrapping
    // to group zero. Use the sand position only to distinguish the repeats.
    // Past the stretch the sand is measured for (loop) the row just goes round every 512 pixels, until the
    // game shows its taper: nothing is added beyond that one.
    const int estimate = 128 + 5 * sandX / 3;
    int taper = 1 << 20;
    if (votes)
        phase = tail - 512;
    else if (loop) {
        phase = ((phase + 88) & 511) - 88;
        for (int n = 137; n < 381; n++)
            if (v[64 * n + 1] == 0x1730 && (v[0x8200 + n] & 63) && v[64 * n] == 0xfaca)
                taper = ((v[0x8400 + n] >> 7) + 256 & 511) - 256;
    } else
        phase = estimate + ((phase - estimate + 256) & 511) - 256;
    for (int i = -8; i <= 8; i++) {
        const int x = phase + 64 * i, k = i < 0 ? i + 8 : i;
        if (x <= (k == 8 ? -216 : -120) || x >= 360 || x >= taper || (x >= 8 && x + (k == 8 ? 176 : 64) <= 312))
            continue;
        fixed(v, word, group[k], x, 256, 0x1730, 137, 381);
    }
}

template <int First, int End, int Palette> inline void begin(const uint16_t *v) {
    static_assert(First > 0 && First < End && End <= 381 && Palette >= 0 && Palette < 256);
    count = 0;
    Strip s[End + 1]{};
    for (int n = First; n < End; n++) {
        const int t = v[0x8200 + n], h = t & 63, x = v[0x8400 + n] >> 7;
        if ((t & 64) || !h || h > 8 || x >= 312 || (v[0x8000 + n] & 4095) != 4095) continue;
        const auto *data = v + 64 * n;
        bool valid = true, ink = false;
        for (int j = 0; j < h; j++) {
            valid &= (data[2 * j + 1] & 0xff0c) == (Palette << 8);
            ink |= data[2 * j] != 0;
        }
        if (valid && ink) s[n] = {x, (-(t >> 7)) & 511, h, data};
    }
    for (int n = First; n < End; n++) {
        const auto &edge = s[n];
        if (edge.x < 296) continue;
        for (int step : {-1, 1}) {
            const auto &left = s[n - step];
            if (!left.rows || left.x + 16 != edge.x) continue;
            // Require agreement on the entire visible continuation, including
            // its length. Two copies can share a first strip but diverge later.
            int match = 0, length = 0;
            for (int m = First; m < End; m++) {
                const auto &mid = s[m];
                if (mid.x + 32 >= edge.x || !edge.same(mid) || !left.same(s[m - step])) continue;
                if (s[m - step].x + 16 != mid.x || ((s[m - step].y - mid.y - left.y + edge.y) & 511)) continue;
                int len = 0;
                for (int j = 1; j <= 3 && edge.x + 16 * j < 360; j++) {
                    const int id = m + j * step;
                    if (id < First || id >= End) break;
                    const auto &next = s[id];
                    if (!next.rows || next.x != mid.x + 16 * j || std::abs(((next.y - mid.y + 256) & 511) - 256) > 32)
                        break;
                    if (match && j <= length) {
                        const auto &prior = s[match + j * step];
                        if (!next.same(prior) || ((next.y - mid.y - prior.y + s[match].y) & 511)) {
                            len = -1;
                            break;
                        }
                    }
                    len = j;
                }
                if (!len || (match && len != length)) {
                    match = 0;
                    break;
                }
                match = m;
                length = len;
            }
            if (!match || count + length > 96) continue;
            for (int j = 1; j <= length; j++) {
                int id = match + j * step, x = edge.x + 16 * j;
                const auto &next = s[id];
                int dy = ((next.y - s[match].y + 256) & 511) - 256;
                auto &e = extra[count++];
                e.x = x;
                e.y = (edge.y + dy) & 511;
                e.rows = next.rows;
                e.priority = n;
                std::copy_n(next.words, 2 * e.rows, e.words);
            }
        }
    }
}

template <class Pixel, class Colour>
inline void line(int row, int scan, const uint8_t *sprites, uint32_t tiles, Pixel pixel, Colour colour) {
    std::copy_n(owner[scan & 1], slots, live[row]);
    std::fill_n(rgb[row], slots, 0u);
    std::fill_n(pri[row], slots, 0);
    std::fill_n(soft[row], slots, uint8_t(0));
    if (!count && !npre) return;
    if (!sprites) return;
    for (int i = 0; i < count + npre; i++) {
        const auto &e = i < count ? extra[i] : pre[i - count];
        int y = (scan - e.y) & 511;
        if (y >= 16 * e.rows || (y < 32 && !(e.lines >> y & 1))) continue;
        const auto *cell = e.words + 2 * (y >> 4);
        int attr = cell[1];
        uint32_t tile = cell[0] | ((attr & 0xf0) << 12);
        if (tile >= tiles) continue;
        for (int x = 0; x < (e.made ? 48 : 16) && e.x + x < 320 + outside(); x++) {
            const int j = slot(e.x + x);
            if (j < 0) continue;
            const int ink = e.made
                ? e.made[48 * y + x]
                : pixel(sprites + 128 * tile, (attr & 1) ? 15 - x : x, (y & 15) ^ ((attr & 2) ? 15 : 0));
            if (ink && owner[scan & 1][j] < e.priority && pri[row][j] <= e.priority) {
                if (e.soft && !soft[row][j]) under[row][j] = rgb[row][j], underPri[row][j] = pri[row][j];
                soft[row][j] = e.soft;
                pri[row][j] = e.priority;
                rgb[row][j] = (e.own ? e.own[ink] : colour(((attr >> 8) << 4) + ink, e.x + x)) | 0xff000000u;
            }
        }
    }
}
} // namespace fxedge