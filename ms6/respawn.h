// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstring>

// A loaded state starts a new history. Each player has a separate inventory.
struct Respawn6 {
	struct {
		unsigned char lives, in;
		unsigned char prisoners[7];
	} was[2]{};

	void step(unsigned char *ram, bool fresh, bool prisoners) {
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
			const bool lost = in && w.in && lives < w.lives;
			// The game clears seven bytes per player (8C0EC5B6). The HUD reads the count from here.
			unsigned char *list = ram + 0xe936b4 + p * 8;
			if (lost && prisoners && !list[0] && !list[1]) memcpy(list, w.prisoners, sizeof w.prisoners);
			memcpy(w.prisoners, list, sizeof w.prisoners);
			w.lives = lives;
			w.in = in;
		}
	}
};
