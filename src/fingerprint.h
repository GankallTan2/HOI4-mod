#pragma once

#include <cstdint>

namespace mt {

struct Fingerprint {
  uint32_t timestamp = 0;      // PE COFF TimeDateStamp
  uint32_t size_of_image = 0;  // OptionalHeader.SizeOfImage
};

// Reads a loaded module's fingerprint straight from its in-memory headers.
bool get_fingerprint(const void* module_base, Fingerprint& out);

// The exact hoi4.exe build this release was built against.
// Operation Postern v1.20.2.1 (build 27391996), 2026-12-14.
inline constexpr uint32_t kHoi4Timestamp = 0x6B201DE4u;
inline constexpr uint32_t kHoi4SizeOfImage = 0x038B5000u;

inline bool matches_hoi4(const Fingerprint& fp) {
  return fp.timestamp == kHoi4Timestamp && fp.size_of_image == kHoi4SizeOfImage;
}

}  // namespace mt
