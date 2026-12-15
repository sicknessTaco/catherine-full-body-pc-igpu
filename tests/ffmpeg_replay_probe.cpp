// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone Windows test, linked to videodec2_impl and video_utils. Never
// link the transfer stub or these logging stubs into the production target.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>
#include <windows.h>

#include "core/libraries/videodec/videodec2_impl.h"

namespace spdlog {
enum class level : int { trace, debug, info, warn, err, critical, off };
}
namespace Common::Log {
bool ShouldLog(spdlog::level) { return true; }
void Write(std::string_view, spdlog::level, const char*, int, const char*, std::string&& message) {
    std::fprintf(stderr, "%s\n", message.c_str());
}
} // namespace Common::Log

static unsigned transfer_count, fault;
extern "C" int av_hwframe_transfer_data(AVFrame* dst, const AVFrame* src, int flags) {
    static const auto transfer = reinterpret_cast<decltype(&av_hwframe_transfer_data)>(
        GetProcAddress(GetModuleHandleW(L"avutil-60.dll"), "av_hwframe_transfer_data"));
    if (++transfer_count == fault || !transfer) return AVERROR(EIO);
    return transfer(dst, src, flags);
}

int main(int argc, char** argv) {
    using namespace Libraries::Videodec2;
    if (argc != 5) return 1;
    std::ifstream stream(argv[1], std::ios::binary);
    const bool hevc = std::string_view(argv[2]) == "hevc";
    const bool movie = std::string_view(argv[2]) == "avc1080";
    const unsigned count = std::strtoul(argv[3], nullptr, 10);
    fault = std::strtoul(argv[4], nullptr, 10);
    if (!stream || !count || count > 1024) return 2;
    std::vector<std::vector<u8>> packets(count);
    for (auto& packet : packets) {
        u32 bytes{};
        if (!stream.read(reinterpret_cast<char*>(&bytes), sizeof(bytes)) || !bytes || bytes > 1024 * 1024)
            return 3;
        packet.resize(bytes + AV_INPUT_BUFFER_PADDING_SIZE);
        if (!stream.read(reinterpret_cast<char*>(packet.data()), bytes)) return 3;
    }
    OrbisVideodec2DecoderConfigInfo config{};
    config.codec_type = hevc ? OrbisVideodec2CodecType::Hevc : OrbisVideodec2CodecType::Avc;
    config.max_frame_width = 1920;
    config.max_frame_height = 1088;
    VdecDecoder decoder(config, {});
    if (!decoder.IsOpen()) return 4;
    std::vector<u8> pixels(4 * 1024 * 1024);
    OrbisVideodec2FrameBuffer buffer{sizeof(buffer), pixels.data(), pixels.size()};
    for (int run = 0; run < (fault ? 1 : 2); ++run) {
        u64 hash{}, pts_hash{};
        unsigned frames = 0;
        for (u64 i = 0; ; ++i) {
            OrbisVideodec2OutputInfo output{sizeof(output)};
            if (i < count) {
                auto& data = packets[i];
                OrbisVideodec2InputData input{sizeof(input), data.data(),
                    data.size() - AV_INPUT_BUFFER_PADDING_SIZE, i, i, i + 100};
                if (decoder.Decode(input, buffer, output) != 0) return 5;
            } else if (decoder.Flush(buffer, output) != 0) return 6;
            if (!output.is_valid) {
                if (i >= count) break;
                continue;
            }
            if (++frames > count || !buffer.is_accepted || output.frame_buffer_size > pixels.size() ||
                output.frame_width != (movie ? 1920 : 320) ||
                output.frame_height != (movie ? 1088 : 192)) return 7;
            auto* metadata = pixels.data() + output.frame_buffer_size;
            const auto check = [&]<class Info>() {
                Info info{};
                if (output.frame_buffer_size + sizeof(info) > pixels.size()) return false;
                std::memcpy(&info, metadata, sizeof(info));
                pts_hash = pts_hash * 131 + info.pts_data;
                return info.pts_data < count && info.attached_data == info.pts_data + 100;
            };
            if (!(hevc ? check.operator()<OrbisVideodec2HevcPictureInfo>()
                       : check.operator()<OrbisVideodec2AvcPictureInfo>())) return 8;
            if (movie) hash = 0;
            for (size_t j = 0; j < output.frame_buffer_size; ++j) hash = hash * 131 + pixels[j];
            if (movie) std::printf("pixel %llx\n", static_cast<unsigned long long>(hash));
        }
        if (frames != count) return 9;
        if ((!movie || !std::getenv("CFB_TEST_NO_RESET")) && decoder.Reset() != 0) return 9;
        std::printf("frames %u/%u hash %llx pts %llx\n", frames, count,
                    static_cast<unsigned long long>(hash), static_cast<unsigned long long>(pts_hash));
    }
}

