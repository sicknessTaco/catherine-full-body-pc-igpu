// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace CfbCounterTile {

// SDR only. All offsets are swapchain pixels, independent of guest resolution.
struct Rect {
    unsigned x{}, y{}, width{}, height{};
    explicit operator bool() const { return width != 0 && height != 0; }
};

inline Rect Place(unsigned width, unsigned height, unsigned w, unsigned h, unsigned margin, int corner) {
    if (!w || !h || w > width || h > height || corner < 0 || corner > 3 ||
        margin > (width - w) / 2 || margin > (height - h) / 2)
        return {};
    return {(corner & 1) ? width - w - margin : margin,
            (corner & 2) ? height - h - margin : margin, w, h};
}

constexpr unsigned FontHeight(unsigned height, int percent) {
    return std::clamp((std::max(height, 810u) * std::uint64_t{18} *
                       std::clamp(percent, 50, 200) + 54000) / 108000,
                      std::uint64_t{12}, std::uint64_t{48});
}

constexpr std::uint32_t Color(unsigned r, unsigned g, unsigned b, bool bgra) {
    return 0xff000000u | (bgra ? b : r) | (g << 8) | ((bgra ? r : b) << 16);
}

constexpr bool SupportedLabel(std::string_view text) {
    return !text.empty() && text.size() <= 96 &&
           std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 32 && c < 127; });
}
} // namespace CfbCounterTile
