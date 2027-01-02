// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "../lib/neogecomp/runtime/runngun.h"

namespace neogecomp {
class M68K;
namespace runngun {
bool KeepingPrisoners(const Board &b);
} // namespace runngun
namespace respawn {
bool KeepPrisoners(M68K &c);
} // namespace respawn
} // namespace neogecomp
