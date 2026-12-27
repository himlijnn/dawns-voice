# SPDX-License-Identifier: MPL-2.0
cmake_minimum_required(VERSION 3.25)
project(dawns-voice VERSION 1.0.0 LANGUAGES C CXX)

set(DAWN_APP_VERSION "${PROJECT_VERSION}" CACHE STRING "Application version string")
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)" _ver_match "${DAWN_APP_VERSION}")
if(_ver_match)
    set(DAWN_VER_MAJOR "${CMAKE_MATCH_1}")
    set(DAWN_VER_MINOR "${CMAKE_MATCH_2}")
    set(DAWN_VER_PATCH "${CMAKE_MATCH_3}")
else()
    set(DAWN_VER_MAJOR "${PROJECT_VERSION_MAJOR}")
    set(DAWN_VER_MINOR "${PROJECT_VERSION_MINOR}")
    set(DAWN_VER_PATCH "${PROJECT_VERSION_PATCH}")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

set(DAWN_RELEASE_CXX_FLAGS
    -O3
    -fno-ident
    -fno-exceptions
    -fno-rtti
    -fno-unwind-tables
    -fno-asynchronous-unwind-tables
    -ffunction-sections
    -fdata-sections
    -fno-threadsafe-statics
)

set(DAWN_RELEASE_C_FLAGS
    -O3
    -fno-ident
    -ffunction-sections
    -fdata-sections
)

# ============================================================================
# 1. RNNoise (BSD-3-Clause, pure C static library with embedded weights)
# ============================================================================
add_library(rnnoise STATIC
    third_party/rnnoise/src/celt_lpc.c
    third_party/rnnoise/src/denoise.c
    third_party/rnnoise/src/kiss_fft.c
    third_party/rnnoise/src/pitch.c
    third_party/rnnoise/src/rnn.c
    third_party/rnnoise/src/rnn_data.c
    third_party/rnnoise/src/rnn_reader.c
)
target_include_directories(rnnoise PUBLIC
    third_party/rnnoise/include
    third_party/rnnoise/src
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(rnnoise PRIVATE -w "$<$<CONFIG:Release>:${DAWN_RELEASE_C_FLAGS}>")
endif()

# ============================================================================
# 1b. Lightweight Audio Encoders (OGG/Vorbis BSD-3, FLAC BSD-3, Shine LGPL-2)
# ============================================================================
add_library(ogg STATIC
    third_party/ogg/src/bitwise.c
    third_party/ogg/src/framing.c
)
target_include_directories(ogg PUBLIC
    third_party/ogg/include
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ogg PRIVATE -w "$<$<CONFIG:Release>:${DAWN_RELEASE_C_FLAGS}>")
endif()

add_library(vorbisenc_static STATIC
    third_party/vorbis/lib/mdct.c
    third_party/vorbis/lib/smallft.c
    third_party/vorbis/lib/block.c
    third_party/vorbis/lib/envelope.c
    third_party/vorbis/lib/window.c
    third_party/vorbis/lib/lsp.c
    third_party/vorbis/lib/lpc.c
    third_party/vorbis/lib/analysis.c
    third_party/vorbis/lib/synthesis.c
    third_party/vorbis/lib/psy.c
    third_party/vorbis/lib/info.c
    third_party/vorbis/lib/floor1.c
    third_party/vorbis/lib/floor0.c
    third_party/vorbis/lib/res0.c
    third_party/vorbis/lib/mapping0.c
    third_party/vorbis/lib/registry.c
    third_party/vorbis/lib/codebook.c
    third_party/vorbis/lib/sharedbook.c
    third_party/vorbis/lib/lookup.c
    third_party/vorbis/lib/bitrate.c
    third_party/vorbis/lib/vorbisenc.c
)
target_include_directories(vorbisenc_static PUBLIC
    third_party/vorbis/include
    PRIVATE
    third_party/vorbis/lib
)
target_link_libraries(vorbisenc_static PUBLIC ogg)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(vorbisenc_static PRIVATE -w "$<$<CONFIG:Release>:${DAWN_RELEASE_C_FLAGS}>")
endif()

# libFLAC (BSD-3-Clause, static)
set(BUILD_CXXLIBS OFF CACHE BOOL "" FORCE)
set(BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(INSTALL_MANPAGES OFF CACHE BOOL "" FORCE)
set(INSTALL_PKGCONFIG_MODULES OFF CACHE BOOL "" FORCE)
set(INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(WITH_OGG OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(ENABLE_MULTITHREADING OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/flac EXCLUDE_FROM_ALL)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang" AND TARGET FLAC)
    target_compile_options(FLAC PRIVATE -w)
endif()

# Shine MP3 encoder (LGPL-2.0, built as a shared library for LGPL compliance)
add_library(shine SHARED
    third_party/shine/src/lib/bitstream.c
    third_party/shine/src/lib/huffman.c
    third_party/shine/src/lib/info.c
    third_party/shine/src/lib/kernels.c
    third_party/shine/src/lib/kernels_arm.c
    third_party/shine/src/lib/kernels_x86.c
    third_party/shine/src/lib/l3bitstream.c
    third_party/shine/src/lib/l3loop.c
    third_party/shine/src/lib/l3mdct.c
    third_party/shine/src/lib/l3subband.c
    third_party/shine/src/lib/layer3.c
    third_party/shine/src/lib/precomputed_tables.c
    third_party/shine/src/lib/psy.c
    third_party/shine/src/lib/resample.c
    third_party/shine/src/lib/reservoir.c
    third_party/shine/src/lib/tables.c
)
target_include_directories(shine PUBLIC third_party/shine/src/lib)
set_target_properties(shine PROPERTIES
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    C_VISIBILITY_PRESET default
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)
if(WIN32)
    set_target_properties(shine PROPERTIES PREFIX "")
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(shine PRIVATE -w "$<$<CONFIG:Release>:${DAWN_RELEASE_C_FLAGS}>")
endif()
if(UNIX AND NOT APPLE)
    target_link_libraries(shine PRIVATE m)
endif()

# ============================================================================
# 2. dawn_core (MPL-2.0, C++23 DSP Engine + RNNoise/VAD + JSON Config + Audio)
# ============================================================================
add_library(dawn_core STATIC
    src/core/audio_host.cpp
    third_party/stb/stb_vorbis.c
)
target_include_directories(dawn_core PUBLIC
    src
    third_party
    third_party/signalsmith-stretch
    third_party/miniaudio
    third_party/stb
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    set_source_files_properties(third_party/stb/stb_vorbis.c PROPERTIES
        COMPILE_OPTIONS "-w;$<$<CONFIG:Release>:-O3;-fno-ident;-ffunction-sections;-fdata-sections>"
    )
endif()
target_link_libraries(dawn_core PUBLIC rnnoise ogg vorbisenc_static FLAC::FLAC shine)
if(WIN32)
    target_link_libraries(dawn_core PUBLIC ole32 winmm)
elseif(APPLE)
    target_link_libraries(dawn_core PUBLIC "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation")
else()
    target_link_libraries(dawn_core PUBLIC pthread dl m)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(dawn_core PRIVATE
        -Wall -Wextra -Wno-unused-parameter
        "$<$<CONFIG:Release>:${DAWN_RELEASE_CXX_FLAGS}>"
    )
endif()

# ============================================================================
# 3. DawnsVoice Native Qt 6 Desktop Application
# ============================================================================
find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

if(WIN32)
    set(DAWN_ICO_PATH "${CMAKE_SOURCE_DIR}/assets/icon.ico")
    configure_file(
        "${CMAKE_SOURCE_DIR}/src/platform/app.rc.in"
        "${CMAKE_BINARY_DIR}/app.rc"
        @ONLY
    )
    add_executable(dawns-voice WIN32 src/main.cpp "${CMAKE_BINARY_DIR}/app.rc")
elseif(APPLE)
    add_executable(dawns-voice MACOSX_BUNDLE src/main.cpp)
    set_target_properties(dawns-voice PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Dawn's Voice"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.dawnsvoice.app"
        MACOSX_BUNDLE_INFO_STRING "Dawn's Voice Real-Time Open-Source Voice Changer"
    )
else()
    add_executable(dawns-voice src/main.cpp)
endif()

qt_add_resources(dawns-voice "app_resources"
    PREFIX "/"
    BASE "assets"
    FILES
    assets/icon.ico
    assets/icon_alt.png
    assets/lock.ogg
)

target_link_libraries(dawns-voice PRIVATE dawn_core Qt6::Widgets)
target_compile_definitions(dawns-voice PRIVATE
    DAWN_APP_VERSION="${DAWN_APP_VERSION}"
    DAWN_VER_MAJOR=${DAWN_VER_MAJOR}
    DAWN_VER_MINOR=${DAWN_VER_MINOR}
    DAWN_VER_PATCH=${DAWN_VER_PATCH}
)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(dawns-voice PRIVATE
        -Wall -Wextra -Wno-unused-parameter
        "$<$<CONFIG:Release>:-O3;-ffunction-sections;-fdata-sections;-fno-ident>"
    )
    if(APPLE)
        target_link_options(dawns-voice PRIVATE "$<$<CONFIG:Release>:-Wl,-dead_strip>")
    elseif(WIN32)
        target_link_options(dawns-voice PRIVATE
            "$<$<CONFIG:Release>:-Wl,-s;-Wl,--gc-sections;-Wl,--nxcompat;-Wl,--dynamicbase>"
        )
    else()
        target_link_options(dawns-voice PRIVATE "$<$<CONFIG:Release>:-Wl,-s;-Wl,--gc-sections>")
    endif()
endif()

set_target_properties(dawns-voice PROPERTIES
    OUTPUT_NAME "DawnsVoice"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN"
)
if(APPLE)
    set_target_properties(dawns-voice PROPERTIES
        BUILD_RPATH "@executable_path;@executable_path/../Frameworks"
        INSTALL_RPATH "@executable_path;@executable_path/../Frameworks"
    )
endif()

# cmake --workflow --preset release
