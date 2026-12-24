cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()

project(TextureLab VERSION 0.3.0 LANGUAGES C CXX)
add_compile_definitions(BNW_VERSION_STRING="${PROJECT_VERSION}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(BNW_BUILD_TOOLS "Build the developer tools (editor snapshot, offline renderer, engine checks)" OFF)

# ---------------------------------------------------------------- the engine (plain C++, no JUCE)
add_library(bnw_engine STATIC Source/engine/Render.cpp Source/engine/Fx.cpp)
target_include_directories(bnw_engine PUBLIC Source)
set_target_properties(bnw_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
# relaxed maths: nothing in the engine depends on NaNs or exact rounding, and it is about a third faster
target_compile_options(bnw_engine PRIVATE -O3 -ffast-math)

# ---------------------------------------------------------------- the plugin
if(DEFINED BNW_JUCE_PATH)
    add_subdirectory(${BNW_JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.6 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(BNW_FORMATS AU VST3)
else()
    set(BNW_FORMATS VST3)
endif()

juce_add_binary_data(BNWAssets SOURCES Resources/DMSans-Medium.ttf Resources/DMSans-SemiBold.ttf Resources/DMSans-Bold.ttf Resources/Pegasus.svg)

juce_add_plugin(TextureLab
    COMPANY_NAME "Sound Aquarium"
    COMPANY_WEBSITE ""
    BUNDLE_ID com.soundaquarium.texturelab
    PLUGIN_MANUFACTURER_CODE SqAu
    PLUGIN_CODE BnWd   # from its first name, Brave New Worlds: kept so sessions made with it still open
    FORMATS ${BNW_FORMATS}
    PRODUCT_NAME "Texture Lab"
    DESCRIPTION "Risers and textures grown from a chord"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    AU_MAIN_TYPE kAudioUnitType_Effect
    VST3_CATEGORIES Fx Generator
    COPY_PLUGIN_AFTER_BUILD FALSE)

set(BNW_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/RenderFarm.cpp Source/ui/Theme.cpp Source/ui/Widgets.cpp Source/ui/Face.cpp)
set(BNW_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

target_sources(TextureLab PRIVATE ${BNW_SOURCES})
target_include_directories(TextureLab PRIVATE Source)
target_compile_definitions(TextureLab PUBLIC ${BNW_DEFS})
# the source puts short statements on one line, which this warning mistakes for a slip
set(BNW_QUIET $<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-Wno-misleading-indentation>)
target_compile_options(TextureLab PRIVATE ${BNW_QUIET})
target_link_libraries(TextureLab
    PRIVATE BNWAssets bnw_engine juce::juce_audio_utils
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

if(BNW_BUILD_TOOLS)
    # renders the editor to PNG and works its controls (run under xvfb-run on a headless box)
    juce_add_console_app(BNWSnapshot PRODUCT_NAME "BNWSnapshot")
    target_sources(BNWSnapshot PRIVATE Tests/Snapshot.cpp ${BNW_SOURCES})
    target_include_directories(BNWSnapshot PRIVATE Source)
    target_compile_definitions(BNWSnapshot PRIVATE ${BNW_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_compile_options(BNWSnapshot PRIVATE ${BNW_QUIET})
    target_link_libraries(BNWSnapshot PRIVATE BNWAssets bnw_engine juce::juce_audio_utils juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    # random use with audio on its own thread
    juce_add_console_app(BNWStress PRODUCT_NAME "BNWStress")
    target_sources(BNWStress PRIVATE Tests/Stress.cpp ${BNW_SOURCES})
    target_include_directories(BNWStress PRIVATE Source)
    target_compile_definitions(BNWStress PRIVATE ${BNW_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_compile_options(BNWStress PRIVATE ${BNW_QUIET})
    target_link_libraries(BNWStress PRIVATE BNWAssets bnw_engine juce::juce_audio_utils juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
    add_executable(bnw_render Tools/bnw_render.cpp)
    target_compile_options(bnw_render PRIVATE -O3 -ffast-math)
    add_executable(engine_checks Tests/engine_checks.cpp)
    target_compile_options(engine_checks PRIVATE -O3 -ffast-math)
    add_executable(fx_checks Tests/fx_checks.cpp Source/engine/Fx.cpp)
    target_compile_options(fx_checks PRIVATE -O3 -ffast-math)
endif()
