#include "ng_internal.h"
#include "fps60.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define S(n) __attribute__((section(n), aligned(16)))
S(".v6$a") char first60[16] = {1};
S(".v6$z") char last60[16] = {1};
#endif
int on60, in60;
uint16_t *vram60 = lspc_vram;
uint8_t *ram60;
keep60 k60;
#ifdef _WIN32
double clock60(void) {
    static LARGE_INTEGER f;
    LARGE_INTEGER t;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return 1000.0 * t.QuadPart / f.QuadPart;
}
#else
double clock60(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return 1000.0 * t.tv_sec + t.tv_nsec / 1e6;
}

static void sleep60(double ms) {
    struct timespec t = {(time_t)(ms / 1000), 0};
    t.tv_nsec = (long)((ms - 1000.0 * t.tv_sec) * 1e6);
    nanosleep(&t, NULL);
}
#endif
write60 *log60;
uint32_t n60, head60[0xb00];

void wrote60(unsigned index, uint16_t was, uint16_t now, int64_t clock) {
    if (!log60) log60 = calloc(LOG60, sizeof *log60);
    write60 *w = &log60[++n60 % LOG60];
    int h = index >= 0x7000 && index < 0x7500 ? (int)(0x600 + index - 0x7000)
        : index >= 0x8000 && index < 0x8600   ? (int)(index - 0x8000)
                                              : -1;
    w->at = index;
    w->was = was;
    w->now = now;
    w->clock = clock;
    w->slow = h < 0;
    w->same = was == now;
    w->prev = 0;
    if (h >= 0 && was != now) {
        w->prev = head60[h];
        head60[h] = n60;
    }
}

static uint32_t late[2][SLUG_ULTRA_WIDTH * 224];
// The last two of the game's own.
static int at, full;
static int want = -1;

void new60(void) {
    k60.seen = k60.have = k60.still = 0;
    full = 0;
    memset(head60, 0, sizeof head60);
}

void set60(int on) { want = on ? 2 : 0; }

// The menu's 60fps row uses these two to ask for the switch and to set it.
#ifdef SLUG_SWITCH60
extern void (*slug_fps60)(int);

__attribute__((constructor)) static void here60(void) {
    if (!getenv("FPS60")) slug_fps60 = set60;
}
#endif
int get60(void) { return (want >= 0 ? want : on60) == 2; }

// While the game is stopped or goes on one frame at a time: show the newest picture, never a halfway one.
void stand60(void) {
    k60.left = 0;
    full = 0;
}

// No halfway picture for the next one (fast forward).
void skip60(void) { k60.left = 0; }

#define PERIOD60 (1000.0 / 59.185606)
static double frame60, out60, hold60, most60[2];
static int idle60, of60;
#define KEEP60 4.0 // Milliseconds kept free before a picture is due, because showing it takes time too

static int env(const char *n, int v) {
    const char *e = getenv(n);
    return e ? atoi(e) : v;
}

void begin60(void) {
    static int pace = -1, test, n;
    static const char *flip;
    if (pace < 0) {
        pace = env("FPS60_PACE", 0);
        test = env("FPS60_NOGUARD", 0);
        flip = getenv("FPS60_FLIP");
#ifdef _WIN32
        if (pace) {
            HMODULE m = LoadLibraryA("winmm.dll");
            if (m) ((UINT(WINAPI *)(UINT))(void *)GetProcAddress(m, "timeBeginPeriod"))(1);
        }
#endif
    } // Sleeps to the millisecond, because SDL sets the system timer to that
    n++;
    // For tests: the pictures at which the switch is turned.
    if (flip && *flip && n == atoi(flip)) {
        set60(on60 != 2);
        flip = strchr(flip, ',');
        if (flip) flip++;
    }
    if (want >= 0 && want != on60) {
        on60 = want;
        new60();
    }
    want = -1;
    if (!on60 && !pace) return;
    // The window's own time table: pictures one period apart. It begins anew after a longer stop.
    double now = clock60();
    // Runs without a window keep the same time.
    if (pace) {
        static long pictures, behind;
        static double worst, sum;
        double off = now - k60.due;
        if (pictures++ > 30) {
            if (off > 1) behind++;
            if (off > worst) worst = off;
        }
        {
            static double from, most, all;
            static long k;
            double busy = now - from;
            if (from > 0) {
                all += busy;
                k++;
                if (busy > most) most = busy;
            }
            if (off < 0) {
#ifdef _WIN32
                Sleep((DWORD)-off);
#else
                sleep60(-off);
#endif
                while (clock60() < k60.due);
            }
            from = clock60();
            if (pictures % 300 == 0)
                fprintf(stderr, "[pace] work for a picture %.1f ms, longest %.1f\n", all / (k ? k : 1), most);
        }
        if (pictures % 300 == 0)
            fprintf(stderr,
                "[pace] %ld pictures, %ld shown over 1 ms late, worst %.1f ms; halfway made %ld, dropped as late %ld, "
                "not begun %ld; of %ld redraws %ld ended after the picture's time, the last one %.1f ms before it\n",
                pictures, behind, worst, k60.pictures, k60.late, k60.skipped, k60.tries, k60.past, k60.near60);
        now = clock60();
        (void)sum;
    }
    // The window wakes a little early or late. The table follows its early edge, so it runs evenly.
    {
        double e = now - k60.due;
        if (e > PERIOD60 || e < -PERIOD60)
            k60.due = now;
        else
            k60.due += e < 0 ? e * .2 : (e > 1 ? 1 : e) * .02;
    }
    if (now - out60 > 1)
        idle60 = 16;
    else if (idle60)
        idle60--;
    frame60 = k60.due;
    k60.due += PERIOD60;
    k60.left = test ? 1e18 : k60.due - KEEP60;
}

// Even times: a halfway picture is ready some milliseconds later than one of the game's own. Shown as soon as they are
// ready, they would come 20 and 13 ms apart in turn. So while 60fps is on, every picture is held until the same moment
// after its frame began: as late as the pictures of the last while needed. This only happens while the window waits for
// the next frame's time at all (idle60), so not in a run without pace and not in fast forward. The game's own clock is
// never touched.
#ifdef _WIN32
static void rest60(double until) {
    static HANDLE t;
    static int tried;
    double left = until - clock60();
    if (left <= 0) return;
    if (!tried) {
        tried = 1;
        t = CreateWaitableTimerExW(
            NULL, NULL, 2 /* The value of CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    }
    if (left > .8) {
        LARGE_INTEGER w;
        w.QuadPart = -(LONGLONG)((left - .6) * 10000);
        if (t && SetWaitableTimer(t, &w, 0, NULL, NULL, FALSE))
            WaitForSingleObject(t, 20);
        else if (left > 2)
            Sleep((DWORD)(left - 1.5));
    }
    while (clock60() < until) YieldProcessor();
}
#else
static void rest60(double until) {
    double left = until - clock60();
    if (left > .8) sleep60(left - .6);
#ifdef __aarch64__
    while (clock60() < until) __asm__ volatile("yield");
#else
    while (clock60() < until) __builtin_ia32_pause();
#endif
}
#endif
static void even60(void) {
    double w = clock60() - frame60;
    // left is 0 after skip60.
    if (idle60 && k60.left > 0 && w < PERIOD60) {
        if (w > most60[0]) most60[0] = w;
        // The longest of the last one to two seconds, so a hitch is soon forgotten.
        if (++of60 >= 60) {
            of60 = 0;
            most60[1] = most60[0];
            most60[0] = 0;
        }
        double need = most60[0] > most60[1] ? most60[0] : most60[1];
        if (w > hold60)
            hold60 += .5 * (w - hold60);
        else if (hold60 > need)
            hold60 -= hold60 - need < .05 ? hold60 - need : .05;
        if (hold60 > PERIOD60 - KEEP60) hold60 = PERIOD60 - KEEP60;
        // No halfway picture ends later than this: draw60 stops there.
        if (hold60 < 0) hold60 = 0;
        if (w < hold60) rest60(frame60 + hold60);
    }
    out60 = clock60();
}

// For tests: writes every picture the player sees.
static void shown60(const uint32_t *p, int size, const char *what) {
    static long n;
    static int a = 0, b = -1;
    static FILE *f;
    if (!n) sscanf(getenv("FPS60_SHOWN"), "%d-%d", &a, &b);
    n++;
    if (n < a || n > b) return;
    if (!f) f = fopen("shown.raw", "wb");
    fwrite(p, 4, size, f);
    fflush(f);
    fprintf(stderr, "shown %ld %s\n", n, what);
}

// A list that changes right after a new picture waits one picture (see fps60.inc).
int wait60 = 1;
// The picture shown: 0 the newest, 1 the one before, 2 the one halfway between them. The hit boxes are drawn over it.
int late60;

const uint32_t *show60(const uint32_t *real, int size) {
    late60 = 0;
    // For tests.
    {
        static FILE *f;
        static int all = -1;
        if (all < 0) all = getenv("FPS60_ALLREAL") != NULL;
        if (all) {
            if (!f) f = fopen(getenv("FPS60_ALLREAL"), "wb");
            fwrite(real, 4, size, f);
        }
    }
    if (on60 != 2 || size > SLUG_ULTRA_WIDTH * 224) {
        if (getenv("FPS60_FLIP") && getenv("FPS60_SHOWN")) shown60(real, size, "own");
        return real;
    }
    memcpy(late[at], real, size * 4);
    at ^= 1;
    if (full < size) {
        full = size;
        if (getenv("FPS60_SHOWN")) shown60(real, size, "own");
        return real;
    }
    if (getenv("FPS60_SHOWN") || getenv("FPS60_TIME")) {
        static long n;
        n++;
        if (getenv("FPS60_SHOWN")) shown60(k60.have ? k60.out : late[at], size, k60.have ? "halfway" : "own");
        int d = 0;
        for (int i = 0; i < size; i++) d += late[at][i] != real[i];
        if (d * 10 > size * 8)
            fprintf(stderr, "cut %ld %d%% %s\n", n, (int)(100.0 * d / size), k60.have ? "halfway" : k60.why);
        if (n % 300 == 0)
            fprintf(stderr,
                "[60] %ld halfway pictures, %.2f ms each, longest %.2f; variables %ld bytes; first line %.2f line 12 "
                "%.2f others %.2f; keeping %.2f each picture\n",
                k60.pictures, k60.ms / (k60.pictures ? k60.pictures : 1), k60.worst, k60.size,
                k60.part[0] / k60.pictures, k60.part[1] / k60.pictures, k60.part[2] / k60.pictures,
                k60.part[3] / k60.starts);
    }
    even60();
    late60 = k60.have ? 2 : 1;
    int half = k60.have;
    // While the game stands still, its own picture is shown once.
    k60.have = 0;
    return half ? k60.out : late[at];
}
