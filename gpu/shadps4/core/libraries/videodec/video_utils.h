// SPDX-FileCopyrightText: Copyright 2026 shadPS4 Emulator Project
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/types.h"

struct AVFrame;

namespace Libraries::Videodec {

// Writes NV12 or planar YUV420P as NV12 with 64-byte aligned pitch and 16-aligned height.
bool CopyNV12Data(u8* dst, u64 max_size, const AVFrame& src);

} // namespace Libraries::Videodec
