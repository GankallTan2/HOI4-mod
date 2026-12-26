#include "detour.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

namespace mt {
namespace {

// Returns bytes consumed by a ModRM/SIB/disp (+extra immediate), or 0.
int parse_modrm(const uint8_t* p, int i, int max, int extra_imm) {
  if (i >= max) return 0;
  const uint8_t modrm = p[i++];
  const uint8_t mod = static_cast<uint8_t>(modrm >> 6);
  const uint8_t rm = static_cast<uint8_t>(modrm & 7);
  int disp = 0;
  if (mod != 3) {
    if (rm == 4) {
      if (i >= max) return 0;
      const uint8_t sib = p[i++];
      if (mod == 0 && (sib & 7) == 5) disp = 4;
    }
    if (mod == 0 && rm == 5) {
      disp = 4;
    } else if (mod == 1) {
      disp = 1;
    } else if (mod == 2) {
      disp = 4;
    }
  }
  if (i + disp + extra_imm > max) return 0;
  return i + disp + extra_imm;
}

// Deliberately small x64 length decoder for compiler-generated prologues.
// Any unknown/unsupported encoding returns 0 and the detour is refused.
int instruction_length(const uint8_t* p, int max) {
  if (max <= 0) return 0;
  int i = 0;
  bool p66 = false;
  bool rexw = false;

  for (;;) {
    if (i >= max) return 0;
    const uint8_t b = p[i];
    if (b == 0xF0 || b == 0xF2 || b == 0xF3 || b == 0x2E || b == 0x36 ||
        b == 0x3E || b == 0x26 || b == 0x64 || b == 0x65 || b == 0x66 ||
        b == 0x67) {
      if (b == 0x66) p66 = true;
      ++i;
      continue;
    }
    if (b >= 0x40 && b <= 0x4F) {
      if (b & 8) rexw = true;
      ++i;
      continue;
    }
    break;
  }
  if (i >= max) return 0;

  const uint8_t op = p[i++];
  const int immZ = rexw ? 8 : (p66 ? 2 : 4);
  auto finish = [&](int n) -> int {
    if (n <= 0 || n > max || n > 15) return 0;
    return n;
  };

  // Single-byte, no operands.
  if ((op >= 0x50 && op <= 0x5F) || (op >= 0x90 && op <= 0x99) || op == 0x9C ||
      op == 0x9D || op == 0x9E || op == 0x9F || op == 0xFC || op == 0xFD ||
      op == 0xF8 || op == 0xF9 || op == 0xF5 || op == 0xCC || op == 0xC9) {
    return finish(i);
  }
  if (op >= 0xB0 && op <= 0xB7) return finish(i + 1);
  if (op >= 0xB8 && op <= 0xBF) return finish(i + immZ);
  if (op == 0x68) return finish(i + 4);
  if (op == 0x6A) return finish(i + 1);
  if (op == 0xA8) return finish(i + 1);
  if (op == 0xA9) return finish(i + (p66 ? 2 : 4));
  if (op == 0xA0 || op == 0xA1 || op == 0xA2 || op == 0xA3) return finish(i + 8);
  if (op == 0xCD || op == 0xE4 || op == 0xE5 || op == 0xE6 || op == 0xE7) {
    return finish(i + 1);
  }

  // Control flow: never steal branches/returns into a trampoline.
  if ((op >= 0x70 && op <= 0x7F) || op == 0xEB || op == 0xE8 || op == 0xE9 ||
      op == 0xE0 || op == 0xE1 || op == 0xE2 || op == 0xE3 || op == 0xC3 ||
      op == 0xC2) {
    return 0;
  }

  // Two-byte opcodes (0F xx).
  if (op == 0x0F) {
    if (i >= max) return 0;
    const uint8_t op2 = p[i++];
    if (op2 == 0x05 || op2 == 0x0B) return finish(i);
    if (op2 >= 0x80 && op2 <= 0x8F) return 0;  // jcc rel32
    int extra = 0;
    if (op2 == 0xC2 || op2 == 0xC4 || op2 == 0xC5 || op2 == 0xC6 || op2 == 0xBA) {
      extra = 1;
    }
    const bool modrm =
        op2 == 0x1F || op2 == 0xAF || op2 == 0xB6 || op2 == 0xB7 || op2 == 0xBE ||
        op2 == 0xBF || (op2 >= 0x10 && op2 <= 0x17) || (op2 >= 0x28 && op2 <= 0x2F) ||
        (op2 >= 0x40 && op2 <= 0x6F) || (op2 >= 0x70 && op2 <= 0x7F) ||
        (op2 >= 0x90 && op2 <= 0x9F) || (op2 >= 0xD0 && op2 <= 0xFF);
    if (!modrm) return 0;
    return finish(parse_modrm(p, i, max, extra));
  }

  // ALU group 00..3B: reg/rm, accumulator immediates, and legacy 1-byte ops.
  if (op <= 0x3B) {
    const uint8_t sub = op & 7;
    if (sub <= 3) return finish(parse_modrm(p, i, max, 0));
    if (sub == 4) return finish(i + 1);
    if (sub == 5) return finish(i + immZ);
    if (op == 0x27 || op == 0x2F || op == 0x37 || op == 0x3F) return finish(i);
    return 0;
  }

  switch (op) {
    case 0x80:
    case 0x83:
    case 0x6B:
    case 0xC0:
    case 0xC1:
    case 0xC6:
      return finish(parse_modrm(p, i, max, 1));
    case 0x81:
    case 0x69:
    case 0xC7:
      return finish(parse_modrm(p, i, max, 4));
    case 0x88:
    case 0x89:
    case 0x8A:
    case 0x8B:
    case 0x8C:
    case 0x8D:
    case 0x8E:
    case 0x8F:
    case 0x84:
    case 0x85:
    case 0x86:
    case 0x87:
    case 0x63:
      return finish(parse_modrm(p, i, max, 0));
    case 0xF6: {
      const int n = parse_modrm(p, i, max, 0);
      if (!n) return 0;
      const uint8_t reg = static_cast<uint8_t>((p[i] >> 3) & 7);
      if (reg == 0 || reg == 1) return finish(parse_modrm(p, i, max, 1));
      return finish(n);
    }
    case 0xF7: {
      const int n = parse_modrm(p, i, max, 0);
      if (!n) return 0;
      const uint8_t reg = static_cast<uint8_t>((p[i] >> 3) & 7);
      if (reg == 0 || reg == 1) return finish(parse_modrm(p, i, max, p66 ? 2 : 4));
      return finish(n);
    }
    case 0xFE:
      return finish(parse_modrm(p, i, max, 0));
    case 0xFF: {
      if (i >= max) return 0;
      const uint8_t reg = static_cast<uint8_t>((p[i] >> 3) & 7);
      // call/jmp (far or near indirect) must not be relocated.
      if (reg == 2 || reg == 3 || reg == 4 || reg == 5) return 0;
      return finish(parse_modrm(p, i, max, 0));
    }
    default:
      return 0;
  }
}

}  // namespace

Detour install_detour(void* target, void* replacement) {
  Detour result;
  if (!target || !replacement) {
    result.error = "null pointer";
    return result;
  }

  auto* code = static_cast<uint8_t*>(target);
  int stolen = 0;
  while (stolen < 14) {
    const int len = instruction_length(code + stolen, 32 - stolen);
    if (len <= 0) {
      result.error = "unsupported prologue instruction";
      return result;
    }
    stolen += len;
  }

  auto* tramp = static_cast<uint8_t*>(
      VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
  if (!tramp) {
    result.error = "VirtualAlloc failed";
    return result;
  }
  std::memcpy(tramp, code, static_cast<size_t>(stolen));

  // Absolute indirect jmp back to target + stolen.
  uint8_t* back = tramp + stolen;
  back[0] = 0xFF;
  back[1] = 0x25;
  *reinterpret_cast<uint32_t*>(back + 2) = 0;
  const uint64_t resume = reinterpret_cast<uint64_t>(code + stolen);
  std::memcpy(back + 6, &resume, sizeof(resume));

  // Patch target: FF 25 00000000 <abs64 replacement>.
  DWORD old_protect = 0;
  if (!VirtualProtect(code, 14, PAGE_EXECUTE_READWRITE, &old_protect)) {
    result.error = "VirtualProtect failed";
    return result;
  }
  uint8_t patch[14] = {0xFF, 0x25, 0, 0, 0, 0};
  const uint64_t dest = reinterpret_cast<uint64_t>(replacement);
  std::memcpy(patch + 6, &dest, sizeof(dest));
  std::memcpy(code, patch, sizeof(patch));
  FlushInstructionCache(GetCurrentProcess(), code, sizeof(patch));
  DWORD ignored = 0;
  VirtualProtect(code, 14, old_protect, &ignored);

  result.trampoline = tramp;
  return result;
}

}  // namespace mt
