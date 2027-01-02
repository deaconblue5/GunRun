// 60fps: a picture halfway between two of the game's is drawn with video.c's own code. Here is what must outlive
// putting video.c's variables back (fps60.c).
#ifndef FPS60_H
#define FPS60_H
#include <stdint.h>
#include "../../shared/slug_screen.h"
extern int on60, in60;   // on60: switched on. in60: a halfway picture is being drawn now.
extern uint16_t *vram60; // The video memory video.c draws from
extern uint8_t *ram60;   // The work memory of a halfway picture
// On Linux video.c's variables are a section of their own (tools/linux.py), and the linker names its two ends.
#ifdef __linux__
#define first60 __start_slugv6
#define last60 __stop_slugv6
#endif
// On a Mac too (tools/mac.py), and there the names of the ends are said so.
#ifdef __APPLE__
extern char first60[] __asm("section$start$__DATA$slugv6"), last60[] __asm("section$end$__DATA$slugv6");
#define STAYS60 __attribute__((section("__DATA,p60")))
#else
extern char first60[], last60[]; // The two ends of video.c's variables
#define STAYS60 __attribute__((section(".p60"))) // A variable of video.c's that is not one of them
#endif

// Every change of the video memory, in order: a picture is drawn again with its changes at the same lines.
typedef struct {
    int64_t clock;
    uint32_t prev;
    uint16_t at, was, now;
    uint8_t slow, same, nth;
} write60;

#define LOG60 65536
#define LINES60 60
extern write60 *log60;
// The newest entry, and the last change of each word of the fast memory and the text map.
extern uint32_t n60, head60[0xb00];
void wrote60(unsigned index, uint16_t was, uint16_t now, int64_t clock);

// One drawing of one object: where the game puts it.
typedef struct {
    uint16_t obj, kind;
    short x, y, order;
    short dx, dy;
    uint8_t known;
} call60;

// One column of an object.
typedef struct {
    uint16_t obj;
    short x, y, call;
    uint32_t sig;
} piece60;

typedef struct {
    piece60 piece[600], piece0[600];
    int pieces, pieces0;
    call60 call[512];
    // The picture before.
    int calls;
    uint16_t was[0x8800], wram0[4][64]; // Its video memory and its layers
    uint32_t mark0[2], line0[224];      // Its changes while it was shown
    int seen;
    char why[200];
    uint32_t mark[224][2], start, head[0xb00];
    uint16_t vram[0x8800], draw[0x10000];
    uint8_t ram[0x10000], wram[0x10000];
    uint32_t now[0xb00], pos;
    char *state, *after;
    long size;
    uint32_t out[SLUG_ULTRA_WIDTH * 224], prev[SLUG_ULTRA_WIDTH * 224];
    // out: the halfway picture. have: it is good.
    int have;
    int held, half, at, still, wide;
    int64_t clock;
    uint8_t listed[512], nth[2][512];
    double ms, worst, part[4];
    long starts;
    long pictures;
    // What else changes while a picture is drawn: work memory where the sides are fitted again, colours, and the lists
    // of the sides.
    int line; // Being drawn now, by the game

    struct {
        short line;
        uint8_t *ram;
    } rams[24];

    int nrams;

    struct {
        short line;
        char *lists;
    } snaps[LINES60];

    int nsnaps;
    short key[224][2]; // The word at 0x106656, and the bank, shadow and text font

    struct {
        uint16_t at;
        uint32_t now;
    } pal[8192];

    int pals, palmark[224], over;
    double near60;
    long tries, past;
    int camera[4][2];  // Halfway: taken off the layers' places in work memory
    uint32_t scene[6]; // The picture before: the maps, the mission and the part
    double due, est, left;
    // The clock: when the next picture is to be shown, and what one more costs.
    long late, skipped;
} keep60;

extern keep60 k60;
double clock60(void);
// Nothing before this moment counts: a state was loaded, the board was reset, or 60fps was switched on.
void new60(void);
void begin60(void); // A picture has been shown and the next one begins
void set60(int on); // The switch, from the next picture on
int get60(void);    // The switch as it stands
void skip60(void);  // No halfway picture for the next one (fast forward)
// The picture to show now: one later than the game's, or a halfway one.
const uint32_t *show60(const uint32_t *real, int size);
#endif
