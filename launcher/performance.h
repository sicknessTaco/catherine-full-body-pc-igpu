// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#ifdef __cplusplus
namespace cfb {
inline constexpr char kMovieScaleKey[] = "movie_resolution";
inline constexpr char kMovieScalerKey[] = "movie_scaler";
inline constexpr char kMovieDecoderKey[] = "movie_decoder";
inline constexpr char kMovieTransferKey[] = "movie_direct_transfer";
inline constexpr char kAudioBufferKey[] = "audio_reserve";
inline constexpr char kAudioMixKey[] = "audio_fast_mix";
inline constexpr char kIntelModeKey[] = "intel_compatibility";
inline constexpr char kIntelModelsKey[] = "intel_models";
inline constexpr char kIntelPreloadKey[] = "intel_preload";
inline constexpr char kIntelPresentKey[] = "intel_fast_present";
inline constexpr char kKeyboardPadKey[] = "keyboard_controller";
inline constexpr char kMovieDirectory[] = "movie-cache-720p";
} // namespace cfb
extern "C" {
#endif
// Once, after the launcher has saved its settings, before runtime workers start.
// Explicit command-line environment overrides always win.
void cfb_apply_performance_settings(const char* settings_file);
#ifdef __cplusplus
}
#endif
