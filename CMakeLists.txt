CMAKE_MINIMUM_REQUIRED(VERSION 3.10 FATAL_ERROR)

SET(target "plc-rte")
PROJECT(${target} VERSION "0.0.1" DESCRIPTION "this is PLC runtime environment" LANGUAGES ASM C CXX)

SET(CMAKE_C_COMPILER arm-none-linux-gnueabi-gcc)
SET(CMAKE_CXX_COMPILER arm-none-linux-gnueabi-g++)
SET(CMAKE_ASM_COMPILER arm-none-linux-gnueabi-gcc)
SET(CMAKE_LINKER arm-none-linux-gnueabi-ld)
SET(CMAKE_OBJCOPY arm-none-linux-gnueabi-objcopy)
SET(CMAKE_OBJDUMP arm-none-linux-gnueabi-objdump)
SET(CMAKE_SIZE arm-none-linux-gnueabi-size)
SET(CMAKE_GDB arm-none-linux-gnueabi-gdb)
#SET(CMAKE_C_FLAGS "-m32")

SET(plc_includes "")    
SET(plc_srcs "")
SET(plc_asms "")
SET(plc_compile_flags "")
SET(plc_link_flags "")

FILE(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/out")
SET(plc_exe_out_path "${PROJECT_BINARY_DIR}/out")

FILE(GLOB tmp_src ${PROJECT_SOURCE_DIR}/*.c)
FILE(GLOB nanopb_src ${PROJECT_SOURCE_DIR}/3rdparty/nanopb/*.c)
LIST(APPEND plc_srcs ${tmp_src})
LIST(APPEND plc_srcs ${nanopb_src})

LIST(APPEND plc_includes ${PROJECT_SOURCE_DIR})
LIST(APPEND plc_includes "${PROJECT_SOURCE_DIR}/lib/C")
LIST(APPEND plc_includes "${PROJECT_SOURCE_DIR}/3rdparty/nanopb/")

LIST(APPEND plc_compile_flags "-Werror" "-std=c99")
LIST(APPEND plc_link_flags "-lpthread -lrt")
ADD_DEFINITIONS(-D_GNU_SOURCE)

LINK_DIRECTORIES(${PROJECT_SOURCE_DIR})

ADD_COMPILE_OPTIONS(${plc_compile_flags})
SET(CMAKE_EXE_LINKER_FLAGS ${plc_link_flags})
INCLUDE_DIRECTORIES(${plc_includes})
ADD_EXECUTABLE(${target}.elf ${plc_asms} ${plc_srcs})
TARGET_LINK_LIBRARIES(${target}.elf pthread dl)
