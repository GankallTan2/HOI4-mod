cmake_minimum_required(VERSION 3.21)
project(hoi4_mt VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT MSVC)
  message(FATAL_ERROR "hoi4_mt currently targets Windows x64 with MSVC only")
endif()

set(MT_CORE_SOURCES
  src/log.cpp
  src/config.cpp
  src/fingerprint.cpp
  src/thread_pool.cpp
  src/detour.cpp
)

# ---- Proxy DLL (output: version.dll) ----
add_library(hoi4_mt SHARED
  src/dllmain.cpp
  src/proxy.cpp
  src/telemetry.cpp
  src/sampler.cpp
  ${MT_CORE_SOURCES}
)
set_target_properties(hoi4_mt PROPERTIES
  OUTPUT_NAME "version"
  PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/stage"
  ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/stage"
)
target_include_directories(hoi4_mt PRIVATE src)
target_compile_options(hoi4_mt PRIVATE /W4 /permissive- /utf-8 /EHsc)
target_link_libraries(hoi4_mt PRIVATE psapi)
target_compile_definitions(hoi4_mt PRIVATE
  HOI4_MT_VERSION="${PROJECT_VERSION}"
  NOMINMAX
  WIN32_LEAN_AND_MEAN
)

# ---- Unit tests (no DllMain, no proxy) ----
add_executable(hoi4_mt_tests
  tests/test_main.cpp
  src/config.cpp
  src/fingerprint.cpp
  src/log.cpp
  src/thread_pool.cpp
  src/detour.cpp
  src/sampler.cpp
)
target_include_directories(hoi4_mt_tests PRIVATE src)
target_compile_options(hoi4_mt_tests PRIVATE /W4 /permissive- /utf-8 /EHsc /Od)
target_compile_definitions(hoi4_mt_tests PRIVATE
  HOI4_MT_VERSION="${PROJECT_VERSION}"
  NOMINMAX
  WIN32_LEAN_AND_MEAN
)
target_link_libraries(hoi4_mt_tests PRIVATE psapi)

enable_testing()
add_test(NAME hoi4_mt_unit COMMAND hoi4_mt_tests)

# Copy default ini next to the DLL for convenience
add_custom_command(TARGET hoi4_mt POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_SOURCE_DIR}/config/hoi4_mt.ini"
          "$<TARGET_FILE_DIR:hoi4_mt>/hoi4_mt.ini"
)
