// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <semaphore>
#include <string>
#include <thread>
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
    AVSHA* proxy_sha{};
    AVCodecContext* decoder{};
    AVPacket* packet{};
    SwsContext* scaler{};
    std::ifstream file;
    static Digest Hash(AVSHA* sha, const AVPacket& data) {
        Digest hash{};
        av_sha_init(sha, 256);
        av_sha_update(sha, data.data, data.size);
        av_sha_final(sha, hash.data());
        return hash;
    }

    // A local proxy contains complete packets, so one can be decoded ahead.
    // The worker never reads guest memory or touches the audio/PTS clock.
    // The second permit is reserved for cancellation during a pending request.
    std::counting_semaphore<2> request{1};
    std::binary_semaphore completed{0};
    std::jthread worker;
    AVFrame* pending{};
    Digest pending_source{};
    bool pending_valid{}, failed{};
    unsigned delivered{}, waited{};

    void StartWorker() {
        const char* mode = std::getenv("CFB_MOVIE_PREFETCH");
        if (mode && *mode == '0') return;
        pending = av_frame_alloc();
        proxy_sha = av_sha_alloc();
        if (!pending || !proxy_sha) return;
        try {
            worker = std::jthread([this](std::stop_token stop) {
                for (;;) {
                    request.acquire();
                    if (stop.stop_requested()) return;
                    const bool ok = Decode(pending_source, *pending, nullptr);
                    pending_valid = ok;
                    completed.release();
                    if (!ok) return;
                }
            });
        } catch (const std::system_error&) {
            // Thread quota exhausted: the calling thread still owns the decoder.
        }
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
        if (worker.joinable()) {
            worker.request_stop();
            request.release();
            worker.join();
        }
        av_frame_free(&pending);
        av_free(proxy_sha);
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
        for (auto c : Hash(sha, original)) {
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
        if (avcodec_open2(decoder, codec, nullptr) < 0) return false;
        StartWorker();
        return true;
    }

private:
    bool Decode(Digest& source, AVFrame& output, const Digest* expected) {
        Digest proxy{};
        unsigned char bytes[4]{};
        if (!file.read(reinterpret_cast<char*>(source.data()), source.size()) ||
            (expected && source != *expected) ||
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
        if (!file.read(reinterpret_cast<char*>(packet->data), size) ||
            Hash(proxy_sha ? proxy_sha : sha, *packet) != proxy)
            return false;
        return avcodec_send_packet(decoder, packet) >= 0 &&
               avcodec_receive_frame(decoder, &output) >= 0 && !decoder->has_b_frames &&
               output.width == Width && output.height == Height &&
               output.format == AV_PIX_FMT_YUV420P && !output.decode_error_flags &&
               !(output.flags & (AV_FRAME_FLAG_CORRUPT | AV_FRAME_FLAG_INTERLACED));
    }

public:
    bool Next(const AVPacket& original, AVFrame& output) {
        if (failed) return false;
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
        if (!profile) return false;
        const Digest expected = Hash(sha, original);
        if (worker.joinable()) {
            if (!completed.try_acquire()) {
                ++waited;
                completed.acquire();
            }
            // A seek or damaged track must fall back before publishing any pixels.
            if (!pending_valid || pending_source != expected) {
                failed = true;
                return false;
            }
            av_frame_unref(&output);
            av_frame_move_ref(&output, pending);
            request.release();
            if (++delivered % 120 == 0 && std::getenv("CFB_VIDEO_STATS")) {
                std::fprintf(stderr, "Movie prefetch: %u pictures, %u waits\n", delivered, waited);
            }
        } else {
            Digest source{};
            if (!Decode(source, output, &expected)) return false;
        }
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
