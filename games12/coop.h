// SPDX-License-Identifier: GPL-3.0-only
// The optional local pipe to tools/coop.py. It owns the connection and the input delay.
// A frame cannot run without the same pair of inputs on both machines.
#pragma once
#include <neogeorecomp/bus.h>
#include <neogeorecomp/neogeo.h>
#include <stdio.h>

extern int slug_coop_active;

static inline unsigned coop_check(void) {
    // A quick check for divergence, not a save state. No board memory leaves this process.
    const uint8_t *ram = bus_wram();
    unsigned sum = 2166136261u;
    for (unsigned i = 0; i < 65536; ++i)
        sum = (sum ^ ram[i]) * 16777619u;
    return sum;
}

static inline int coop_frame(unsigned frame, ng_input_t *in) {
    // Both players use their own first controller. Ignore the other port and the service switches.
    const unsigned local = in->p1 | (!!in->start1 << 8) | (!!in->select1 << 9) | (!!in->coin1 << 10);
    if (printf("COOP1 %08x %03x %08x\n", frame, local, coop_check()) < 0 || fflush(stdout)) return 0;
    char line[32], end;
    unsigned received, one, two;
    if (!fgets(line, sizeof line, stdin) || sscanf(line, "%8x %3x %3x%c", &received, &one, &two, &end) != 4 ||
        end != '\n' || received != frame || (one | two) > 0x7ff)
        return 0;
    *in = (ng_input_t){
        .p1 = (uint8_t)one, .start1 = (one >> 8) & 1, .select1 = (one >> 9) & 1, .coin1 = (one >> 10) & 1,
        .p2 = (uint8_t)two, .start2 = (two >> 8) & 1, .select2 = (two >> 9) & 1, .coin2 = (two >> 10) & 1,
    };
    return 1;
}
