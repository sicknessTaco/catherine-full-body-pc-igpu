// SPDX-FileCopyrightText: Copyright 2024-2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <memory>
#include <deque>
#include <queue>
#include <vector>

#include "videodec2.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace Libraries::Videodec2 {
class ScaledTrack;

class VdecDecoder {
public:
    VdecDecoder(const OrbisVideodec2DecoderConfigInfo& configInfo,
                const OrbisVideodec2DecoderMemoryInfo& memoryInfo);
    ~VdecDecoder();

    bool IsOpen() const {
        return m_codec_context != nullptr;
    }

    s32 Decode(const OrbisVideodec2InputData& inputData, OrbisVideodec2FrameBuffer& frameBuffer,
               OrbisVideodec2OutputInfo& outputInfo);
    s32 Flush(OrbisVideodec2FrameBuffer& frameBuffer, OrbisVideodec2OutputInfo& outputInfo);
    s32 Reset();

private:
    static void ReleaseAVPacket(AVPacket* packet);
    static void ReleaseAVFrame(AVFrame* frame);
    static void ReleaseAVCodecContext(AVCodecContext* context);
    static void ReleaseSwsContext(SwsContext* context);

    using AVPacketPtr = std::unique_ptr<AVPacket, decltype(&ReleaseAVPacket)>;
    using AVFramePtr = std::unique_ptr<AVFrame, decltype(&ReleaseAVFrame)>;
    using AVCodecContextPtr = std::unique_ptr<AVCodecContext, decltype(&ReleaseAVCodecContext)>;
    using SwsContextPtr = std::unique_ptr<SwsContext, decltype(&ReleaseSwsContext)>;

    bool DrainFrames();
    void RetirePackets(size_t count);
    void Remember(AVPacketPtr packet);
    bool RecoverOnCpu(bool flushing);
    s32 Deliver(OrbisVideodec2FrameBuffer& frame_buffer, OrbisVideodec2OutputInfo& output_info,
                bool flushing);
    // One access unit per picture in these USM streams. Keep compressed data
    // only until the next self-contained keyframe has actually been delivered.
    std::deque<AVPacketPtr> m_history;
    std::vector<AVPacketPtr> m_spares;
    size_t m_history_bytes{}, m_delivered{};
    u64 m_preceding{};
    bool m_history_valid{true};
    bool m_drained{};
    u64 m_inputs{}, m_outputs{}, m_transfers{};
    AVFramePtr m_receive{nullptr, &ReleaseAVFrame};
    AVFramePtr m_spare_frame{nullptr, &ReleaseAVFrame};
    AVFramePtr ConvertNV12Frame(AVFrame& frame);
    s32 WriteOutput(AVFramePtr& frame, OrbisVideodec2FrameBuffer& frame_buffer,
                    OrbisVideodec2OutputInfo& output_info);

private:
    AVCodecContextPtr m_codec_context{nullptr, &ReleaseAVCodecContext};
    std::unique_ptr<ScaledTrack> m_scaled;
    SwsContextPtr m_sws_context{nullptr, &ReleaseSwsContext};
    std::queue<AVFramePtr> m_frame_queue;
    struct DecodeStats {
        u64 previous_us{}, elapsed_us{}, peak_us{}, longest_gap_us{};
        unsigned frames{}, over_budget{}, gaps{};
    } m_stats;
};

} // namespace Libraries::Videodec2
