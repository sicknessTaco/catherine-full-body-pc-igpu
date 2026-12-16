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

// Story and puzzle frames interleave 28- and 40-byte kernels. The Intel
// workaround must cover the early 28-byte draws too, before the first
// 40-byte draw of the next submission. Empty submits do not clear it.
class MixedBatches {
public:
    constexpr bool Observe(std::uint64_t hash) {
        if (OutputStride(hash) == 0) return false;
        active = true;
        wide |= OutputStride(hash) == 40;
        return previous_wide || wide;
    }

    constexpr void EndSubmit() {
        if (active) previous_wide = wide;
        active = wide = false;
    }

private:
    bool active{}, wide{}, previous_wide{};
};

// Only the original 28-byte kernel. Its guard tests index < input[0].
// Every active invocation writes seven consecutive dwords.
constexpr bool FullOverwrite(std::uint64_t hash, std::uint32_t count, std::uint64_t bytes,
                             std::uint32_t groups_x, std::uint32_t groups_y,
                             std::uint32_t groups_z, std::uint32_t local_x,
                             std::uint32_t local_y, std::uint32_t local_z) {
    return hash == 0x5c33798f &&
           count != 0 && bytes <= UINT32_MAX &&
           std::uint64_t{count} * OutputStride(hash) == bytes &&
           local_x == 64 && local_y == 1 && local_z == 1 &&
           groups_y == 1 && groups_z == 1 && groups_x == (std::uint64_t{count} + 63) / 64;
}
} // namespace CfbSkinning
