// SPDX-License-Identifier: GPL-3.0-only
// From the root, run c++ -std=c++20 tests/ultrawide.cpp -o ultrawide and then run ultrawide. No game files needed.
#include "../games12/screen.h"
#include "../launcher/slug/xx/xxlaunch.h"
#include "../shared/slug_run_facts.h"
#include <cassert>

int main() {
    const int widths[] = {400, 360, 320, 536};
    const char *labels[] = {"16:9", "16:10", "4:3", "21:9"};
    for (int choice = 0; choice < 4; ++choice) {
        const int width = slug_screen_width(choice);
        assert(width == widths[choice]);
        assert(slug_valid_width(width));
        assert(std::string(slug_screen_label(width)) == labels[choice]);
        for (int x = 0; x < 320; ++x)
            assert(slug_screen_x(x, width) == x + (width - 320) / 2);
        slugrun::Facts facts;
        facts.width = width;
        const auto saved = slugrun::Read(facts.Text());
        assert(saved.width == width);
        assert(slugrun::Refusal(saved, facts).empty());
        facts.width = widths[(choice + 1) % 4];
        assert(slugrun::Refusal(saved, facts).find(labels[choice]) != std::string::npos);
    }
    assert(slug_valid_width(496));
    for (int width : {318, 321, 498, 512, 534, 537, 538})
        assert(!slug_valid_width(width));

    // Every 16-pixel sprite strip has exactly one location, even though the map exceeds the 9-bit range.
    bool used[SLUG_ULTRA_WIDTH] = {};
    for (int x = 0; x < 512; ++x) {
        const int left = slug_screen_x(x, SLUG_ULTRA_WIDTH);
        assert(left >= 0 && left + 15 < SLUG_ULTRA_WIDTH);
        assert(left == slug_screen_x(x - 512, SLUG_ULTRA_WIDTH));
        assert(!used[left]);
        used[left] = true;
    }

    // The launcher writes the XX shape to options.txt as a word, not as the menu index.
    metalslugxx::Options options;
    for (const auto &row : metalslugxx::Rows()) {
        if (std::string(row.setting) != "widescreen") continue;
        assert(row.values.size() == 4 && row.shown.choices.size() == 4);
        for (int choice : {0, 1, 2, 3, 0}) {
            xxlaunch::Choose(options, row, choice);
            assert(xxlaunch::Chosen(options, row) == choice);
            assert(row.shown.choices[choice] == labels[choice]);
        }
        return 0;
    }
    return 1;
}
