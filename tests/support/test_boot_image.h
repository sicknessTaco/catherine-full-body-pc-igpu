#pragma once

#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "cfb_boot_format.h"

// Optional read-only input from a local installation. Keep the traditional
// in-tree fixture location when the caller has not requested a real build.
inline std::filesystem::path TestBootImage(const char* build) {
    const auto* root = std::getenv("CFB_TEST_IMAGE_ROOT");
    if (!root || !*root) return std::filesystem::path(CFB_SOURCE_DIR) / "build" / "image" / build / "boot.bin";
    const auto path = std::filesystem::path(root) / build / "boot.bin";
    if (!std::filesystem::is_regular_file(path))
        throw std::runtime_error("CFB_TEST_IMAGE_ROOT does not contain the requested boot.bin");
    // These tests access fixed offsets of the supported executable in a private
    // buffer. Reject a wrong file before using its declared size or offsets.
    std::ifstream file(path, std::ios::binary);
    char magic[8]{};
    std::uint64_t size{};
    if (!file.read(magic, sizeof(magic)) || std::memcmp(magic, "CFBBOOT1", 8) ||
        !file.read(reinterpret_cast<char*>(&size), sizeof(size)) ||
        size <= 0xd50000 || size > CFB_BOOT_MAX_IMAGE || std::filesystem::file_size(path) < 16 + size)
        throw std::runtime_error("Invalid test boot image header or length");
    return path;
}
