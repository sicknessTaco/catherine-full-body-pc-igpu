// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>
#include <spirv/unified1/spirv.hpp11>

namespace CfbSpirv {

// Only discard pure instructions. Treat every operand (even a literal or a
// decoration) as a possible reference. False positives retain code safely.
inline bool Pure(spv::Op op) {
    using enum spv::Op;
    switch (op) {
    case OpConstant:
    case OpConstantComposite:
    case OpCompositeExtract:
    case OpCompositeConstruct:
    case OpVectorShuffle:
    case OpBitcast:
    case OpAccessChain:
    case OpIAdd:
    case OpISub:
    case OpIMul:
    case OpFAdd:
    case OpFSub:
    case OpFMul:
    case OpBitFieldUExtract:
    case OpShiftRightLogical:
    case OpShiftLeftLogical:
    case OpBitwiseAnd:
    case OpBitwiseOr:
    case OpBitwiseXor:
    case OpCopyObject:
        return true;
    default:
        return false;
    }
}

// Empty means no change. Cached binaries and their hashes stay untouched.
inline std::vector<uint32_t> Trim(std::span<const uint32_t> code) {
    if (code.size() < 5 || code[0] != spv::MagicNumber || !code[3] ||
        code[3] > 1u << 20 || code.size() > 1u << 22) return {};
    std::vector<uint32_t> refs(code[3]);
    std::vector<uint32_t> candidates;
    for (uint32_t i = 5; i < code.size();) {
        const uint32_t size = code[i] >> 16;
        if (!size || size > code.size() - i) return {};
        const auto op = spv::Op(code[i] & 0xffff);
        if (op == spv::Op::OpName || op == spv::Op::OpMemberName) {
            // Keep debug names on disk, omit only from the driver input.
            candidates.push_back(i);
            i += size;
            continue;
        }
        if (size >= 4 && Pure(op)) candidates.push_back(i);
        for (uint32_t j = i + 1; j < i + size; ++j) {
            if (code[j] < refs.size()) ++refs[code[j]];
        }
        i += size;
    }
    // The result id itself accounts for one reference. Removing its operands
    // may expose more dead expressions earlier in the same module.
    size_t end = candidates.size();
    for (size_t k = end; k > 0;) {
        const auto i = candidates[--k];
        const auto op = spv::Op(code[i] & 0xffff);
        if (op == spv::Op::OpName || op == spv::Op::OpMemberName) {
            candidates[--end] = i;
            continue;
        }
        const auto id = code[i + 2];
        if (!id || id >= refs.size() || refs[id] != 1) continue;
        candidates[--end] = i;
        for (uint32_t j = i + 1; j < i + (code[i] >> 16); ++j) {
            if (code[j] < refs.size()) --refs[code[j]];
        }
    }
    if (end == candidates.size()) return {};
    std::vector<uint32_t> result;
    result.reserve(code.size());
    uint32_t from = 0;
    for (; end < candidates.size(); ++end) {
        const auto to = candidates[end];
        result.insert(result.end(), code.data() + from, code.data() + to);
        from = to + (code[to] >> 16);
    }
    result.insert(result.end(), code.data() + from, code.data() + code.size());
    return result;
}
} // namespace CfbSpirv
