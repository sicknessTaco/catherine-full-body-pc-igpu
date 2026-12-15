// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>

namespace CfbMovieSurface {
inline constexpr unsigned Width = 1280, Height = 720;
inline constexpr unsigned CanvasW = 1920, CanvasH = 1088;
inline std::atomic<bool> supported{false};
inline std::atomic<unsigned> direct_streams{0};
} // namespace CfbMovieSurface
