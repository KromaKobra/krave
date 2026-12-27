# krave_core: audio decoding, frequency analysis and tool discovery.
#
# Deliberately links Qt6::Core only -- no GUI, no QML. That keeps the unit tests
# fast and headless, and lets the export path reuse the analysis code without
# dragging in the scene graph.
add_library(krave_core STATIC
    AudioBuffer.h        AudioBuffer.cpp
    AudioDecoder.h       AudioDecoder.cpp
    Equalizer.h          Equalizer.cpp
    Fft.h                Fft.cpp
    FfmpegLocator.h      FfmpegLocator.cpp
    H264Encoder.h        H264Encoder.cpp
    Limiter.h            Limiter.cpp
    PhaseMorph.h         PhaseMorph.cpp
    RemixSettings.h
    Remixer.h            Remixer.cpp
    Resampler.h          Resampler.cpp
    SpectrumAnalyzer.h   SpectrumAnalyzer.cpp
    TimeStretch.h        TimeStretch.cpp
)

# What goes over every sample of the track, compiled for speed in a debug build too. That is the
# build scripts/build.sh makes by default, and without this a remix takes ten times as long in it.
if(MSVC)
    set(core_fast /O2 /Ob2)
    # /RTC1, which a debug build has, cannot be combined with /O2.
    string(REGEX REPLACE "/RTC[1csu]+" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
else()
    set(core_fast -O3)
endif()
set_source_files_properties(
    AudioBuffer.cpp Equalizer.cpp Fft.cpp Limiter.cpp PhaseMorph.cpp Remixer.cpp Resampler.cpp
    TimeStretch.cpp
    PROPERTIES COMPILE_OPTIONS "${core_fast}")

target_include_directories(krave_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# SYSTEM, so that our warnings are about our code.
target_include_directories(krave_core SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/signalsmith)

target_link_libraries(krave_core PUBLIC Qt6::Core Qt6::Concurrent)

set_target_properties(krave_core PROPERTIES AUTOMOC ON)
