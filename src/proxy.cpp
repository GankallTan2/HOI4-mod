// version.dll proxy: forwards every export of the system version.dll.
// Internally we use mt_px_* names to avoid clashing with the dllimport
// declarations in winver.h, then export them under the real names.
#include <windows.h>

namespace {

HMODULE real_version() {
  static HMODULE h = LoadLibraryW(L"C:\\Windows\\System32\\version.dll");
  return h;
}

template <class T>
T proc(const char* name) {
  HMODULE h = real_version();
  return h ? reinterpret_cast<T>(GetProcAddress(h, name)) : nullptr;
}

}  // namespace

extern "C" {

DWORD WINAPI mt_px_GetFileVersionInfoSizeA(LPCSTR f, LPDWORD h) {
  using F = DWORD(WINAPI*)(LPCSTR, LPDWORD);
  static auto fn = proc<F>("GetFileVersionInfoSizeA");
  return fn ? fn(f, h) : 0;
}
DWORD WINAPI mt_px_GetFileVersionInfoSizeW(LPCWSTR f, LPDWORD h) {
  using F = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
  static auto fn = proc<F>("GetFileVersionInfoSizeW");
  return fn ? fn(f, h) : 0;
}
DWORD WINAPI mt_px_GetFileVersionInfoSizeExA(DWORD flags, LPCSTR f, LPDWORD h) {
  using F = DWORD(WINAPI*)(DWORD, LPCSTR, LPDWORD);
  static auto fn = proc<F>("GetFileVersionInfoSizeExA");
  return fn ? fn(flags, f, h) : 0;
}
DWORD WINAPI mt_px_GetFileVersionInfoSizeExW(DWORD flags, LPCWSTR f, LPDWORD h) {
  using F = DWORD(WINAPI*)(DWORD, LPCWSTR, LPDWORD);
  static auto fn = proc<F>("GetFileVersionInfoSizeExW");
  return fn ? fn(flags, f, h) : 0;
}
BOOL WINAPI mt_px_GetFileVersionInfoA(LPCSTR f, DWORD handle, DWORD len, LPVOID data) {
  using F = BOOL(WINAPI*)(LPCSTR, DWORD, DWORD, LPVOID);
  static auto fn = proc<F>("GetFileVersionInfoA");
  return fn ? fn(f, handle, len, data) : FALSE;
}
BOOL WINAPI mt_px_GetFileVersionInfoW(LPCWSTR f, DWORD handle, DWORD len, LPVOID data) {
  using F = BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
  static auto fn = proc<F>("GetFileVersionInfoW");
  return fn ? fn(f, handle, len, data) : FALSE;
}
BOOL WINAPI mt_px_GetFileVersionInfoExA(DWORD flags, LPCSTR f, DWORD handle, DWORD len, LPVOID data) {
  using F = BOOL(WINAPI*)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
  static auto fn = proc<F>("GetFileVersionInfoExA");
  return fn ? fn(flags, f, handle, len, data) : FALSE;
}
BOOL WINAPI mt_px_GetFileVersionInfoExW(DWORD flags, LPCWSTR f, DWORD handle, DWORD len, LPVOID data) {
  using F = BOOL(WINAPI*)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
  static auto fn = proc<F>("GetFileVersionInfoExW");
  return fn ? fn(flags, f, handle, len, data) : FALSE;
}
BOOL WINAPI mt_px_GetFileVersionInfoByHandle(DWORD flags, HANDLE file, LPVOID data, DWORD len) {
  using F = BOOL(WINAPI*)(DWORD, HANDLE, LPVOID, DWORD);
  static auto fn = proc<F>("GetFileVersionInfoByHandle");
  return fn ? fn(flags, file, data, len) : FALSE;
}
BOOL WINAPI mt_px_VerQueryValueA(LPCVOID block, LPCSTR sub, LPVOID* buf, PUINT len) {
  using F = BOOL(WINAPI*)(LPCVOID, LPCSTR, LPVOID*, PUINT);
  static auto fn = proc<F>("VerQueryValueA");
  return fn ? fn(block, sub, buf, len) : FALSE;
}
BOOL WINAPI mt_px_VerQueryValueW(LPCVOID block, LPCWSTR sub, LPVOID* buf, PUINT len) {
  using F = BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
  static auto fn = proc<F>("VerQueryValueW");
  return fn ? fn(block, sub, buf, len) : FALSE;
}
DWORD WINAPI mt_px_VerFindFileA(DWORD flags, LPCSTR file, LPCSTR win_dir, LPCSTR app_dir,
                                                      LPSTR cur_dir, PUINT cur_len, LPSTR dest_dir, PUINT dest_len) {
  using F = DWORD(WINAPI*)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT, LPSTR, PUINT);
  static auto fn = proc<F>("VerFindFileA");
  return fn ? fn(flags, file, win_dir, app_dir, cur_dir, cur_len, dest_dir, dest_len) : 0;
}
DWORD WINAPI mt_px_VerFindFileW(DWORD flags, LPCWSTR file, LPCWSTR win_dir, LPCWSTR app_dir,
                                                      LPWSTR cur_dir, PUINT cur_len, LPWSTR dest_dir, PUINT dest_len) {
  using F = DWORD(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
  static auto fn = proc<F>("VerFindFileW");
  return fn ? fn(flags, file, win_dir, app_dir, cur_dir, cur_len, dest_dir, dest_len) : 0;
}
DWORD WINAPI mt_px_VerInstallFileA(DWORD flags, LPCSTR src_file, LPCSTR dest_file,
                                                         LPCSTR src_dir, LPCSTR dest_dir, LPSTR tmp_file,
                                                         PUINT tmp_len) {
  using F = DWORD(WINAPI*)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
  static auto fn = proc<F>("VerInstallFileA");
  return fn ? fn(flags, src_file, dest_file, src_dir, dest_dir, tmp_file, tmp_len) : 0;
}
DWORD WINAPI mt_px_VerInstallFileW(DWORD flags, LPCWSTR src_file, LPCWSTR dest_file,
                                                         LPCWSTR src_dir, LPCWSTR dest_dir, LPWSTR tmp_file,
                                                         PUINT tmp_len) {
  using F = DWORD(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
  static auto fn = proc<F>("VerInstallFileW");
  return fn ? fn(flags, src_file, dest_file, src_dir, dest_dir, tmp_file, tmp_len) : 0;
}
DWORD WINAPI mt_px_VerLanguageNameA(DWORD lang, LPSTR name, DWORD len) {
  using F = DWORD(WINAPI*)(DWORD, LPSTR, DWORD);
  static auto fn = proc<F>("VerLanguageNameA");
  return fn ? fn(lang, name, len) : 0;
}
DWORD WINAPI mt_px_VerLanguageNameW(DWORD lang, LPWSTR name, DWORD len) {
  using F = DWORD(WINAPI*)(DWORD, LPWSTR, DWORD);
  static auto fn = proc<F>("VerLanguageNameW");
  return fn ? fn(lang, name, len) : 0;
}

}  // extern "C"

#pragma comment(linker, "/export:GetFileVersionInfoSizeA=mt_px_GetFileVersionInfoSizeA")
#pragma comment(linker, "/export:GetFileVersionInfoSizeW=mt_px_GetFileVersionInfoSizeW")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExA=mt_px_GetFileVersionInfoSizeExA")
#pragma comment(linker, "/export:GetFileVersionInfoSizeExW=mt_px_GetFileVersionInfoSizeExW")
#pragma comment(linker, "/export:GetFileVersionInfoA=mt_px_GetFileVersionInfoA")
#pragma comment(linker, "/export:GetFileVersionInfoW=mt_px_GetFileVersionInfoW")
#pragma comment(linker, "/export:GetFileVersionInfoExA=mt_px_GetFileVersionInfoExA")
#pragma comment(linker, "/export:GetFileVersionInfoExW=mt_px_GetFileVersionInfoExW")
#pragma comment(linker, "/export:GetFileVersionInfoByHandle=mt_px_GetFileVersionInfoByHandle")
#pragma comment(linker, "/export:VerQueryValueA=mt_px_VerQueryValueA")
#pragma comment(linker, "/export:VerQueryValueW=mt_px_VerQueryValueW")
#pragma comment(linker, "/export:VerFindFileA=mt_px_VerFindFileA")
#pragma comment(linker, "/export:VerFindFileW=mt_px_VerFindFileW")
#pragma comment(linker, "/export:VerInstallFileA=mt_px_VerInstallFileA")
#pragma comment(linker, "/export:VerInstallFileW=mt_px_VerInstallFileW")
#pragma comment(linker, "/export:VerLanguageNameA=mt_px_VerLanguageNameA")
#pragma comment(linker, "/export:VerLanguageNameW=mt_px_VerLanguageNameW")
