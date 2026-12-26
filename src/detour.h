#pragma once

#include <string>

namespace mt {

struct Detour {
  void* trampoline = nullptr;  // call-through to the original function
  std::string error;

  bool ok() const { return trampoline != nullptr; }
};

// Installs an x64 inline detour (absolute indirect jmp, 14 bytes).
// Refuses to patch if the first instructions cannot be safely relocated.
Detour install_detour(void* target, void* replacement);

}  // namespace mt
