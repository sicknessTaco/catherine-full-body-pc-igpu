// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include "video_utils.h"

#include "common/alignment.h"

#include <libavutil/frame.h>

#include <cstring>
#include <cstddef>

namespace Libraries::Videodec {

bool CopyNV12Data(u8* dst, u64 max_size, const AVFrame& src) {
    const bool planar = src.format == AV_PIX_FMT_YUV420P;
    if (!dst || src.width <= 0 || src.height <= 0 || (!planar && src.format != AV_PIX_FMT_NV12)) {
        return false;
    }
    const u32 width = static_cast<u32>(src.width);
    const u32 height = static_cast<u32>(src.height);
    const u32 dst_pitch = Common::AlignUp<u32>(width, 64);
    const u32 dst_height = Common::AlignUp<u32>(height, 16);
    const auto valid_plane = [&](int i, u32 bytes) {
        const s64 stride = src.linesize[i];
        return src.data[i] && (stride >= bytes || -stride >= bytes);
    };
    const u32 chroma_width = (width + 1) & ~1u;
    if ((u64{dst_pitch} * dst_height * 3) / 2 > max_size || !valid_plane(0, width) ||
        !valid_plane(1, planar ? chroma_width / 2 : chroma_width) ||
        (planar && !valid_plane(2, chroma_width / 2))) {
        return false;
    }

    u8* const luma_dst = dst;
    u8* const chroma_dst = dst + u64{dst_pitch} * dst_height;
    const u32 chroma_rows = (height + 1) / 2;

    const auto row = [&](int i, u32 y) {
        return src.data[i] + std::ptrdiff_t(y) * src.linesize[i];
    };
    const auto copy_plane = [&](u8* out, int i, u32 rows, u32 bytes) {
        if (bytes == dst_pitch && src.linesize[i] == s64(dst_pitch)) {
            std::memcpy(out, src.data[i], u64{rows} * bytes);
        } else {
            for (u32 y = 0; y < rows; ++y) {
                std::memcpy(out + u64{y} * dst_pitch, row(i, y), bytes);
            }
        }
    };
    copy_plane(luma_dst, 0, height, width);
    if (!planar) {
        copy_plane(chroma_dst, 1, chroma_rows, chroma_width);
    } else {
        // Interleave straight into guest memory. No temporary 3 MiB NV12 surface per 1088p frame.
        for (u32 y = 0; y < chroma_rows; ++y) {
            const auto* u = row(1, y);
            const auto* v = row(2, y);
            auto* uv = chroma_dst + u64{y} * dst_pitch;
            for (u32 x = 0; x < chroma_width / 2; ++x) {
                uv[2 * x] = u[x];
                uv[2 * x + 1] = v[x];
            }
        }
    }

    // The rows below the picture repeat its last row.
    for (u32 y = height; y < dst_height; ++y) {
        std::memcpy(luma_dst + u64{y} * dst_pitch, luma_dst + u64{height - 1} * dst_pitch, width);
    }
    for (u32 y = chroma_rows; y < dst_height / 2; ++y) {
        std::memcpy(chroma_dst + u64{y} * dst_pitch, chroma_dst + u64{chroma_rows - 1} * dst_pitch,
                    chroma_width);
    }
    return true;
}

} // namespace Libraries::Videodec
