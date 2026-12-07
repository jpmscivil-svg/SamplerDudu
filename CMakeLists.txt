cmake_minimum_required(VERSION 3.22)
# Sampler Dudu v0.1.2 (M1 corrective). Pinned toolchain: JUCE 9.0.6, VST3 SDK 3.8.0 (bundled with JUCE), MSVC 17.14 on windows-2022.
project(SamplerDudu VERSION 0.2.5 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "JUCE source tree (CI clones the pinned tag here)")
option(SD_BUILD_PLUGIN "Build the VST3 plugin and the screenshot tool" ${WIN32})
option(SD_BUILD_TESTS "Build the core test runner" ON)
set(SD_SANITIZE "" CACHE STRING "address;undefined | thread (GCC/Clang only)")

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # static CRT
endif()
add_subdirectory(${JUCE_DIR} juce)

if(SD_SANITIZE AND NOT MSVC)
  string(REPLACE ";" "," SD_SAN "${SD_SANITIZE}")
  add_compile_options(-fsanitize=${SD_SAN} -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=${SD_SAN})
endif()

# ---- core: compiled into each consumer (avoids compiling JUCE modules twice)
add_library(sd_core INTERFACE)
target_include_directories(sd_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/core/include)
target_sources(sd_core INTERFACE
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Sha256.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Md5.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Kit.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/DropRules.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Audio.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Interp.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Engine.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Dsp.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Presets.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/CacheCleanup.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/CacheReferences.cpp   # C3b: cache keep set
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/Render.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/SrcAvx.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/core/src/TestFaults.cpp)   # C1: empty unless SD_TEST_FAULTS (sd_tests only)
# AVX code generation for the SRC kernel file only (runtime-dispatched, GPT-M1-10); consumers live in this directory and
# in plugin/, so the property is set for both directory scopes
if(MSVC)
  set(SD_AVX_FLAG /arch:AVX)
else()
  set(SD_AVX_FLAG -mavx)
endif()
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/core/src/SrcAvx.cpp PROPERTIES COMPILE_OPTIONS "${SD_AVX_FLAG}")
target_compile_definitions(sd_core INTERFACE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_VST3_CAN_REPLACE_VST2=0 SD_VERSION_STRING="${PROJECT_VERSION}")
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(sd_core INTERFACE -ffp-contract=off)   # same float results as MSVC /fp:precise
endif()

if(SD_BUILD_TESTS)
  enable_testing()
  juce_add_console_app(sd_tests PRODUCT_NAME "sd_tests")
  target_sources(sd_tests PRIVATE
    tests/TestMain.cpp tests/RtHooks.cpp tests/TestUtil.cpp
    tests/test_kit.cpp tests/test_audio.cpp tests/test_selection.cpp tests/test_src.cpp
    tests/test_engine.cpp tests/test_v011.cpp tests/test_v012.cpp tests/test_beta_layers.cpp tests/test_dsp.cpp tests/test_beta_mix.cpp tests/test_presets.cpp tests/test_render.cpp tests/test_matrix.cpp tests/test_v021.cpp tests/test_v021_api.cpp tests/test_v022.cpp tests/test_v023.cpp tests/test_v024.cpp tests/test_soak.cpp tests/test_perf.cpp tests/test_fade.cpp tests/test_disc.cpp tests/test_lifetime.cpp tests/test_golden.cpp tests/test_compat_releases.cpp tests/test_disk_faults.cpp tests/test_cache_cleanup.cpp)
  target_sources(sd_tests PRIVATE tests/test_cache_refs.cpp)   # C3b: cache keep set
  target_compile_definitions(sd_tests PRIVATE $<$<CONFIG:Release>:SD_CACHE_REFS_RELEASE_CONFIG=1>)   # C3b K8: timing bound
  target_compile_definitions(sd_tests PRIVATE JUCE_STANDALONE_APPLICATION=1 SD_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
  # C1: the disk-full fault gate (core/include/sd/TestFaults.h) is compiled into the test runner only – never the plugin
  target_compile_definitions(sd_tests PRIVATE SD_TEST_FAULTS=1)
  target_link_libraries(sd_tests PRIVATE sd_core juce::juce_audio_formats juce::juce_audio_basics juce::juce_core
    juce::juce_recommended_config_flags)
  if(UNIX)
    target_link_libraries(sd_tests PRIVATE ${CMAKE_DL_LIBS} pthread)
  endif()
  add_test(NAME sd_tests COMMAND sd_tests --all)
endif()

if(SD_BUILD_PLUGIN)
  add_subdirectory(plugin)
  set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/core/src/SrcAvx.cpp DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/plugin
    PROPERTIES COMPILE_OPTIONS "${SD_AVX_FLAG}")
endif()
