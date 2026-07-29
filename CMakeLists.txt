CMAKE_MINIMUM_REQUIRED(VERSION 3.10 FATAL_ERROR)

SET(target "plc-rte")
PROJECT(${target} VERSION "0.0.1" DESCRIPTION "this is PLC runtime environment" LANGUAGES ASM C)

SET(CMAKE_C_COMPILER gcc)
SET(CMAKE_ASM_COMPILER gcc)
SET(CMAKE_LINKER ld)
SET(CMAKE_OBJCOPY objcopy)
SET(CMAKE_OBJDUMP objdump)
SET(CMAKE_SIZE size)
SET(CMAKE_GDB gdb)
#SET(CMAKE_C_FLAGS "-m32")

# Set C99 standard
SET(CMAKE_C_STANDARD 99)
SET(CMAKE_C_STANDARD_REQUIRED ON)

SET(plc_includes "")
SET(plc_srcs "")
SET(plc_asms "")
SET(plc_compile_flags "")
SET(plc_link_flags "")
#ifdef _WIN32
SET(plc_link_flags "-lws2_32")
#endif

FILE(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/out")
SET(plc_exe_out_path "${PROJECT_BINARY_DIR}/out")

FILE(GLOB tmp_src ${PROJECT_SOURCE_DIR}/*.c)
FILE(GLOB nanopb_src ${PROJECT_SOURCE_DIR}/3rdparty/nanopb/*.c)
LIST(APPEND plc_srcs ${tmp_src})
LIST(APPEND plc_srcs ${nanopb_src})

LIST(APPEND plc_includes ${PROJECT_SOURCE_DIR})
LIST(APPEND plc_includes "${PROJECT_SOURCE_DIR}/lib/C")
LIST(APPEND plc_includes "${PROJECT_SOURCE_DIR}/3rdparty/nanopb/")

LIST(APPEND plc_compile_flags "-Werror")
ADD_DEFINITIONS(-D_GNU_SOURCE)

INCLUDE_DIRECTORIES(${plc_includes})
ADD_EXECUTABLE(${target}.elf ${plc_asms} ${plc_srcs})
target_link_libraries(${target}.elf ${plc_link_flags})
