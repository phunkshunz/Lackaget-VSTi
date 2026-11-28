cmake_minimum_required(VERSION 3.22)

project(LACKAGET VERSION 2.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Windows: bygg in C++-runtime i pluginet, så att köparen inte behöver installera något extra
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# JUCE hämtas automatiskt vid bygget (eller från JUCE_DIR om den finns lokalt)
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory(${JUCE_DIR} juce)
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(JUCE)
endif()

# LÄCKAGET 2 (SLIRA-motorn) är en effekt med MIDI in (en hållen not = LÅS).
# Filnamnet är LACKAGET (utan Ä) så att det funkar överallt. I pluginet heter den LÄCKAGET.
set(PHZ_EXTRA_FORMATS "")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(PHZ_EXTRA_FORMATS LV2)
endif()

option(LACKAGET_DEMO "Bygg demoversionen" OFF)
if(LACKAGET_DEMO)
    set(LK_PRODUCT "LACKAGET-DEMO")
    set(LK_BUNDLE "com.phunkshunz.lackagetdemo")
    set(LK_CODE Lkdm)
    set(LK_LV2 "https://phunkshunz.github.io/lv2/LackagetDemo")
else()
    set(LK_PRODUCT "LACKAGET")
    set(LK_BUNDLE "com.phunkshunz.lackaget")
    set(LK_CODE Lkgt)
    set(LK_LV2 "https://phunkshunz.github.io/lv2/Lackaget")
endif()

juce_add_plugin(Lackaget
    COMPANY_NAME "phunkshunz"
    PRODUCT_NAME "${LK_PRODUCT}"
    BUNDLE_ID "${LK_BUNDLE}"
    PLUGIN_MANUFACTURER_CODE Phnk
    PLUGIN_CODE ${LK_CODE}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics Modulation
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    LV2URI "${LK_LV2}"
    FORMATS VST3 AU Standalone ${PHZ_EXTRA_FORMATS})

set(LK_SOURCES src/PluginProcessor.cpp src/PluginEditor.cpp)
set(LK_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)

target_sources(Lackaget PRIVATE ${LK_SOURCES})
target_include_directories(Lackaget PRIVATE src)
target_compile_definitions(Lackaget PUBLIC ${LK_DEFS})
if(LACKAGET_DEMO)
    target_compile_definitions(Lackaget PUBLIC LACKAGET_DEMO=1)
endif()
target_link_libraries(Lackaget
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(MSVC)
    target_compile_options(Lackaget PRIVATE /utf-8 /bigobj)
endif()

# Lokalt Linux-bygge utan ljudkort och X-tillägg (används bara i testmiljön, aldrig i Actions)
option(LACKAGET_MINIMAL_LINUX "Bygg utan ALSA/JACK och X-tillägg" OFF)
set(LK_MINIMAL_DEFS "")
if(LACKAGET_MINIMAL_LINUX)
    set(LK_MINIMAL_DEFS JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0
        JUCE_USE_XCURSOR=0 JUCE_USE_XRENDER=0 JUCE_USE_XSHM=0)
    target_compile_definitions(Lackaget PUBLIC ${LK_MINIMAL_DEFS})
endif()

# Tester: cmake -B build -DLACKAGET_TESTS=ON
option(LACKAGET_TESTS "Bygg LÄCKAGET-testverktygen" OFF)
if(LACKAGET_TESTS)
    set(LK_TEST_DEFS ${LK_DEFS} ${LK_MINIMAL_DEFS} LACKAGET_TEST_UNLOCKED=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    if(LACKAGET_DEMO)
        list(APPEND LK_TEST_DEFS LACKAGET_DEMO=1)
    endif()
    function(lackaget_tool name src)
        juce_add_console_app(${name} PRODUCT_NAME "${name}")
        target_sources(${name} PRIVATE ${src} ${LK_SOURCES})
        target_include_directories(${name} PRIVATE src tests)
        target_compile_definitions(${name} PRIVATE ${LK_TEST_DEFS})
        target_link_libraries(${name} PRIVATE juce::juce_audio_utils juce::juce_dsp
            PUBLIC juce::juce_recommended_config_flags)
        if(MSVC)
            target_compile_options(${name} PRIVATE /utf-8 /bigobj)
        endif()
    endfunction()
    lackaget_tool(LackagetTest tests/plugin_test.cpp)
    lackaget_tool(LackagetSnapshot tests/gui_snapshot.cpp)   # panelen till PNG utan fönster
endif()
