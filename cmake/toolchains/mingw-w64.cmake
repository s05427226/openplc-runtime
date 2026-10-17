# CMake toolchain file for the native (debuggable) Windows build.
#
# Usage:
#   cmake -S . -B build -G "MinGW Makefiles" \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw-w64.cmake \
#         -DCMAKE_BUILD_TYPE=Debug \
#         -DCMAKE_C_COMPILER=D:/Qt6/Tools/mingw810_32/bin/gcc.exe
#   cmake --build build
#
# Override the compiler path to point at any other MinGW-w64 / GCC install.

IF(NOT CMAKE_C_COMPILER)
    SET(CMAKE_C_COMPILER "D:/Qt6/Tools/mingw810_32/bin/gcc.exe"
        CACHE FILEPATH "MinGW-w64 C compiler")
ENDIF()

IF(NOT CMAKE_MAKE_PROGRAM)
    GET_FILENAME_COMPONENT(_mingw_bin ${CMAKE_C_COMPILER} DIRECTORY)
    SET(CMAKE_MAKE_PROGRAM "${_mingw_bin}/mingw32-make.exe"
        CACHE FILEPATH "MinGW make")
ENDIF()
