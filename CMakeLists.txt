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
# 2. dawn_core (MPL-2.0, C++23 DSP Engine + RNNoise/VAD + JSON Config + Audio)
# ============================================================================
add_library(dawn_core STATIC
    src/core/audio_host.cpp
)
target_include_directories(dawn_core PUBLIC
    src
    third_party
    third_party/signalsmith-stretch
    third_party/miniaudio
)
target_link_libraries(dawn_core PUBLIC rnnoise)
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
)

# cmake --workflow --preset release
