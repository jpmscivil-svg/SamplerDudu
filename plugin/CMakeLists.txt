# Sampler Dudu VST3. Identity is frozen from v0.1.0: company "Dudu", manufacturer code Dudu, plugin code SDud.
juce_add_plugin(SamplerDudu
  COMPANY_NAME "Dudu" PLUGIN_MANUFACTURER_CODE Dudu PLUGIN_CODE SDud
  FORMATS VST3 PRODUCT_NAME "Sampler Dudu" VERSION ${PROJECT_VERSION}
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Instrument Sampler Drum COPY_PLUGIN_AFTER_BUILD FALSE VST3_AUTO_MANIFEST FALSE)
target_sources(SamplerDudu PRIVATE src/Processor.cpp src/Editor.cpp src/Views.cpp src/Stats.cpp)
target_compile_definitions(SamplerDudu PUBLIC JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0 JUCE_STRICT_REFCOUNTEDPOINTER=1
  JUCE_FORCE_USE_LEGACY_PARAM_IDS=0 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=0)
target_link_libraries(SamplerDudu PRIVATE sd_core juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Test identity (isolated REAPER runs only): same code, different VST3 identity, plus test-only hooks
# (kit autoload from the M1 workspace, 64-sample sub-block timing, statistics log). Never shipped.
juce_add_plugin(SamplerDuduTest
  COMPANY_NAME "DuduTest" PLUGIN_MANUFACTURER_CODE Dutt PLUGIN_CODE SDtt
  FORMATS VST3 PRODUCT_NAME "Sampler Dudu Test" VERSION ${PROJECT_VERSION}
  IS_SYNTH TRUE NEEDS_MIDI_INPUT TRUE NEEDS_MIDI_OUTPUT FALSE IS_MIDI_EFFECT FALSE EDITOR_WANTS_KEYBOARD_FOCUS FALSE
  VST3_CATEGORIES Instrument Sampler Drum COPY_PLUGIN_AFTER_BUILD FALSE VST3_AUTO_MANIFEST FALSE)
target_sources(SamplerDuduTest PRIVATE src/Processor.cpp src/Editor.cpp src/Views.cpp src/Stats.cpp)
target_compile_definitions(SamplerDuduTest PUBLIC SD_TEST_BUILD=1 JUCE_VST3_EMULATE_MIDI_CC_WITH_PARAMETERS=0 JUCE_STRICT_REFCOUNTEDPOINTER=1
  JUCE_FORCE_USE_LEGACY_PARAM_IDS=0 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=0)
target_link_libraries(SamplerDuduTest PRIVATE sd_core juce::juce_audio_utils
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# Tools that drive the real AudioProcessor/editor. They reuse the plugin's compiled shared code (no second JUCE build).
function(sd_tool target)
  add_executable(${target} ${ARGN})
  target_compile_definitions(${target} PRIVATE $<TARGET_PROPERTY:SamplerDudu,COMPILE_DEFINITIONS> SD_TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data")
  target_include_directories(${target} PRIVATE $<TARGET_PROPERTY:SamplerDudu,INCLUDE_DIRECTORIES> ${CMAKE_SOURCE_DIR}/tests ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_features(${target} PRIVATE cxx_std_20)
  target_link_libraries(${target} PRIVATE SamplerDudu)
  if(MSVC)
    target_compile_options(${target} PRIVATE /bigobj)
  endif()
endfunction()
# Screenshot tool: renders the real editor offscreen at 840 / 1120 / 1680 px (methodology snapshot widths)
sd_tool(SamplerDuduShots src/Shots.cpp)
# Host harness: params, state, buses, lifecycle, RT checks on the real processor
sd_tool(SamplerDuduHostTests src/HostTests.cpp src/HostTestsV022.cpp src/HostTestsV023.cpp src/HostTestsV024.cpp src/HostTestsV025.cpp ${CMAKE_SOURCE_DIR}/tests/RtHooks.cpp ${CMAKE_SOURCE_DIR}/tests/TestMain.cpp ${CMAKE_SOURCE_DIR}/tests/TestUtil.cpp)

# WS-Q binary test host: hosts the BUILT bundle through JUCE's VST3 hosting (no plugin code linked). SD_VST3_BUNDLE=<path>
juce_add_console_app(SamplerDuduBinaryHost PRODUCT_NAME "SamplerDuduBinaryHost")
target_sources(SamplerDuduBinaryHost PRIVATE src/BinaryHost.cpp ${CMAKE_SOURCE_DIR}/tests/TestMain.cpp ${CMAKE_SOURCE_DIR}/tests/RtHooks.cpp ${CMAKE_SOURCE_DIR}/tests/TestUtil.cpp)
target_compile_definitions(SamplerDuduBinaryHost PRIVATE JUCE_PLUGINHOST_VST3=1 JUCE_STANDALONE_APPLICATION=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=0
  SD_TEST_DATA="${CMAKE_SOURCE_DIR}/tests/data")
target_include_directories(SamplerDuduBinaryHost PRIVATE ${CMAKE_SOURCE_DIR}/tests)
target_link_libraries(SamplerDuduBinaryHost PRIVATE sd_core juce::juce_audio_processors juce::juce_audio_utils juce::juce_recommended_config_flags)
if(MSVC)
  target_compile_options(SamplerDuduBinaryHost PRIVATE /bigobj)
endif()
