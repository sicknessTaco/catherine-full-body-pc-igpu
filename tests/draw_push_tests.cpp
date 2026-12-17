// SPDX-License-Identifier: GPL-2.0-or-later

#include <cstdio>
#include "video_core/renderer_vulkan/vk_draw_push.h"

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); return 1; } } while (0)

int main() {
    Vulkan::DrawPushCache cache;
    Shader::PushData data{};
    CHECK(cache.UpdateConstants(data, false));
    CHECK(!cache.UpdateConstants(data, true));
    data.xscale = -0.0f;
    CHECK(cache.UpdateConstants(data, true));
    data.buf_offsets.back() = 12;
    CHECK(cache.UpdateConstants(data, true));
    CHECK(cache.UpdateConstants(data, false));

    vk::DescriptorBufferInfo buf{.offset = 0, .range = 16};
    vk::DescriptorImageInfo img{.imageLayout = vk::ImageLayout::eGeneral};
    std::vector<vk::WriteDescriptorSet> all{
        {.dstBinding = 0, .descriptorCount = 1, .descriptorType = vk::DescriptorType::eStorageBuffer,
         .pBufferInfo = &buf},
        {.dstBinding = 1, .descriptorCount = 1, .descriptorType = vk::DescriptorType::eSampledImage,
         .pImageInfo = &img}};
    auto submit = [&](bool same) {
        auto writes = all;
        cache.Compact(writes, same);
        return writes;
    };
    CHECK(submit(false).size() == 2);
    CHECK(submit(true).empty());
    buf.offset += 16;
    auto out = submit(true);
    CHECK(out.size() == 1 && out[0].dstBinding == 0);
    img.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal;
    out = submit(true);
    CHECK(out.size() == 1 && out[0].dstBinding == 1 && out[0].pImageInfo == &img);
    CHECK(submit(false).size() == 2);
    all[1].descriptorCount = 2;
    CHECK(submit(true).size() == 2);
    all[1].descriptorCount = 1;
    CHECK(submit(true).size() == 2);
    CHECK(submit(true).empty());
    all[1].dstBinding = 0;
    CHECK(submit(true).size() == 2);
    all[1].dstBinding = 1;
    CHECK(submit(true).size() == 2);
    std::puts("Draw push cache tests passed");
}
