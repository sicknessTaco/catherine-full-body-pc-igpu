// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace CfbLatency {
using Time = long long;

// A shared monotonic time base across decode, GPU submission and presentation.
// Each record is a single buffered write. Never overwrite an existing capture.
inline std::FILE* Stream() {
    static auto* const stream = []() -> std::FILE* {
        const char* path = std::getenv("CFB_LATENCY_CSV");
        if (!path || !*path) return nullptr;
        auto* out = std::fopen(path, "wx");
        if (out) std::fputs("stage,id,start_us,a_us,b_us,c_us,d_us,end_us\n", out);
        else std::fputs("CFB: cannot create latency trace\n", stderr);
        return out;
    }();
    return stream;
}

inline Time Now() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}

class Sample {
    std::FILE* const stream = Stream();
    const Time start = Mark();

public:
    Time Mark() const { return stream ? Now() : 0; }
    void Finish(const char* stage, std::uint64_t id, Time a, Time b, Time c) const {
        if (!stream) return;
        const auto end = Now();
        std::fprintf(stream, "%s,%llu,%lld,%lld,%lld,%lld,%lld,%lld\n", stage,
                     static_cast<unsigned long long>(id), start, a - start, b - a, c - b, end - c, end);
    }
};
} // namespace CfbLatency
