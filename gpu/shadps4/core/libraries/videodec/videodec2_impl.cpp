// SPDX-FileCopyrightText: Copyright 2024-2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifdef _WIN32
#include <libavutil/hwcontext_d3d11va.h>
#endif

#include "common/alignment.h"
#include "common/assert.h"
#include "cfb_video_observer.h"
#include "cfb_latency.h"
#include "common/logging/log.h"
#include "video_utils.h"
#include "videodec2_impl.h"
#include "scaled_track.h"
#include "videodec_error.h"

extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
}

namespace {
std::atomic<CfbVideoFrameObserver> g_frame_observer{nullptr};
} // namespace

extern "C" void cfb_videodec_set_frame_observer(CfbVideoFrameObserver observer) {
    g_frame_observer.store(observer, std::memory_order_release);
}

namespace Libraries::Videodec2 {

namespace {

u64 MovieTimeUs() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

#ifdef _WIN32
// Share the video device across clips. Each decoder owns a reference and its
// own surface pool. FFmpeg serializes access to the immediate D3D11 context.
struct VideoDevice {
    AVBufferRef* ref{};
    VideoDevice() {
        if (av_hwdevice_ctx_create(&ref, AV_HWDEVICE_TYPE_D3D11VA, nullptr, nullptr, 0) < 0) {
            std::fprintf(stderr, "Movie: D3D11VA unavailable, using CPU decoding\n");
        } else {
            const auto* hw = reinterpret_cast<const AVHWDeviceContext*>(ref->data);
            auto* d3d = static_cast<AVD3D11VADeviceContext*>(hw->hwctx);
            IDXGIDevice* device{};
            IDXGIAdapter* adapter{};
            DXGI_ADAPTER_DESC desc{};
            if (SUCCEEDED(d3d->device->QueryInterface(IID_PPV_ARGS(&device)))) {
                if (SUCCEEDED(device->GetAdapter(&adapter))) {
                    adapter->GetDesc(&desc);
                    adapter->Release();
                }
                device->Release();
            }
            std::fprintf(stderr, "Movie: D3D11VA video device initialized (%04x:%04x %ls)\n",
                         desc.VendorId, desc.DeviceId, desc.Description);
        }
    }
    ~VideoDevice() { av_buffer_unref(&ref); }
};

AVBufferRef* MovieDevice(const AVCodec* codec) {
    const char* choice = std::getenv("CFB_VIDEO_DECODER");
    if (choice && (!std::strcmp(choice, "cpu") || !std::strcmp(choice, "slice"))) return nullptr;
    for (int i = 0; const auto* config = avcodec_get_hw_config(codec, i); ++i) {
        if (config->pix_fmt == AV_PIX_FMT_D3D11 &&
            (config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) {
            static VideoDevice device;
            return device.ref ? av_buffer_ref(device.ref) : nullptr;
        }
    }
    return nullptr; // Also works with the original software-only FFmpeg libraries.
}
#endif

// Only rewind to an access unit that carries its own parameter sets.
bool HasSequenceHeader(const AVPacket& p, bool avc) {
    const int end = std::min(p.size, 1024);
    bool vps = avc, sps = false, pps = false;
    for (int i = 3; i < end; ++i) {
        if (p.data[i - 3] || p.data[i - 2] || p.data[i - 1] != 1) continue;
        const int type = avc ? (p.data[i] & 31) : ((p.data[i] >> 1) & 63);
        vps |= type == 32;
        sps |= type == (avc ? 7 : 33);
        pps |= type == (avc ? 8 : 34);
        if (vps && sps && pps) return true;
    }
    return false;
}

struct OutputGeometry {
    u32 width;
    u32 pitch;
    u32 height;
    u64 size;
};

OutputGeometry GeometryOf(const AVFrame& frame) {
    OutputGeometry geometry;
    geometry.width = Common::AlignUp<u32>(frame.width, 16);
    geometry.pitch = Common::AlignUp<u32>(frame.width, 64);
    geometry.height = Common::AlignUp<u32>(frame.height, 16);
    geometry.size = (u64{geometry.pitch} * geometry.height * 3) / 2;
    return geometry;
}

// For an aligned NV12 movie the guest buffer already has exactly the layout
// FFmpeg needs. Borrow it for the synchronous transfer only, without handing
// FFmpeg ownership of the guest's frame or the following picture metadata.
bool DownloadNV12(u8* dst, const OutputGeometry& geometry, const AVFrame& frame) {
    AVFrame view{};
    view.format = AV_PIX_FMT_NV12;
    view.width = frame.width;
    view.height = frame.height;
    view.linesize[0] = view.linesize[1] = geometry.pitch;
    view.data[0] = dst;
    view.data[1] = dst + u64{geometry.pitch} * geometry.height;
    view.extended_data = view.data;
    view.buf[0] = av_buffer_create(dst, geometry.size, [](void*, u8*) {}, nullptr, 0);
    if (!view.buf[0]) return false;
    const int result = av_hwframe_transfer_data(&view, &frame, 0);
    av_buffer_unref(&view.buf[0]);
    return result >= 0;
}

void FillAvcPictureInfo(OrbisVideodec2AvcPictureInfo& info, const AVFrame& frame,
                        const AVCodecContext& context, const OutputGeometry& geometry) {
    info = {};
    info.this_size = sizeof(info);
    info.is_valid = true;
    info.pts_data = frame.pts;
    info.dts_data = frame.pkt_dts;
    info.attached_data = reinterpret_cast<u64>(frame.opaque);
    info.idr_pictureflag = (frame.flags & AV_FRAME_FLAG_KEY) != 0;
    info.profile_idc = static_cast<u8>(context.profile > 0 ? context.profile & 0xFF : 0);
    info.level_idc = static_cast<u8>(context.level > 0 ? context.level : 0);
    info.pic_width_in_mbs_minus1 = geometry.width / 16 - 1;
    info.pic_height_in_map_units_minus1 = geometry.height / 16 - 1;
    info.frame_mbs_only_flag = 1;
    info.frame_cropping_flag = geometry.pitch != u32(frame.width) || geometry.height != u32(frame.height);
    info.frame_crop_top_offset = 0;
    info.frame_crop_left_offset = 0;
    info.frame_crop_right_offset = geometry.pitch - frame.width;
    info.frame_crop_bottom_offset = geometry.height - frame.height;
}

void FillHevcPictureInfo(OrbisVideodec2HevcPictureInfo& info, const AVFrame& frame,
                         const OutputGeometry& geometry) {
    info = {};
    info.this_size = sizeof(info);
    info.is_valid = true;
    info.pts_data = frame.pts;
    info.dts_data = frame.pkt_dts;
    info.attached_data = reinterpret_cast<u64>(frame.opaque);
    info.frame_crop_top_offset = 0;
    info.frame_crop_left_offset = 0;
    info.frame_crop_right_offset = geometry.pitch - frame.width;
    info.frame_crop_bottom_offset = geometry.height - frame.height;
}

} // namespace

void VdecDecoder::ReleaseAVPacket(AVPacket* packet) {
    av_packet_free(&packet);
}

void VdecDecoder::ReleaseAVFrame(AVFrame* frame) {
    av_frame_free(&frame);
}

void VdecDecoder::ReleaseAVCodecContext(AVCodecContext* context) {
    avcodec_free_context(&context);
}

void VdecDecoder::ReleaseSwsContext(SwsContext* context) {
    sws_freeContext(context);
}

VdecDecoder::VdecDecoder(const OrbisVideodec2DecoderConfigInfo& config_info,
                         const OrbisVideodec2DecoderMemoryInfo& memory_info)
    : m_codec_context(nullptr, &ReleaseAVCodecContext), m_sws_context(nullptr, &ReleaseSwsContext) {
    const AVCodecID codec_id = config_info.codec_type == OrbisVideodec2CodecType::Avc
                                   ? AV_CODEC_ID_H264
                                   : AV_CODEC_ID_HEVC;
    const AVCodec* codec = avcodec_find_decoder(codec_id);
    if (!codec) {
        LOG_ERROR(Lib_Vdec2, "No FFmpeg decoder for codec {}", avcodec_get_name(codec_id));
        return;
    }
    AVCodecContextPtr context{avcodec_alloc_context3(codec), &ReleaseAVCodecContext};
    if (!context) {
        LOG_ERROR(Lib_Vdec2, "Could not allocate the codec context");
        return;
    }
    context->flags |= AV_CODEC_FLAG_COPY_OPAQUE;
#ifdef _WIN32
    // FFmpeg's default format chooser falls back to software if this stream
    // cannot use the device. Keep the original one-packet latency contract.
    context->hw_device_ctx = MovieDevice(codec);
    const char* mode = std::getenv("CFB_VIDEO_DECODER");
    if (mode && !std::strcmp(mode, "slice")) {
        context->thread_type = FF_THREAD_SLICE;
        context->thread_count = 2;
    }
#endif

    int res = avcodec_open2(context.get(), codec, nullptr);
    if (res < 0 && context->hw_device_ctx) {
        std::fprintf(stderr, "Movie: hardware open failed (%d), retrying on CPU\n", res);
        context.reset(avcodec_alloc_context3(codec));
        if (!context) return;
        context->flags |= AV_CODEC_FLAG_COPY_OPAQUE;
        res = avcodec_open2(context.get(), codec, nullptr);
    }
    if (res < 0) {
        LOG_ERROR(Lib_Vdec2, "Could not open codec: {}", res);
        return;
    }
    std::fprintf(stderr, "Movie: codec %s, decoder %s, device %s, threads %d\n",
                 avcodec_get_name(codec_id), codec->name,
                 context->hw_device_ctx ? "D3D11VA" : "CPU", context->thread_count);
    m_codec_context = std::move(context);
}

VdecDecoder::~VdecDecoder() {
    if (const CfbVideoFrameObserver observer = g_frame_observer.load(std::memory_order_acquire)) {
        observer(this, nullptr, nullptr, 0, 0, 0, 0);
    }
}

bool VdecDecoder::DrainFrames() {
    while (true) {
        if (!m_receive) m_receive.reset(av_frame_alloc());
        if (!m_receive) return false;
        const int ret = avcodec_receive_frame(m_codec_context.get(), m_receive.get());
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) return true;
        if (ret < 0) {
            LOG_ERROR(Lib_Vdec2, "Error receiving movie frame: {}", ret);
            return false;
        }
        m_frame_queue.push(std::move(m_receive));
        if (m_spare_frame) m_receive = std::move(m_spare_frame);
    }
}

void VdecDecoder::RetirePackets(size_t count) {
    for (size_t i = 0; i < count; ++i) {
        auto& packet = m_history.front();
        m_history_bytes -= packet->size;
        // Keep just the wrapper. No reference to the bitstream survives.
        av_packet_unref(packet.get());
        m_spares.push_back(std::move(packet));
        m_history.pop_front();
    }
}

void VdecDecoder::Remember(AVPacketPtr packet) {
    constexpr size_t max_bytes = 16 * 1024 * 1024;
    if (m_history.size() >= 240 || size_t(packet->size) > max_bytes - m_history_bytes) {
        if (m_history_valid)
            std::fprintf(stderr, "Movie: replay limit reached, waiting for a new keyframe\n");
        RetirePackets(m_history.size());
        m_history_valid = false;
        m_delivered = 0;
        m_preceding = 0;
    }
    if (!m_history_valid && m_history.empty()) {
        // A new candidate starts at a parameter set. Delayed frames from the
        // previous GOP still have to be delivered before verifying the key.
        if (size_t(packet->size) > max_bytes || m_inputs < m_outputs ||
            !HasSequenceHeader(*packet, m_codec_context->codec_id == AV_CODEC_ID_H264)) {
            av_packet_unref(packet.get());
            m_spares.push_back(std::move(packet));
            return;
        }
        m_preceding = m_inputs - m_outputs;
    }
    m_history_bytes += packet->size;
    m_history.push_back(std::move(packet));
}

bool VdecDecoder::RecoverOnCpu(bool flushing) {
    if ((!m_scaled && !m_codec_context->hw_device_ctx) || !m_history_valid || m_history.empty())
        return false;
    const AVCodec* codec = m_codec_context->codec;
    AVCodecContextPtr cpu{avcodec_alloc_context3(codec), &ReleaseAVCodecContext};
    if (!cpu) return false;
    cpu->flags |= AV_CODEC_FLAG_COPY_OPAQUE;
    if (avcodec_open2(cpu.get(), codec, nullptr) < 0) return false;
    std::fprintf(stderr, "Movie: %s failed, switching to CPU. Replaying %zu packets, "
                 "%zu pictures already delivered\n", m_scaled ? "scaled track" : "D3D11VA",
                 m_history.size(), m_delivered);
    m_scaled.reset();
    m_frame_queue = {};
    m_codec_context = std::move(cpu);
    size_t skip = m_delivered;
    // Reconstruct prediction state without issuing duplicate subtitle callbacks.
    for (const auto& packet : m_history) {
        if (avcodec_send_packet(m_codec_context.get(), packet.get()) < 0 || !DrainFrames())
            return false;
        while (skip && !m_frame_queue.empty()) {
            m_frame_queue.pop();
            --skip;
        }
    }
    if (flushing) {
        if (avcodec_send_packet(m_codec_context.get(), nullptr) < 0 || !DrainFrames()) return false;
        while (skip && !m_frame_queue.empty()) {
            m_frame_queue.pop();
            --skip;
        }
    }
    m_history.clear();
    m_history_bytes = m_delivered = 0;
    return skip == 0;
}

s32 VdecDecoder::Decode(const OrbisVideodec2InputData& input_data,
                        OrbisVideodec2FrameBuffer& frame_buffer,
                        OrbisVideodec2OutputInfo& output_info) {
    frame_buffer.is_accepted = false;
    output_info.is_valid = false;
    output_info.picture_count = 0;

    if (!input_data.au_data) {
        LOG_ERROR(Lib_Vdec2, "Invalid access unit data pointer");
        return ORBIS_VIDEODEC2_ERROR_ACCESS_UNIT_POINTER;
    }
    if (input_data.au_size == 0 || input_data.au_size > INT_MAX - AV_INPUT_BUFFER_PADDING_SIZE) {
        LOG_ERROR(Lib_Vdec2, "Invalid access unit size");
        return ORBIS_VIDEODEC2_ERROR_ACCESS_UNIT_SIZE;
    }

    static const bool stats = std::getenv("CFB_VIDEO_STATS") != nullptr;
    // A new stream may follow EOF without an explicit guest Reset. Keep the
    // last surface valid until then, including when diagnostics are disabled.
    if (m_drained) Reset();
    CfbLatency::Sample trace;
    const u64 started = stats ? MovieTimeUs() : 0;
    AVPacketPtr packet{nullptr, &ReleaseAVPacket};
    if (m_spares.empty()) {
        packet.reset(av_packet_alloc());
    } else {
        packet = std::move(m_spares.back());
        m_spares.pop_back();
    }
    if (!packet) {
        LOG_ERROR(Lib_Vdec2, "Failed to allocate packet");
        return ORBIS_VIDEODEC2_ERROR_API_FAIL;
    }

    packet->data = (u8*)input_data.au_data;
    packet->size = input_data.au_size;
    packet->pts = input_data.pts_data;
    packet->dts = input_data.dts_data;
    packet->opaque = reinterpret_cast<void*>(input_data.attached_data);

    if (!m_inputs && !m_scaled && m_codec_context->codec_id == AV_CODEC_ID_H264) {
        const char* folder = std::getenv("CFB_MOVIE_CACHE");
        if (folder && *folder && HasSequenceHeader(*packet, true)) {
            auto candidate = std::make_unique<ScaledTrack>();
            if (candidate->Open(folder, *packet)) m_scaled = std::move(candidate);
            else if (stats) std::fprintf(stderr, "Movie: no matching local 720p track (%d bytes)\n",
                                         packet->size);
        }
    }
    if (m_scaled) {
        // Keep enough of the ORIGINAL bitstream to resume at the exact picture
        // if the cache ends, is corrupt, or no longer matches a guest seek.
        const auto input = trace.Mark();
        if (!m_receive) m_receive.reset(av_frame_alloc());
        if (m_receive && m_history.size() < 240 &&
            size_t(packet->size) <= 16 * 1024 * 1024 - m_history_bytes &&
            av_packet_make_refcounted(packet.get()) >= 0 && m_scaled->Next(*packet, *m_receive)) {
            if (!m_inputs) {
                // Picture-text overlays require pixels in the original coordinate space.
                m_scaled->direct = CfbMovieSurface::supported.load() &&
                                   !g_frame_observer.load(std::memory_order_acquire);
                if (m_scaled->direct) ++CfbMovieSurface::direct_streams;
                std::fprintf(stderr, "Movie: verified local 720p video track, %s scaling\n",
                             m_scaled->direct ? "Vulkan" : "CPU");
            }
            const auto sent = trace.Mark();
            Remember(std::move(packet));
            m_frame_queue.push(std::move(m_receive));
            if (m_spare_frame) m_receive = std::move(m_spare_frame);
            ++m_inputs;
            const auto drained = trace.Mark();
            const auto result = Deliver(frame_buffer, output_info, false);
            trace.Finish("decode", m_inputs, input, sent, drained);
            return result;
        }
        if (m_receive) av_frame_unref(m_receive.get());
        if (m_inputs && !RecoverOnCpu(false)) return ORBIS_VIDEODEC2_ERROR_API_FAIL;
        m_scaled.reset();
    }
    const bool hw = m_codec_context->hw_device_ctx != nullptr;
    // Make the packet ref-counted once, as send_packet otherwise copies the
    // unpadded guest input internally. Never retain guest memory.
    if (hw && av_packet_make_refcounted(packet.get()) < 0) return ORBIS_VIDEODEC2_ERROR_API_FAIL;
    const auto input = trace.Mark();
    int ret = avcodec_send_packet(m_codec_context.get(), packet.get());
    if (ret == AVERROR_EOF) {
        // Attempt to flush buffers and try again.
        avcodec_flush_buffers(m_codec_context.get());
        m_history.clear();
        m_preceding = 0;
        m_history_bytes = m_delivered = 0;
        m_history_valid = true;
        ret = avcodec_send_packet(m_codec_context.get(), packet.get());
    }
    if (ret == AVERROR(EAGAIN)) {
        if (DrainFrames()) ret = avcodec_send_packet(m_codec_context.get(), packet.get());
    }
    const auto sent = trace.Mark();
    if (hw) {
        Remember(std::move(packet));
    } else {
        av_packet_unref(packet.get());
        m_spares.push_back(std::move(packet));
    }
    if (ret < 0 || !DrainFrames()) {
        if (!RecoverOnCpu(false)) {
            LOG_ERROR(Lib_Vdec2, "Movie decode failed, send status {}", ret);
            return ORBIS_VIDEODEC2_ERROR_API_FAIL;
        }
    }
    ++m_inputs;
    const auto drained = trace.Mark();
    const auto result = Deliver(frame_buffer, output_info, false);
    trace.Finish(output_info.is_valid ? "decode" : "buffer", m_inputs, input, sent, drained);
    if (stats && result == ORBIS_OK && output_info.is_valid) {
        const u64 now = MovieTimeUs();
        const u64 cost = now - started;
        const u64 gap = m_stats.previous_us ? now - m_stats.previous_us : 0;
        m_stats.previous_us = now;
        m_stats.elapsed_us += cost;
        m_stats.peak_us = std::max(m_stats.peak_us, cost);
        m_stats.longest_gap_us = std::max(m_stats.longest_gap_us, gap);
        m_stats.over_budget += cost > 33333;
        m_stats.gaps += gap > 50000;
        if (++m_stats.frames == 120) {
            std::fprintf(stderr, "Movie stats: 120 frames, decode+copy mean %.2f ms peak %.2f ms "
                         "over33 %u, output gaps over50 %u longest %.2f ms\n",
                         m_stats.elapsed_us / 120000.0, m_stats.peak_us / 1000.0, m_stats.over_budget,
                         m_stats.gaps, m_stats.longest_gap_us / 1000.0);
            m_stats = {};
            m_stats.previous_us = now;
        }
    }
    return result;
}

s32 VdecDecoder::Flush(OrbisVideodec2FrameBuffer& frame_buffer,
                       OrbisVideodec2OutputInfo& output_info) {
    frame_buffer.is_accepted = false;
    output_info.is_valid = false;
    output_info.picture_count = 0;

    if (m_frame_queue.empty() && !m_scaled) {
        const int ret = avcodec_send_packet(m_codec_context.get(), nullptr);
        if (((ret < 0 && ret != AVERROR_EOF) || !DrainFrames()) && !RecoverOnCpu(true))
            return ORBIS_VIDEODEC2_ERROR_API_FAIL;
    }
    return Deliver(frame_buffer, output_info, true);
}

s32 VdecDecoder::Deliver(OrbisVideodec2FrameBuffer& frame_buffer,
                         OrbisVideodec2OutputInfo& output_info, bool flushing) {
    if (m_frame_queue.empty()) {
        if (flushing && m_inputs && !m_drained && std::getenv("CFB_VIDEO_STATS")) {
            std::fprintf(stderr, "Movie: drain complete, %llu packets, %llu pictures, "
                         "%llu hardware transfers, %llu unmatched packets\n",
                         static_cast<unsigned long long>(m_inputs),
                         static_cast<unsigned long long>(m_outputs),
                         static_cast<unsigned long long>(m_transfers),
                         static_cast<unsigned long long>(m_inputs > m_outputs ? m_inputs - m_outputs : 0));
        }
        if (flushing) m_drained = true;
        return ORBIS_OK;
    }

    AVFramePtr frame = std::move(m_frame_queue.front());
    m_frame_queue.pop();
    if (frame->flags & AV_FRAME_FLAG_INTERLACED)
        LOG_ERROR(Lib_Vdec2, "Interlaced video output is not supported.");
    const bool key = (frame->flags & AV_FRAME_FLAG_KEY) != 0;
    const bool gpu = frame->format == AV_PIX_FMT_D3D11;
    // Validate the candidate before the transfer: the first readback after
    // resynchronization can itself fail and require replaying this keyframe.
    if (!m_history_valid && !m_history.empty() && !m_preceding) {
        if (key && frame->pts == m_history.front()->pts) {
            m_history_valid = true;
            std::fprintf(stderr, "Movie: keyframe replay available again\n");
        } else {
            RetirePackets(m_history.size());
        }
    }
    const auto result = WriteOutput(frame, frame_buffer, output_info);
    av_frame_unref(frame.get());
    if (!m_spare_frame) m_spare_frame = std::move(frame);
    if ((gpu || m_scaled) && result == ORBIS_VIDEODEC2_ERROR_API_FAIL && RecoverOnCpu(flushing))
        return Deliver(frame_buffer, output_info, flushing);
    if (result == ORBIS_OK) {
        ++m_outputs;
        m_transfers += gpu;
    }
    if (result == ORBIS_OK && (m_scaled || m_codec_context->hw_device_ctx)) {
        if (!m_history_valid) {
            if (m_preceding) --m_preceding;
            return result;
        }
        if (key && m_delivered < m_history.size() &&
            HasSequenceHeader(*m_history[m_delivered], m_codec_context->codec_id == AV_CODEC_ID_H264)) {
            RetirePackets(m_delivered);
            m_delivered = 0;
        }
        ++m_delivered;
    }
    return result;
}

s32 VdecDecoder::Reset() {
    if (const CfbVideoFrameObserver observer = g_frame_observer.load(std::memory_order_acquire)) {
        observer(this, nullptr, nullptr, 0, 0, 0, 0);
    }
    m_frame_queue = {};
    m_stats = {};
    m_scaled.reset();
    m_drained = false;
    m_inputs = m_outputs = m_transfers = 0;
    m_preceding = 0;
    m_history.clear();
    m_history_bytes = m_delivered = 0;
    m_history_valid = true;
    avcodec_flush_buffers(m_codec_context.get());
    return ORBIS_OK;
}

s32 VdecDecoder::WriteOutput(AVFramePtr& frame, OrbisVideodec2FrameBuffer& frame_buffer,
                             OrbisVideodec2OutputInfo& output_info) {
    const bool hardware = frame->format == AV_PIX_FMT_D3D11;
    CfbLatency::Sample trace;
    if (!m_scaled && !hardware && m_codec_context->hw_device_ctx && !m_delivered)
        std::fprintf(stderr, "Movie: software pixel format fallback %s\n",
                     av_get_pix_fmt_name(static_cast<AVPixelFormat>(frame->format)));
    if (hardware) {
        const auto* pool = frame->hw_frames_ctx
            ? reinterpret_cast<const AVHWFramesContext*>(frame->hw_frames_ctx->data) : nullptr;
        if (!pool) return ORBIS_VIDEODEC2_ERROR_API_FAIL;
        static const bool direct = [] {
            const auto* value = std::getenv("CFB_VIDEO_DIRECT");
            return !value || value[0] != '0';
        }();
        if (!direct || pool->sw_format != AV_PIX_FMT_NV12 || pool->width != frame->width ||
            pool->height != frame->height || frame->width % 64 || frame->height % 16) {
            // Cropped, padded and high-bit-depth surfaces need the normal
            // padding/conversion path. Retain PTS and attached guest data.
            AVFramePtr cpu{av_frame_alloc(), &ReleaseAVFrame};
            if (!cpu || av_hwframe_transfer_data(cpu.get(), frame.get(), 0) < 0 ||
                av_frame_copy_props(cpu.get(), frame.get()) < 0) {
                return ORBIS_VIDEODEC2_ERROR_API_FAIL;
            }
            frame = std::move(cpu);
        }
    }
    const bool direct_download = frame->format == AV_PIX_FMT_D3D11;
    if (frame->format == AV_PIX_FMT_YUV420P || hardware) {
        // Preserve ConvertNV12Frame's metadata convention on the direct path.
        if (frame->pkt_dts < 0) frame->pkt_dts = 0;
    }
    if (!direct_download && frame->format != AV_PIX_FMT_NV12 && frame->format != AV_PIX_FMT_YUV420P) {
        AVFramePtr nv12_frame = ConvertNV12Frame(*frame);
        if (!nv12_frame) {
            return ORBIS_VIDEODEC2_ERROR_API_FAIL;
        }
        frame = std::move(nv12_frame);
    }

    const bool is_avc = m_codec_context->codec_id == AV_CODEC_ID_H264;
    const u64 info_size =
        is_avc ? sizeof(OrbisVideodec2AvcPictureInfo) : sizeof(OrbisVideodec2HevcPictureInfo);
    // Restore the original canvas before the game's UI and subtitle passes.
    const bool expand = m_scaled && !m_scaled->direct;
    const OutputGeometry geometry = expand
        ? OutputGeometry{ScaledTrack::CanvasW, ScaledTrack::CanvasW, ScaledTrack::CanvasH,
                         ScaledTrack::CanvasW * ScaledTrack::CanvasH * 3 / 2}
        : GeometryOf(*frame);

    auto* const pixels = static_cast<u8*>(frame_buffer.frame_buffer);
    if (!pixels || frame_buffer.frame_buffer_size < geometry.size + info_size) {
        LOG_ERROR(Lib_Vdec2, "Frame buffer too small: {}x{} needs {:#x}, got {:#x}", frame->width,
                  frame->height, geometry.size + info_size, frame_buffer.frame_buffer_size);
        return ORBIS_VIDEODEC2_ERROR_FRAME_BUFFER_SIZE;
    }
    const auto prepared = trace.Mark();
    if (expand) {
        if (!m_scaled->Copy(*frame, pixels)) return ORBIS_VIDEODEC2_ERROR_API_FAIL;
    } else if (direct_download) {
        if (!DownloadNV12(pixels, geometry, *frame)) {
            LOG_ERROR(Lib_Vdec2, "D3D11VA readback failed");
            return ORBIS_VIDEODEC2_ERROR_API_FAIL;
        }
    } else if (!Videodec::CopyNV12Data(pixels, geometry.size, *frame)) {
        return ORBIS_VIDEODEC2_ERROR_FRAME_BUFFER_SIZE;
    }
    const auto copied = trace.Mark();
    frame_buffer.is_accepted = true;
    if (const CfbVideoFrameObserver observer = g_frame_observer.load(std::memory_order_acquire)) {
        u8* const luma = static_cast<u8*>(frame_buffer.frame_buffer);
        observer(this, luma, luma + u64{geometry.pitch} * geometry.height, geometry.pitch,
                 m_scaled ? geometry.width : u32(frame->width),
                 m_scaled ? geometry.height : u32(frame->height), frame->pts);
    }

    const auto observed = trace.Mark();
    // A movie's decoded size, when it changes.
    static std::atomic<u32> logged_size{0};
    const u32 decoded_size = u32(frame->width) << 16 | u32(frame->height & 0xffff) |
                             (hardware ? 0x80000000u : 0u);
    if (logged_size.exchange(decoded_size) != decoded_size) {
        std::fprintf(stderr, "Movie: decoded %dx%d via %s, drawn by the game in its 1920x1080 UI canvas\n",
                     frame->width, frame->height,
                     direct_download ? "D3D11VA NV12" : hardware ? "D3D11VA converted" :
                     frame->format == AV_PIX_FMT_YUV420P ? "CPU YUV420P" : "CPU NV12");
    }
    if (!m_scaled && m_outputs < 3 && std::getenv("CFB_VIDEO_STATS")) {
        const AVRational rate = m_codec_context->framerate;
        std::fprintf(stderr, "Movie timing: output %llu, PTS %lld, coded fps %d/%d\n",
                     static_cast<unsigned long long>(m_outputs + 1), static_cast<long long>(frame->pts),
                     rate.num, rate.den);
    }

    output_info.is_valid = true;
    output_info.is_error_frame = false;
    output_info.picture_count = 1; // TODO: 2 pictures for interlaced video
    output_info.codec_type = is_avc ? OrbisVideodec2CodecType::Avc : OrbisVideodec2CodecType::Hevc;
    output_info.frame_width = geometry.width;
    output_info.frame_pitch = geometry.pitch;
    output_info.frame_height = geometry.height;
    output_info.frame_buffer = frame_buffer.frame_buffer;
    output_info.frame_buffer_size = geometry.size;

    // Only set frameFormat and framePitchInBytes if the game uses the newer struct version.
    if (output_info.this_size == sizeof(OrbisVideodec2OutputInfo)) {
        output_info.frame_format = 0;
        output_info.frame_pitch_in_bytes = geometry.pitch;
    }

    u8* const picture_info = static_cast<u8*>(output_info.frame_buffer) + output_info.frame_buffer_size;
    if (is_avc) {
        auto& info = *reinterpret_cast<OrbisVideodec2AvcPictureInfo*>(picture_info);
        FillAvcPictureInfo(info, *frame, *m_codec_context, geometry);
        if (m_scaled) {
            info.profile_idc = m_scaled->profile;
            info.level_idc = m_scaled->level;
            info.frame_cropping_flag = 0;
            info.frame_crop_right_offset = info.frame_crop_bottom_offset = 0;
        }
    } else {
        FillHevcPictureInfo(*reinterpret_cast<OrbisVideodec2HevcPictureInfo*>(picture_info),
                            *frame, geometry);
    }

    trace.Finish(m_scaled ? "scaled" : hardware ? "d3d11" : "cpu",
                 m_outputs + 1, prepared, copied, observed);
    return ORBIS_OK;
}

VdecDecoder::AVFramePtr VdecDecoder::ConvertNV12Frame(AVFrame& frame) {
    AVFramePtr nv12_frame{av_frame_alloc(), &ReleaseAVFrame};
    if (!nv12_frame) {
        return {nullptr, &ReleaseAVFrame};
    }
    nv12_frame->pts = frame.pts;
    nv12_frame->pkt_dts = frame.pkt_dts < 0 ? 0 : frame.pkt_dts;
    nv12_frame->flags = frame.flags;
    nv12_frame->format = AV_PIX_FMT_NV12;
    nv12_frame->width = frame.width;
    nv12_frame->height = frame.height;
    nv12_frame->sample_aspect_ratio = frame.sample_aspect_ratio;
    nv12_frame->crop_top = frame.crop_top;
    nv12_frame->crop_bottom = frame.crop_bottom;
    nv12_frame->crop_left = frame.crop_left;
    nv12_frame->crop_right = frame.crop_right;
    nv12_frame->opaque = frame.opaque;

    if (av_frame_get_buffer(nv12_frame.get(), 0) < 0) {
        LOG_ERROR(Lib_Vdec2, "Could not allocate the NV12 frame");
        return {nullptr, &ReleaseAVFrame};
    }

    m_sws_context.reset(sws_getCachedContext(
        m_sws_context.release(), frame.width, frame.height, AVPixelFormat(frame.format),
        nv12_frame->width, nv12_frame->height, AV_PIX_FMT_NV12, SWS_FAST_BILINEAR, nullptr,
        nullptr, nullptr));
    if (!m_sws_context) {
        LOG_ERROR(Lib_Vdec2, "No conversion from pixel format {} to NV12", frame.format);
        return {nullptr, &ReleaseAVFrame};
    }

    const auto res = sws_scale(m_sws_context.get(), frame.data, frame.linesize, 0, frame.height,
                               nv12_frame->data, nv12_frame->linesize);
    if (res != frame.height) {
        LOG_ERROR(Lib_Vdec2, "Could not convert to NV12: {}", res);
        return {nullptr, &ReleaseAVFrame};
    }

    return nv12_frame;
}

} // namespace Libraries::Videodec2
