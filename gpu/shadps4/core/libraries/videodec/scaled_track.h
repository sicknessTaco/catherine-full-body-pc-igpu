// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include "cfb_movie_surface.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/sha.h>
#include <libswscale/swscale.h>
}

namespace Libraries::Videodec2 {
// A local, optional proxy of the video only. The guest still demuxes the
// original USM and owns audio, timing, skip, subtitles and the output buffer.
// Only progressive, one-in/one-out AVC is accepted by the offline builder.
class ScaledTrack {
    using Digest = std::array<unsigned char, 32>;
    AVSHA* sha = av_sha_alloc();
    AVCodecContext* decoder{};
    AVPacket* packet{};
    SwsContext* scaler{};
    std::ifstream file;
    Digest Hash(const AVPacket& data) {
        Digest hash{};
        av_sha_init(sha, 256);
        av_sha_update(sha, data.data, data.size);
        av_sha_final(sha, hash.data());
        return hash;
    }

public:
    static constexpr int Width = CfbMovieSurface::Width, Height = CfbMovieSurface::Height;
    static constexpr int CanvasW = CfbMovieSurface::CanvasW, CanvasH = CfbMovieSurface::CanvasH;
    bool direct{};
    int profile{}, level{};
    ScaledTrack() = default;
    ScaledTrack(const ScaledTrack&) = delete;
    ScaledTrack& operator=(const ScaledTrack&) = delete;
    ~ScaledTrack() {
        if (direct) --CfbMovieSurface::direct_streams;
        av_free(sha);
        avcodec_free_context(&decoder);
        av_packet_free(&packet);
        sws_freeContext(scaler);
    }

    bool Open(const char* folder, const AVPacket& original) {
        if (!sha) return false;
        std::string name;
        constexpr char hex[] = "0123456789abcdef";
        for (auto c : Hash(original)) {
            name += hex[c >> 4];
            name += hex[c & 15];
        }
        const auto* utf8 = reinterpret_cast<const char8_t*>(folder);
        file.open(std::filesystem::path(std::u8string(utf8)) / (name + ".cfbv"), std::ios::binary);
        char magic[8];
        if (!file.read(magic, sizeof(magic)) || std::memcmp(magic, "CFB720P1", 8)) return false;
        const auto* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        if (!codec) return false;
        decoder = avcodec_alloc_context3(codec);
        packet = av_packet_alloc();
        if (!decoder || !packet) return false;
        decoder->thread_count = 1;
        decoder->max_pixels = Width * Height;
        decoder->err_recognition = AV_EF_EXPLODE;
        return avcodec_open2(decoder, codec, nullptr) >= 0;
    }

    bool Next(const AVPacket& original, AVFrame& output) {
        Digest source{}, proxy{};
        unsigned char bytes[4]{};
        if (!file.read(reinterpret_cast<char*>(source.data()), source.size()) ||
            source != Hash(original) ||
            !file.read(reinterpret_cast<char*>(proxy.data()), proxy.size()) ||
            !file.read(reinterpret_cast<char*>(bytes), sizeof(bytes))) return false;
        const unsigned size = bytes[0] | (unsigned(bytes[1]) << 8) |
                              (unsigned(bytes[2]) << 16) | (unsigned(bytes[3]) << 24);
        if (!size || size > 2 * 1024 * 1024) return false;
        // Reuse capacity only after the codec has released its reference.
        // The parser requires zero padding immediately after each payload.
        if (!packet->buf || !av_buffer_is_writable(packet->buf) ||
            packet->buf->size < size + AV_INPUT_BUFFER_PADDING_SIZE) {
            av_packet_unref(packet);
            if (av_new_packet(packet, int(size)) < 0) return false;
        }
        packet->size = int(size);
        std::memset(packet->data + size, 0, AV_INPUT_BUFFER_PADDING_SIZE);
        if (!file.read(reinterpret_cast<char*>(packet->data), size) || Hash(*packet) != proxy)
            return false;
        // Use the original SPS and IDR status even when the proxy's GOP differs.
        bool idr = false;
        for (int i = 3; i < original.size; ++i) {
            const auto* p = original.data + i;
            if (p[-3] || p[-2] || p[-1] != 1) continue;
            const int type = p[0] & 31;
            if (type == 7 && i + 3 < original.size) {
                profile = p[1];
                level = p[3];
            }
            if (type == 1 || type == 5) {
                idr = type == 5;
                break;
            }
        }
        if (!profile || avcodec_send_packet(decoder, packet) < 0 ||
            avcodec_receive_frame(decoder, &output) < 0 || decoder->has_b_frames ||
            output.width != Width || output.height != Height ||
            output.format != AV_PIX_FMT_YUV420P || output.decode_error_flags ||
            (output.flags & (AV_FRAME_FLAG_CORRUPT | AV_FRAME_FLAG_INTERLACED))) return false;
        output.pts = original.pts;
        output.pkt_dts = original.dts;
        output.opaque = original.opaque;
        output.flags = idr ? AV_FRAME_FLAG_KEY : 0;
        return true;
    }

    bool Copy(const AVFrame& frame, unsigned char* pixels) {
        if (!scaler) {
            scaler = sws_getContext(Width, Height, AV_PIX_FMT_YUV420P,
                                    CanvasW, CanvasH, AV_PIX_FMT_NV12,
                                    SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
            if (!scaler) return false;
        }
        unsigned char* dest[] = {pixels, pixels + CanvasW * CanvasH, nullptr, nullptr};
        const int pitch[] = {CanvasW, CanvasW, 0, 0};
        return sws_scale(scaler, frame.data, frame.linesize, 0, Height, dest, pitch) == CanvasH;
    }
};
} // namespace Libraries::Videodec2
