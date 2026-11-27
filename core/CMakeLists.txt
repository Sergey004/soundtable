cmake_minimum_required(VERSION 3.20)

# Core JUCE application

if(NOT EXISTS "${JUCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found ${JUCE_DIR}. Download submodules: git submodule update --init --recursive")
endif()

add_subdirectory(${JUCE_DIR} JUCE-build)

# System dependencies (Linux-specific)
if(UNIX AND NOT APPLE)
    # JUCE module dependencies as documented in docs/Linux Dependencies.md
    # juce_audio_devices, juce_audio_processors, juce_core, juce_graphics,
    # juce_gui_basics, juce_gui_extra

    # libcurl4-openssl-dev (juce_core / JUCE_USE_CURL)
    find_package(CURL REQUIRED)

    # Remaining libraries via pkg-config
    find_package(PkgConfig REQUIRED)

    set(SOUNDTABLE_JUCE_PKG_DEPS
        alsa            # libasound2-dev
        jack            # libjack-jackd2-dev
        freetype2       # libfreetype-dev / libfreetype6-dev
        fontconfig      # libfontconfig1-dev
        x11             # libx11-dev
        xcomposite      # libxcomposite-dev
        xcursor         # libxcursor-dev
        xext            # libxext-dev
        xinerama        # libxinerama-dev
        xrandr          # libxrandr-dev
        xrender         # libxrender-dev
    )

    foreach(dep IN LISTS SOUNDTABLE_JUCE_PKG_DEPS)
        pkg_check_modules(${dep}_PKG REQUIRED ${dep})
    endforeach()

    # WebKit2GTK for juce_gui_extra (web browser component).
    # Optional: the app does not embed web views, so when webkit2gtk is not
    # available (NEEDS_WEB_BROWSER FALSE below) JUCE compiles its browser
    # stub and the dependency is dropped entirely.
    pkg_check_modules(WEBKIT2GTK_41 QUIET webkit2gtk-4.1)
    if(NOT WEBKIT2GTK_41_FOUND)
        # Fallback for older distros as per JUCE docs
        pkg_check_modules(WEBKIT2GTK_40 QUIET webkit2gtk-4.0)
    endif()

    # FluidSynth for SoundFont2 support in Sampleplay modules.
    pkg_check_modules(FLUIDSYNTH REQUIRED fluidsynth)

    # libzip for RTZ (ZIP archive) support in ReactableRtzLoader.
    pkg_check_modules(LIBZIP REQUIRED libzip)
endif()

# Windows: FluidSynth from a local SDK directory (include/ + lib/fluidsynth.lib
# + bin/*.dll), e.g. the official FluidSynth release zip for win10-x64.
# SampleplaySynth unconditionally includes <fluidsynth.h>, so the SDK is
# required to build the core app on Windows.
if(WIN32)
    set(SOUNDTABLE_FLUIDSYNTH_SDK
        "${CMAKE_SOURCE_DIR}/external/fluidsynth-win64"
        CACHE PATH "Directory with the FluidSynth Windows SDK (include/, lib/, bin/)")
    find_path(SOUNDTABLE_FLUIDSYNTH_INCLUDE_DIR
        fluidsynth.h
        HINTS "${SOUNDTABLE_FLUIDSYNTH_SDK}/include")
    find_library(SOUNDTABLE_FLUIDSYNTH_LIBRARY
        NAMES fluidsynth libfluidsynth fluidsynth-2 libfluidsynth-2
              fluidsynth-3 libfluidsynth-3
        HINTS "${SOUNDTABLE_FLUIDSYNTH_SDK}/lib" "${SOUNDTABLE_FLUIDSYNTH_SDK}/bin")
    find_file(SOUNDTABLE_FLUIDSYNTH_DLL
        NAMES fluidsynth-3.dll fluidsynth-2.dll fluidsynth.dll
              libfluidsynth-3.dll libfluidsynth-2.dll libfluidsynth.dll
        HINTS "${SOUNDTABLE_FLUIDSYNTH_SDK}/bin" "${SOUNDTABLE_FLUIDSYNTH_SDK}/lib")
    if(NOT SOUNDTABLE_FLUIDSYNTH_INCLUDE_DIR OR NOT SOUNDTABLE_FLUIDSYNTH_LIBRARY)
        message(FATAL_ERROR
            "FluidSynth Windows SDK not found in ${SOUNDTABLE_FLUIDSYNTH_SDK}. "
            "Download the official FluidSynth win10-x64 release zip and extract "
            "it to that directory (or pass -DSOUNDTABLE_FLUIDSYNTH_SDK=<path>).")
    endif()
    message(STATUS "FluidSynth (Windows SDK): ${SOUNDTABLE_FLUIDSYNTH_LIBRARY}")
endif()

# Librería de dominio (modelo de escena, módulos, etc.)

file(GLOB_RECURSE SOUNDTABLE_CORE_LIB_SOURCES CONFIGURE_DEPENDS
    src/core/*.cpp
    src/core/*.h
)

add_library(soundtable-core-lib STATIC
    ${SOUNDTABLE_CORE_LIB_SOURCES}
)

target_include_directories(soundtable-core-lib
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_BINARY_DIR}/generated
        $<$<AND:$<BOOL:${FLUIDSYNTH_FOUND}>,$<PLATFORM_ID:Linux>>:${FLUIDSYNTH_INCLUDE_DIRS}>
        $<$<PLATFORM_ID:Windows>:${SOUNDTABLE_FLUIDSYNTH_INCLUDE_DIR}>
        $<$<BOOL:${LIBZIP_FOUND}>:${LIBZIP_INCLUDE_DIRS}>
)

if (MSVC)
    target_compile_options(soundtable-core-lib PRIVATE /W4 /permissive-)
else()
    target_compile_options(soundtable-core-lib PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

if(UNIX AND NOT APPLE)
    target_link_libraries(soundtable-core-lib
        PUBLIC
            ${FLUIDSYNTH_LIBRARIES}
            $<$<BOOL:${LIBZIP_FOUND}>:${LIBZIP_LIBRARIES}>
    )
endif()

if(WIN32)
    target_link_libraries(soundtable-core-lib
        PUBLIC
            ${SOUNDTABLE_FLUIDSYNTH_LIBRARY}
    )
endif()

target_compile_definitions(soundtable-core-lib
    PUBLIC
        $<$<BOOL:${LIBZIP_FOUND}>:SOUNDTABLE_HAVE_LIBZIP=1>
        # No web views are embedded: compile JUCE's browser stub so that
        # webkit2gtk headers are not required (NEEDS_WEB_BROWSER FALSE below).
        $<$<PLATFORM_ID:Linux>:JUCE_WEB_BROWSER=0>
)

# Conda/pkg-config library dirs are not on the default linker path; propagate
# them to all consumers (app and tests link soundtable-core-lib).
if(UNIX AND NOT APPLE)
    target_link_directories(soundtable-core-lib PUBLIC
        $<$<AND:$<BOOL:${FLUIDSYNTH_FOUND}>,$<PLATFORM_ID:Linux>>:${FLUIDSYNTH_LIBRARY_DIRS}>
        $<$<BOOL:${LIBZIP_FOUND}>:${LIBZIP_LIBRARY_DIRS}>
    )
endif()


# Aplicación JUCE principal

set(PROJECT_NAME soundtable-core)

juce_add_gui_app(${PROJECT_NAME}
    COMPANY_NAME "soundtable"
    PRODUCT_NAME "Soundtable"
    NEEDS_WEB_BROWSER FALSE
    ICON_BIG "${CMAKE_SOURCE_DIR}/resources/reactable-logo.png"
    ICON_SMALL "${CMAKE_SOURCE_DIR}/resources/reactable-logo.png"
)

juce_generate_juce_header(${PROJECT_NAME})

target_include_directories(${PROJECT_NAME}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_BINARY_DIR}/generated
        $<$<BOOL:${LIBZIP_FOUND}>:${LIBZIP_INCLUDE_DIRS}>
)

target_sources(${PROJECT_NAME}
    PRIVATE
        src/Main.cpp
        src/MainComponent.cpp
        src/MainComponent.h
        src/MainComponent_Paint.cpp
        src/MainComponent_Input.cpp
        src/MainComponent_Audio.cpp
        src/MainComponent_AudioRouting.cpp
        src/MainComponent_Atlas.cpp
        src/MainComponent_LoopFileBrowser.cpp
        src/MainComponent_LoopFileBrowser.h
        src/MainComponent_ModulePanelEnvelope.cpp
        src/ModulePalette.cpp
        src/MainComponent_ModulePanelEnvelope.h
        src/MainComponent_TextScroll.cpp
        src/MainComponent_TextScroll.h
        src/MainComponent_XYControl.cpp
        src/MainComponent_XYControl.h
        src/MainComponentHelpers.cpp
        src/MainComponentHelpers.h
        src/InteractionSystem.cpp
        src/InteractionSystem.h
        src/ResourceManager.cpp
        src/ResourceManager.h
        src/SoundtableLookAndFeel.cpp
        src/AudioEngine.cpp
        src/AudioEngine.h
        src/TrackingOscReceiver.cpp
        src/TrackingOscReceiver.h
)

juce_add_binary_data(soundtable-core-assets
    SOURCES
        "${CMAKE_SOURCE_DIR}/resources/reactable-logo.png"
)

if (MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /permissive-)
else()
    # Para la app JUCE principal evitamos -Wconversion, ya que provoca
    # muchos avisos ruidosos en el código de terceros (JUCE/Harfbuzz).
    # Seguimos usando un nivel alto de warnings en la librería de dominio
    # soundtable-core-lib.
    target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(${PROJECT_NAME}
    PRIVATE
        soundtable-core-lib
        soundtable-core-assets
        juce::juce_gui_extra
        juce::juce_audio_utils
        juce::juce_audio_formats
        juce::juce_dsp
        juce::juce_osc
        # Linux GPU compositing path (OpenGLContext); Windows uses the
        # Direct2D backend that JUCE 8 enables by default.
        $<$<PLATFORM_ID:Linux>:juce::juce_opengl>
        $<$<PLATFORM_ID:FreeBSD>:juce::juce_opengl>
    $<$<AND:$<BOOL:${CURL_FOUND}>,$<PLATFORM_ID:Linux>>:CURL::libcurl>
    $<$<BOOL:${LIBZIP_FOUND}>:${LIBZIP_LIBRARIES}>
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# Windows: ship the FluidSynth runtime DLLs (fluidsynth + its bundled
# dependencies such as SDL3/sndfile) next to the executable.
if(WIN32 AND SOUNDTABLE_FLUIDSYNTH_DLL)
    file(GLOB SOUNDTABLE_FLUIDSYNTH_RUNTIME_DLLS
        "${SOUNDTABLE_FLUIDSYNTH_SDK}/bin/*.dll")
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${SOUNDTABLE_FLUIDSYNTH_RUNTIME_DLLS}
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
        COMMENT "Copying FluidSynth runtime DLLs")
endif()
