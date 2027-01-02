// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstring>

// A loaded state starts a new history. Each player has a separate inventory.
struct Respawn6 {
	struct {
		unsigned char lives, in, due, over;
		unsigned since;
		unsigned char hand, ids[2];
		short rounds[2];
	} was[2]{};

	void step(unsigned char *ram, bool fresh, bool weapons, int first, unsigned frame) {
		for (int p = 0; p < 2; ++p) {
			auto &w = was[p];
			const unsigned status = 0x3d3b00 + p * 0x100;
			const unsigned char lives = ram[status + 7];
			const unsigned char in = ram[status + 0x10] == 1 && ram[status + 0x0d] == 2;
			if (fresh) {
				w = {};
				w.lives = lives;
				w.in = in;
				continue;
			}
			const unsigned object = 0x3bce20 + p * 0xb4;
			unsigned fn, d;
			memcpy(&fn, ram + object + 8, 4);
			memcpy(&d, ram + object + 0xb0, 4);
			const bool lost = in && w.in && lives < w.lives;
			// Keep the last live inventory through the animation and the empty object before the next life.
			const bool valid = (d >> 24) == 0x8c && (d & 0xffffff) <= 0xffff10 && (fn >> 16) == 0x8c08;
			if (!in || !w.in || !weapons) w.ids[0] = w.ids[1] = 0;
			else if (!lost && !w.due && valid && (fn & 0xffff) >= 0x200 && (fn & 0xf000) != 0xa000) {
				const unsigned char *a = ram + (d & 0xffffff);
				w.hand = a[0x5e];
				memcpy(w.ids, a + 0x60, sizeof w.ids);
				memcpy(w.rounds, a + 0x64, sizeof w.rounds);
				for (int i = 0; i < 2; ++i) {
					if (w.hand == i + 1) memcpy(&w.rounds[i], a + 0x58, 2);
					if (!w.rounds[i] || w.ids[i] > 20) w.ids[i] = 0;
				}
			}
			// A stage change alone must not give the player a new weapon.
			if (!in) w.over |= ram[status + 0x10] != 1 || ram[status + 0x0d] > 2;
			if (in && ((!w.in && w.over) || lost)) {
				w.due = 1;
				w.since = frame;
				w.over = 0;
			}
			if (!in) w.due = 0;
			w.lives = lives;
			w.in = in;
			if (!w.due || !valid || frame - w.since < 2 || (fn & 0xffff) < 0x200) continue;
			w.due = 0;
			unsigned char *a = ram + (d & 0xffffff);
			int id = first;
			short n;
			if (w.ids[0] || w.ids[1]) {
				memcpy(a + 0x60, w.ids, sizeof w.ids);
				memcpy(a + 0x64, w.rounds, sizeof w.rounds);
				if (w.hand < 1 || w.hand > 2 || !w.ids[w.hand - 1]) continue;	// pistol selected
				a[0x5e] = w.hand;
				id = w.ids[w.hand - 1];
				n = w.rounds[w.hand - 1];
			} else {
				if (!id) continue;
				memcpy(&n, ram + 0x2388d2 + id * 20 + (a[0] == 3 ? 10 : a[0] == 4 ? 14 : 4), 2);
				if (ram[0x333f88] == 1 && n > 0) n *= 2;
				a[0x5e] = 1;
				a[0x60] = id;
				memcpy(a + 0x64, &n, 2);
			}
			memcpy(a + 0x58, &n, 2);
			a[0x53] = id;
			a[0x52] = ram[0x2388d2 + id * 20 + 2];
			// Without the matching animation the player stands still with a laser.
			a[0x3a] = 0;
			a[0x39] = ram[0x30c441 + ram[0x30c424 + id] * 4 + ram[0x30c420 + a[0x36]]];
		}
	}
};
