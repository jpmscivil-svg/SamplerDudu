cmake_minimum_required(VERSION 3.22)
project(DuduProbe VERSION 0.0.4)
# M0 probes, v2 (production-toolchain re-test). JUCE location: -DJUCE_DIR=<path>; CI clones the pinned tag into ./JUCE
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../JUCE" CACHE PATH "JUCE source tree")
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # static CRT: no VC++ redistributable needed
endif()
add_subdirectory(${JUCE_DIR} juce)
# One function per build so the three X-02 variants share a plugin identity (same codes) but differ in params/outputs.
function(make_probe target product code variant outs ccemu bench)
  juce_add_plugin(${target}
    COMPANY_NAME "DuduTest" PLUGIN_MANUFACTURER_CODE Dutt PLUGIN_CODE ${code}
    FORMATS VST3 PRODUCT_NAME "${product}" VERSION ${PROJECT_VERSION}
    IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Instrument Sampler COPY_PLUGIN_AFTER_BUILD FALSE VST3_AUTO_MANIFEST FALSE)
  target_sources(${target} PRIVATE src/Probe.cpp)
  target_compile_definitions(${target} PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0 PROBE_VARIANT=${variant} PROBE_AUX=${outs} PROBE_BENCH=${bench}
    JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=${ccemu} PROBE_NAME="${product}")
  target_link_libraries(${target} PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
  if(MINGW)
    target_link_options(${target} PRIVATE -static -static-libgcc -static-libstdc++)
  endif()
endfunction()
# X-02 compatibility variants: same identity 'DPc1'
make_probe(ProbeCompatA "DuduProbe Compat" DPc1 1 0  0 0)
make_probe(ProbeCompatB "DuduProbe Compat" DPc1 2 16 0 0)
make_probe(ProbeCompatC "DuduProbe Compat" DPc1 3 16 0 0)
# Bench / lifecycle / MIDI probes
make_probe(ProbeBench   "DuduProbe Bench"  DPbn 0 16 0 1)
make_probe(ProbeBenchCC "DuduProbe BenchCC" DPbc 0 16 1 1)
juce_add_gui_app(DuduPortableProbe PRODUCT_NAME "DuduPortableProbe" VERSION 0.0.1)
target_sources(DuduPortableProbe PRIVATE src_app/Main.cpp)
target_compile_definitions(DuduPortableProbe PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_APPLICATION_NAME_STRING="DuduPortableProbe" JUCE_APPLICATION_VERSION_STRING="0.0.1")
target_link_libraries(DuduPortableProbe PRIVATE juce::juce_gui_basics PUBLIC juce::juce_recommended_config_flags)
