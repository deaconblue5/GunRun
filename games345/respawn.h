// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../lib/neogecomp/runtime/runngun.h"

namespace neogecomp {
class M68K;
namespace runngun {
void SaveWeapon(Board &b, int side, int weapon, int shots);
int TakeWeapon(Board &b, int side, uint16_t &shots);
} // namespace runngun
namespace respawn {
void RememberWeapon(M68K &c);
} // namespace respawn
} // namespace neogecomp
