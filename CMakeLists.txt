cmake_minimum_required(VERSION 3.22)

project(MacroSix VERSION 1.0.5 LANGUAGES C CXX)

# Experimental looping video background ("Video" theme). Off by default:
# see docs/video-theme.md. Enabling it requires the packed frame blob from
# tools/pack-theme-video.ps1.
option(POLY_VIDEO_THEME "Build the experimental video background theme" OFF)

# Shared UI code. The subtree copy is used for normal clones; the sibling
# folder remains a fallback for the development checkout.
set(POLY_SHARED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared")
if (NOT EXISTS "${POLY_SHARED_DIR}/UiTheme.h")
    set(POLY_SHARED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shared")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    add_compile_options(/Zc:__cplusplus)
    add_compile_definitions(_USE_MATH_DEFINES)
endif()

add_subdirectory(vendor/JUCE)


# Plaits DSP, compiled at its native 48 kHz / 24-sample block size.
file(GLOB_RECURSE PLAITS_DSP_SOURCES CONFIGURE_DEPENDS
    vendor/eurorack/plaits/dsp/*.cc
)

add_library(plaits_dsp STATIC
    ${PLAITS_DSP_SOURCES}
    vendor/eurorack/plaits/resources.cc
    vendor/eurorack/stmlib/dsp/units.cc
    vendor/eurorack/stmlib/utils/random.cc
)

target_include_directories(plaits_dsp PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/vendor/eurorack
)

target_compile_definitions(plaits_dsp PUBLIC TEST)

if (MSVC)
    target_compile_options(plaits_dsp PRIVATE /W0 /bigobj)
endif()

file(GLOB_RECURSE MACROSIX_PRESET_FILES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/presets/*.xml")
if (MACROSIX_PRESET_FILES)
    # Embed the preset folder as one zip so subfolders (and duplicate file
    # names in different folders) survive the factory install.
    set(MACROSIX_PRESET_ZIP "${CMAKE_CURRENT_BINARY_DIR}/MacroSixPresets.zip")
    add_custom_command(
        OUTPUT ${MACROSIX_PRESET_ZIP}
        COMMAND ${CMAKE_COMMAND} -E tar cf ${MACROSIX_PRESET_ZIP} --format=zip .
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/presets"
        DEPENDS ${MACROSIX_PRESET_FILES}
        VERBATIM)
    add_custom_target(MacroSixPresetZip DEPENDS ${MACROSIX_PRESET_ZIP})
    juce_add_binary_data(MacroSixPresets SOURCES ${MACROSIX_PRESET_ZIP})
    add_dependencies(MacroSixPresets MacroSixPresetZip)
endif()

# Ping-pong frame blob for the experimental "Video" GUI theme. The theme is
# disabled by default; regenerate the blob with tools/pack-theme-video.ps1 and
# configure with -DPOLY_VIDEO_THEME=ON to build it in.
if (POLY_VIDEO_THEME)
    if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/theme/forest_960.bin")
        message(FATAL_ERROR
            "POLY_VIDEO_THEME=ON requires resources/theme/forest_960.bin. "
            "Run tools/pack-theme-video.ps1 first (see docs/video-theme.md).")
    endif()

    juce_add_binary_data(PlaitsThemeFrames
        NAMESPACE PlaitsTheme
        HEADER_NAME PlaitsThemeData.h
        SOURCES resources/theme/forest_960.bin
    )
endif()

juce_add_plugin(MacroSix
    COMPANY_NAME "studioBischof"
    PRODUCT_NAME "polyPlaits"
    VERSION ${PROJECT_VERSION}
    BUNDLE_ID "com.studiobischof.polyplaits"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Bjrn
    PLUGIN_CODE PPla
    FORMATS VST3 Standalone
    VST3_CATEGORIES "Instrument"
)

target_sources(MacroSix PRIVATE
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/MasterFx.cpp
)

target_include_directories(MacroSix PRIVATE
    src
    ${POLY_SHARED_DIR}
    vendor/eurorack
    vendor/sst-filters/include
    vendor/sst-basic-blocks/include
)

target_compile_definitions(MacroSix PRIVATE
    POLY_VERSION_STRING="${PROJECT_VERSION}"
    POLY_VIDEO_THEME=$<BOOL:${POLY_VIDEO_THEME}>
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0
    SIMDE_UNAVAILABLE=1
)

target_link_libraries(MacroSix PRIVATE
    MacroSixPresets
    plaits_dsp
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_audio_formats
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags
)

if (POLY_VIDEO_THEME)
    target_link_libraries(MacroSix PRIVATE PlaitsThemeFrames)
endif()

# Deploy the built VST3 bundle to the shared Bitwig scan folder after every build.
# The helper script renames a locked bundle aside (Windows keeps a loaded DLL
# usable via its renamed path), so a build still deploys while the DAW is open.
set(POLY_DEPLOY_VST3_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../VST3")
add_custom_command(TARGET MacroSix_VST3 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${POLY_DEPLOY_VST3_DIR}"
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/deploy-vst3.ps1"
            "${CMAKE_CURRENT_BINARY_DIR}/MacroSix_artefacts/$<CONFIG>/VST3/polyPlaits.vst3"
            "${POLY_DEPLOY_VST3_DIR}/polyPlaits.vst3"
    COMMENT "Deploying polyPlaits.vst3 -> ${POLY_DEPLOY_VST3_DIR}"
    VERBATIM)

# Offline render harness: plays a note through the processor and writes a WAV.
juce_add_console_app(MacroSixRender
    PRODUCT_NAME "MacroSixRender"
)

target_sources(MacroSixRender PRIVATE
    src/RenderTest.cpp
    src/PluginProcessor.cpp
    src/PluginEditor.cpp
    src/MasterFx.cpp
)

target_include_directories(MacroSixRender PRIVATE
    src
    ${POLY_SHARED_DIR}
    vendor/eurorack
    vendor/sst-filters/include
    vendor/sst-basic-blocks/include
)

target_compile_definitions(MacroSixRender PRIVATE
    POLY_VERSION_STRING="${PROJECT_VERSION}"
    POLY_VIDEO_THEME=$<BOOL:${POLY_VIDEO_THEME}>
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_REPORT_APP_USAGE=0
    SIMDE_UNAVAILABLE=1
)

target_link_libraries(MacroSixRender PRIVATE
    MacroSixPresets
    plaits_dsp
    juce::juce_audio_utils
    juce::juce_dsp
    juce::juce_audio_formats
    juce::juce_gui_extra
    juce::juce_recommended_config_flags
)

if (POLY_VIDEO_THEME)
    target_link_libraries(MacroSixRender PRIVATE PlaitsThemeFrames)
endif()
