// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

namespace CfbSkinning {
// The three observed kernels use different packed vertex layouts.
// Unknown programs must not inherit either layout.
constexpr std::uint32_t OutputStride(std::uint64_t hash) {
    switch (hash) {
    case 0xa8f05d85: return 24; // 56-byte source, six output dwords
    case 0x5c33798f: return 28; // 60-byte source, seven output dwords
    case 0x43e18da1: return 40; // 72-byte source, ten output dwords
    default: return 0;
    }
}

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
