// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstring>
#include <vector>
#include "shader_recompiler/resource.h"
#include "video_core/renderer_vulkan/vk_common.h"

namespace Vulkan {

// Only for successive direct draws on one pipeline in one rendering scope.
// The descriptors point into mutable draw-local vectors. Keep their values,
// never pointers into those vectors. No resource lookup or hazard work is elided.
struct DrawPushCache {
    static constexpr size_t Capacity = 32;
    struct Slot {
        vk::DescriptorType type{};
        vk::DescriptorBufferInfo buffer{};
        vk::DescriptorImageInfo image{};
    };
    std::array<Slot, Capacity> slots{};
    size_t count{};
    Shader::PushData constants{};

    bool UpdateConstants(const Shader::PushData& data, bool consecutive) {
        if (consecutive && std::memcmp(&constants, &data, sizeof(data)) == 0) {
            return false;
        }
        constants = data;
        return true;
    }

    // Push descriptors persist until overwritten or disturbed. Only accept the
    // dense, one-descriptor-per-binding layout. Arrays and unusual writes keep
    // the complete update and invalidate the cache for the following draw.
    void Compact(std::vector<vk::WriteDescriptorSet>& writes, bool consecutive) {
        const size_t previous = consecutive ? count : 0;
        count = 0;
        if (writes.size() > Capacity) return;
        for (size_t i = 0; i < writes.size(); ++i) {
            const auto& w = writes[i];
            if (w.dstBinding != i || w.dstArrayElement || w.descriptorCount != 1 || w.pNext ||
                w.pTexelBufferView || bool(w.pBufferInfo) == bool(w.pImageInfo)) {
                return;
            }
        }
        count = writes.size();
        size_t keep = 0;
        for (size_t i = 0; i < count; ++i) {
            const auto& w = writes[i];
            auto& slot = slots[i];
            const bool match = i < previous && slot.type == w.descriptorType;
            if (w.pBufferInfo) {
                if (match && slot.buffer == *w.pBufferInfo) continue;
                slot.buffer = *w.pBufferInfo;
            } else {
                if (match && slot.image == *w.pImageInfo) continue;
                slot.image = *w.pImageInfo;
            }
            slot.type = w.descriptorType;
            if (keep != i) writes[keep] = w;
            ++keep;
        }
        writes.resize(keep);
    }
};

} // namespace Vulkan
