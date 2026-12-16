// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <cstdint>

namespace CfbMovieSurface {
inline constexpr unsigned Width = 1280, Height = 720;
inline constexpr unsigned CanvasW = 1920, CanvasH = 1088;
inline std::atomic<bool> supported{false};
inline std::atomic<unsigned> direct_streams{0};

// The last row ends at the last visible texel. Keep the original pitch and
// never shorten a tiled allocation, which must be detiled in full.
constexpr unsigned UploadBytes(unsigned full, bool tiled, std::uint64_t offset, unsigned pitch) {
    if (tiled || pitch < CanvasW || offset > full) return full;
    const auto end = offset + (std::uint64_t{Height - 1} * pitch + Width) * 4;
    return end < full ? static_cast<unsigned>(end) : full;
}
} // namespace CfbMovieSurface
