// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

namespace CfbSkinning {
// Only for the unpatched 0x5c33798f program. Its sole branch tests the
// invocation index against the first input word. Each active lane writes
// seven consecutive dwords, with no loads from the output.
constexpr bool FullOverwrite(std::uint32_t count, std::uint32_t bytes,
                             std::uint32_t groups_x, std::uint32_t groups_y,
                             std::uint32_t groups_z, std::uint32_t local_x,
                             std::uint32_t local_y, std::uint32_t local_z) {
    return count != 0 && std::uint64_t{count} * 28 == bytes &&
           local_x == 64 && local_y == 1 && local_z == 1 &&
           groups_y == 1 && groups_z == 1 && groups_x == (count + 63u) / 64u;
}
} // namespace CfbSkinning
