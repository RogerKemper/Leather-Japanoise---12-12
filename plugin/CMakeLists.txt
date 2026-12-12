# Leather Sound Module plugin (VST3). Use from the repository root:
#   cmake -S . -B build -DALM_BUILD_PLUGIN=ON            (downloads JUCE 8.0.4)
#   cmake -S . -B build -DALM_BUILD_PLUGIN=ON -DALM_JUCE_DIR=/path/to/JUCE   (use a local copy)
if(ALM_JUCE_DIR)
  add_subdirectory(${ALM_JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(juce)
endif()

juce_add_plugin(LeatherSoundModule
    COMPANY_NAME "ALM"
    PRODUCT_NAME "Leather Sound Module"
    PLUGIN_MANUFACTURER_CODE Almx
    PLUGIN_CODE Lsm1
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(LeatherSoundModule PRIVATE PluginProcessor.cpp PluginEditor.cpp)
target_include_directories(LeatherSoundModule SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_compile_definitions(LeatherSoundModule PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0 JUCE_STRICT_REFCOUNTEDPOINTER=1)
target_link_libraries(LeatherSoundModule PRIVATE
    juce::juce_audio_utils juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)

# headless test app (links the same plugin code)
juce_add_console_app(alm_plugin_test PRODUCT_NAME "alm_plugin_test")
target_sources(alm_plugin_test PRIVATE ../tests/plugin_test.cpp PluginProcessor.cpp PluginEditor.cpp)
target_include_directories(alm_plugin_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(alm_plugin_test SYSTEM PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_compile_definitions(alm_plugin_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(alm_plugin_test PRIVATE juce::juce_audio_utils
    juce::juce_recommended_config_flags)
