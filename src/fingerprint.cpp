#include "fingerprint.h"

#include <windows.h>

namespace mt {

bool get_fingerprint(const void* module_base, Fingerprint& out) {
  if (!module_base) return false;
  const auto* base = static_cast<const uint8_t*>(module_base);
  __try {
    if (base[0] != 'M' || base[1] != 'Z') return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    if (nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64) return false;
    out.timestamp = nt->FileHeader.TimeDateStamp;
    out.size_of_image = nt->OptionalHeader.SizeOfImage;
    return true;
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    return false;
  }
}

}  // namespace mt
