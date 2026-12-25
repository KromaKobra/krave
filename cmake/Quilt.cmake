# Quilt: the UI kit the whole editor is drawn with. Gives the targets Quilt::Quilt and
# Quilt::Themes::Quilt, from the first of these that applies:
#
#   1. a checkout you are working on:  -DFETCHCONTENT_SOURCE_DIR_QUILT=../quilt
#   2. a Quilt already on CMAKE_PREFIX_PATH (an unpacked release, or your own package)
#   3. the compiled release, downloaded, when it was built for exactly this Qt
#   4. the same version's source, built along with Krave
#
# 3 and 4 are the same Quilt. The release saves about twenty seconds of compiling, but its
# libraries hold QML compiled against one Qt's private API, so they fit that Qt and no
# other -- which is why 4 has to exist. -DKRAVE_QUILT=source skips 2 and 3.
#
# To move to another version: change every value in this block, from the release's
# SHA256SUMS and `git rev-parse vX.Y.Z^{commit}`, the pin in packaging/nix/package.nix, and the
# Qt in packaging/linux/Containerfile.
set(quilt_version 1.1.0)
set(quilt_commit  0fc0da32c2e6676c1e32fe8d0a6f6ce28efb425a)
set(quilt_qt      6.12.1)
set(quilt_sha256_linux-x86_64 f56c8a2f4a36ab7cfcf5f28a1208ea4796f9fa90338f512f63bc3ccd4e256586)
set(quilt_sha256_windows-x64  4b93a063d1968b7f066e10eee9e934160a9ae2fe3e570e675bbbc3ac51bcb815)

set(KRAVE_QUILT "auto" CACHE STRING "Where Quilt comes from: auto, or source to always compile it")
set_property(CACHE KRAVE_QUILT PROPERTY STRINGS auto source)

include(FetchContent)

# Give unpacked files the time they were unpacked, so a new version is rebuilt.
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

if(KRAVE_QUILT STREQUAL "auto" AND NOT FETCHCONTENT_SOURCE_DIR_QUILT)
    find_package(Quilt ${quilt_version} CONFIG QUIET)

    # Which of the release's archives fits this machine, if either does. The Windows one is
    # MSVC's; the Linux one is GCC's, which Clang links too.
    set(quilt_platform "")
    if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
        if(MSVC)
            set(quilt_platform windows-x64)
        elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            set(quilt_platform linux-x86_64)
        endif()
    endif()

    if(NOT Quilt_FOUND AND quilt_platform AND Qt6_VERSION VERSION_EQUAL quilt_qt)
        FetchContent_Declare(quilt_release
            URL "https://github.com/KromaKobra/quilt/releases/download/v${quilt_version}/quilt-${quilt_version}-qt${quilt_qt}-${quilt_platform}.zip"
            URL_HASH SHA256=${quilt_sha256_${quilt_platform}}
            DOWNLOAD_NO_EXTRACT FALSE)
        # The archive has no CMakeLists.txt, so this only downloads and unpacks it.
        FetchContent_MakeAvailable(quilt_release)
        find_package(Quilt ${quilt_version} CONFIG REQUIRED
            PATHS "${quilt_release_SOURCE_DIR}" NO_DEFAULT_PATH)
    endif()
endif()

if(Quilt_FOUND)
    message(STATUS "Quilt ${Quilt_VERSION}: compiled, from ${Quilt_DIR}")
else()
    FetchContent_Declare(Quilt
        GIT_REPOSITORY https://github.com/KromaKobra/quilt.git
        GIT_TAG ${quilt_commit})
    FetchContent_MakeAvailable(Quilt)
    message(STATUS "Quilt ${quilt_version}: from source, in ${quilt_SOURCE_DIR}")
endif()
