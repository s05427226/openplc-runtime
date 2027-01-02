# Build a plc-rte user application (debug-enabled) as a loadable library.
#
# Usage:
#   cmake -G "MinGW Makefiles" -S tools/userapp -B build/userapp ^
#         -DAPP_NAME=userapp ^
#         -DST_FILE=<abs path to app.st> ^
#         -DMATIEC_PREFIX=<path to MatiEC> ^
#         -DC_SOURCES="file1.c;file2.c"        # optional hand-written C modules
#   cmake --build build/userapp
#
# iec2c is located from MATIEC_PREFIX (option or environment), an explicit
# -DIEC2C_EXE, or PATH. When MATIEC_PREFIX is not set, the standard library
# directory is derived from the compiler location when possible.
#
# Re-run cmake (or "cmake --build build/userapp --target regen") after
# editing the ST file / C sources: iec2c runs at configure time.
#
# Output: build/userapp/<APP_NAME>.dll  (+ app_stmts.h / app_stmts_loc.c,
# cfuncs.map) ready to download to the runtime. Copy as userapp.dll into the
# runtime working directory (build/out) for local testing.
#
# Pipeline:
#   1. iec2c -d <ST>          -> generated C code with __PLC_HOOK() calls +
#                                app_stmts.h / app_stmts_loc.c statement maps
#   2. nm scan                -> plc_dbg_cfuncs.c (C function breakpoint table)
#   3. gcc -shared            -> <APP_NAME>.dll (shim + generated + user code;
#                                user code compiled with -finstrument-functions)

cmake_minimum_required(VERSION 3.16)
project(plc_userapp C)

set(PLCRTE_ROOT   "${CMAKE_CURRENT_LIST_DIR}/../..")

set(MATIEC_PREFIX "$ENV{MATIEC_PREFIX}" CACHE PATH
    "MatiEC prefix containing lib/ (optional; can also be set in the environment)")
set(IEC2C_EXE "$ENV{IEC2C_EXE}" CACHE FILEPATH
    "iec2c compiler (optional; auto-discovered from MATIEC_PREFIX or PATH)")
set(APP_NAME  "userapp" CACHE STRING "Output library name (without extension)")
set(ST_FILE   ""        CACHE FILEPATH "ST source of the application")
set(C_SOURCES ""        CACHE STRING "Optional hand-written C sources (debuggable, semicolon separated)")

if(ST_FILE STREQUAL "")
  message(FATAL_ERROR "Set ST_FILE=<path to .st> to build a user application")
endif()
get_filename_component(ST_FILE "${ST_FILE}" ABSOLUTE)
if(NOT EXISTS "${ST_FILE}")
  message(FATAL_ERROR "ST file not found: ${ST_FILE}")
endif()

if(IEC2C_EXE STREQUAL "")
  if(MATIEC_PREFIX)
    find_program(_IEC2C_DISCOVERED NAMES iec2c iec2c.exe
      HINTS "${MATIEC_PREFIX}/build-cmake" "${MATIEC_PREFIX}/build"
            "${MATIEC_PREFIX}/bin" "${MATIEC_PREFIX}"
      NO_DEFAULT_PATH)
  endif()
  if(NOT _IEC2C_DISCOVERED)
    find_program(_IEC2C_DISCOVERED NAMES iec2c iec2c.exe)
  endif()
  if(_IEC2C_DISCOVERED)
    set(IEC2C_EXE "${_IEC2C_DISCOVERED}" CACHE FILEPATH
        "iec2c compiler (optional; auto-discovered from MATIEC_PREFIX or PATH)" FORCE)
  endif()
  unset(_IEC2C_DISCOVERED CACHE)
endif()

# Locate the MatiEC standard library passed as -I. An explicit MATIEC_PREFIX
# is authoritative; otherwise derive it from the compiler location.
set(_MATIEC_LIB_DIR "")
if(MATIEC_PREFIX)
  if(EXISTS "${MATIEC_PREFIX}/lib/standard_FB.txt")
    get_filename_component(_MATIEC_LIB_DIR "${MATIEC_PREFIX}/lib" ABSOLUTE)
  else()
    message(FATAL_ERROR "MATIEC_PREFIX does not contain lib/standard_FB.txt: ${MATIEC_PREFIX}")
  endif()
elseif(IEC2C_EXE)
  get_filename_component(_IEC2C_DIR "${IEC2C_EXE}" DIRECTORY)
  foreach(_candidate IN ITEMS
      "${_IEC2C_DIR}/../lib"
      "${_IEC2C_DIR}/../../lib"
      "${_IEC2C_DIR}/lib"
      "${_IEC2C_DIR}/../share/matiec/lib")
    get_filename_component(_candidate "${_candidate}" ABSOLUTE)
    if(EXISTS "${_candidate}/standard_FB.txt")
      set(_MATIEC_LIB_DIR "${_candidate}")
      break()
    endif()
  endforeach()
endif()

if(NOT EXISTS "${IEC2C_EXE}")
  message(FATAL_ERROR "iec2c not found. Set -DMATIEC_PREFIX=<MatiEC prefix>, "
    "-DIEC2C_EXE=<path to iec2c>, export MATIEC_PREFIX or IEC2C_EXE, "
    "or add iec2c to PATH.")
endif()

get_filename_component(GCC_DIR "${CMAKE_C_COMPILER}" DIRECTORY)

# ---------------------------------------------------------------- iec2c pass
# Resource names are determined by the ST itself. Reconfigure before building
# when the input changes, then enumerate only this translation's outputs.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${ST_FILE}" "${IEC2C_EXE}")
set(_IEC2C_INCLUDE_ARGS "")
if(_MATIEC_LIB_DIR)
  set(_IEC2C_INCLUDE_ARGS "-I${_MATIEC_LIB_DIR}")
else()
  message(WARNING
    "MatiEC standard library (lib/standard_FB.txt) not found near ${IEC2C_EXE}. "
    "Running iec2c without -I. Set -DMATIEC_PREFIX=<MatiEC prefix> "
    "to the directory containing lib/standard_FB.txt.")
endif()
set(IEC_OUT "${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/iec2c")
file(REMOVE_RECURSE "${IEC_OUT}")
file(MAKE_DIRECTORY "${IEC_OUT}")
execute_process(
  COMMAND "${IEC2C_EXE}" -f -p -d
          ${_IEC2C_INCLUDE_ARGS}
          "-T${IEC_OUT}"
          "${ST_FILE}"
  RESULT_VARIABLE IEC2C_RES
  OUTPUT_VARIABLE IEC2C_OUT ERROR_VARIABLE IEC2C_ERR)
if(NOT IEC2C_RES STREQUAL "0")
  message(FATAL_ERROR "iec2c failed (${IEC2C_RES}):\n${IEC2C_OUT}\n${IEC2C_ERR}")
endif()
file(GLOB IEC_SOURCES RELATIVE "${IEC_OUT}" "${IEC_OUT}/*.c")
if(NOT IEC_SOURCES OR NOT EXISTS "${IEC_OUT}/POUS.c" OR
   NOT EXISTS "${IEC_OUT}/LOCATED_VARIABLES.h")
  message(FATAL_ERROR "Incomplete iec2c output in ${IEC_OUT}")
endif()
# Keep the paths consumed by the debugger and existing user C code.
execute_process(COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${IEC_OUT}" "${CMAKE_CURRENT_BINARY_DIR}"
                RESULT_VARIABLE COPY_RES)
if(NOT COPY_RES STREQUAL "0")
  message(FATAL_ERROR "Could not publish iec2c output (${COPY_RES})")
endif()
message(STATUS "iec2c: ${ST_FILE} OK")

add_custom_target(regen
  COMMAND "${CMAKE_COMMAND}" -S "${CMAKE_CURRENT_SOURCE_DIR}" -B "${CMAKE_CURRENT_BINARY_DIR}"
  COMMENT "regenerating userapp (re-runs iec2c)"
  VERBATIM)

set(GEN_SRCS ${IEC_SOURCES})
list(TRANSFORM GEN_SRCS PREPEND "${CMAKE_CURRENT_BINARY_DIR}/")
# POUS.c is a fragment textually included by res.c; app_stmts_loc.c is the
# statement map consumed by the debugger client (parsed, not compiled);
# app_vars.c / plc_dbg_cfuncs.c are generated below and appended explicitly.
list(FILTER GEN_SRCS EXCLUDE REGEX "POUS\\.c$|plc_dbg_cfuncs\\.c$|app_vars\\.c$")

# ------------------------------------------------------------- variable table
# app_vars.c: index = VARIABLES.csv row index, {size, C expression} for every
# scalar variable. The debugger client lists names from VARIABLES.csv and
# reads/writes values through the runtime (which asks the shim via
# app->dbg_var_ptr).
set(VARS_C "${CMAKE_CURRENT_BINARY_DIR}/app_vars.c")
set(VARS_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/gen_vars.cmake")
file(WRITE "${VARS_SCRIPT}" "
set(OUT \"${VARS_C}\")
set(CSV \"${CMAKE_CURRENT_BINARY_DIR}/VARIABLES.csv\")
if(NOT EXISTS \"\${CSV}\")
  file(WRITE \"\${OUT}\" \"/* generated: no VARIABLES.csv */\\n\")
  file(APPEND \"\${OUT}\" \"#include <stdint.h>\\n\")
  file(APPEND \"\${OUT}\" \"typedef struct { uint8_t size; const void *ptr; } plc_app_var_t;\\n\")
  file(APPEND \"\${OUT}\" \"const plc_app_var_t plc_app_vars[] = {{0, (void *)0}};\\n\")
  file(APPEND \"\${OUT}\" \"const uint32_t plc_app_var_cnt = 0;\\n\")
  return()
endif()
file(READ \"\${CSV}\" txt)
string(REPLACE \"\\r\" \"\" txt \"\${txt}\")
# the csv is semicolon separated and contains no commas of its own; turning
# semicolons into commas first avoids CMake list escaping pitfalls
string(REPLACE \";\" \",\" txt \"\${txt}\")
string(REPLACE \"\\n\" \";\" txt \"\${txt}\")
set(sizes_BOOL 1)
set(sizes_SINT 1)
set(sizes_BYTE 1)
set(sizes_USINT 1)
set(sizes_INT 2)
set(sizes_WORD 2)
set(sizes_UINT 2)
set(sizes_DINT 4)
set(sizes_DWORD 4)
set(sizes_UDINT 4)
set(sizes_REAL 4)
set(sizes_LINT 8)
set(sizes_LWORD 8)
set(sizes_ULINT 8)
set(sizes_LREAL 8)
set(sizes_TIME 8)
set(sizes_DATE 8)
set(sizes_DT 8)
set(sizes_TOD 8)
set(entries \"\")
set(progs \"\")
foreach(row \${txt})
  if(row MATCHES \"^//\")
    continue()
  endif()
  string(REPLACE \",\" \";\" cols \"\${row}\")
  list(LENGTH cols ncols)
  if(ncols LESS 5)
    continue()
  endif()
  list(GET cols 0 var_idx)
  list(GET cols 1 var_class)
  list(GET cols 2 var_name)
  list(GET cols 4 var_type)
  if(NOT var_idx MATCHES \"^[0-9]+$\")
    continue()
  endif()
  if(NOT DEFINED sizes_\${var_type})
    continue()  # not a scalar we can size
  endif()
  # C expression: CONFIG.RES.<PROG>.<SEG>... -> RES__<PROG>.<SEG>...
  string(REPLACE \".\" \";\" segs \"\${var_name}\")
  list(LENGTH segs nsegs)
  if(nsegs LESS 4)
    continue()
  endif()
  list(GET segs 0 s0)
  list(GET segs 1 s1)
  list(GET segs 2 s2)
  if(NOT s0 STREQUAL \"CONFIG\" OR NOT s1 STREQUAL \"RES\")
    continue()
  endif()
  set(expr \"RES__\${s2}\")
  list(APPEND progs \"\${s2}\")
  math(EXPR last \"\${nsegs} - 1\")
  foreach(si RANGE 3 \${last})
    list(GET segs \${si} s)
    string(APPEND expr \".\${s}\")
  endforeach()
  list(APPEND entries \"\${var_idx}|\${sizes_\${var_type}}|\${expr}\")
endforeach()
list(REMOVE_DUPLICATES progs)
file(WRITE \"\${OUT}\" \"/* generated from VARIABLES.csv: variable watch table */\\n\")
file(APPEND \"\${OUT}\" \"#include <stdint.h>\\n\")
file(APPEND \"\${OUT}\" \"#include \\\"POUS.h\\\"\\n\")
foreach(p \${progs})
  file(APPEND \"\${OUT}\" \"extern \${p}_PROGRAM RES__\${p};\\n\")
endforeach()
file(APPEND \"\${OUT}\" \"typedef struct { uint8_t size; const void *ptr; } plc_app_var_t;\\n\")
file(APPEND \"\${OUT}\" \"const plc_app_var_t plc_app_vars[] = {\\n\")
foreach(e \${entries})
  string(REPLACE \"|\" \";\" e \${e})
  list(GET e 0 i)
  list(GET e 1 s)
  list(GET e 2 x)
  file(APPEND \"\${OUT}\" \"  [\${i}] = {\${s}, (const void *)&\${x}},\\n\")
endforeach()
set(cnt 0)
list(LENGTH entries cnt)
file(APPEND \"\${OUT}\" \"};\\n\")
file(APPEND \"\${OUT}\" \"const uint32_t plc_app_var_cnt = \${cnt};\\n\")
")
# VARS_C depends on the csv which appears after iec2c runs at configure time;
# generate it right here (after the iec2c execute_process above).
execute_process(COMMAND "${CMAKE_COMMAND}" -P "${VARS_SCRIPT}"
                RESULT_VARIABLE VARS_RES)
if(NOT VARS_RES EQUAL 0)
  message(WARNING "gen_vars failed (${VARS_RES}); variable watch disabled")
endif()
add_custom_command(
  OUTPUT  "${VARS_C}"
  COMMAND "${CMAKE_COMMAND}" -P "${VARS_SCRIPT}"
  DEPENDS "${ST_FILE}" "${VARS_SCRIPT}"
  COMMENT "gen_vars: building variable watch table"
  VERBATIM)
list(APPEND GEN_SRCS "${VARS_C}")

# --------------------------------------------------- C function breakpoint tbl
# nm the objects of the user C sources; every global text symbol (T) becomes
# an entry of the breakpoint function table consumed by app_debug_shim.c.
# The table is generated AFTER USER_OBJS are compiled (custom command below,
# depending on the objs): nm must see fresh object files or stale symbols
# poison the link.
set(CFUNCS_C "${CMAKE_CURRENT_BINARY_DIR}/plc_dbg_cfuncs.c")
# normalize to forward slashes: backslashes are escapes inside the
# generated cmake script, and the compile commands need cmake paths
set(C_SOURCES_NORM "")
foreach(s ${C_SOURCES})
  get_filename_component(s "${s}" ABSOLUTE)
  file(TO_CMAKE_PATH "${s}" s)
  list(APPEND C_SOURCES_NORM "${s}")
endforeach()
set(C_SOURCES "${C_SOURCES_NORM}")

if(C_SOURCES STREQUAL "")
  file(WRITE "${CFUNCS_C}" "
/* generated: no user C modules */
#include <stdint.h>
typedef struct { const char *name; void *fn; } plc_dbg_cfunc_t;
const plc_dbg_cfunc_t plc_dbg_cfuncs[] = {{\"__none__\", (void *)0}};
const uint32_t plc_dbg_cfunc_cnt = 0;
")
endif()

# -------------------------------------------------------------------- target
set(USER_OBJS "")
if(NOT C_SOURCES STREQUAL "")
  foreach(src ${C_SOURCES})
    get_filename_component(src "${src}" ABSOLUTE)
    # each user C source is compiled separately, with instrumentation
    get_filename_component(base "${src}" NAME)
    set(objfile "${CMAKE_CURRENT_BINARY_DIR}/${base}.obj")
    add_custom_command(
      OUTPUT  "${objfile}"
      COMMAND "${CMAKE_C_COMPILER}" -c -g -O0 -Wall -std=gnu99
              -finstrument-functions
              -DPLC_APP_DEBUG=1
              -include ${PLCRTE_ROOT}/tools/userapp/app_dbg.h
              "-I${PLCRTE_ROOT}/lib/C"
              "-I${PLCRTE_ROOT}/include"
              "-I${CMAKE_CURRENT_BINARY_DIR}"
              "${src}" -o "${objfile}"
      DEPENDS "${src}" "${PLCRTE_ROOT}/tools/userapp/app_dbg.h" "${ST_FILE}"
      COMMENT "instrumenting ${base}"
      VERBATIM)
    list(APPEND USER_OBJS "${objfile}")
  endforeach()
endif()

# nm scan of the freshly built user objs -> C function breakpoint table
if(NOT C_SOURCES STREQUAL "")
  set(CFUNCS_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/gen_cfuncs.cmake")
  file(WRITE "${CFUNCS_SCRIPT}" "
set(OUT \"${CFUNCS_C}\")
set(nm \"${GCC_DIR}/nm.exe\")
set(BIN_DIR \"${CMAKE_CURRENT_BINARY_DIR}\")
set(USER_SRCS \"${C_SOURCES}\")
file(WRITE \"\${OUT}\" \"/* generated: C function breakpoint table */\\n\")
file(APPEND \"\${OUT}\" \"#include <stdint.h>\\n\")
file(APPEND \"\${OUT}\" \"typedef struct { const char *name; void *fn; } plc_dbg_cfunc_t;\\n\")
set(count 0)
set(pairs \"\")
foreach(src IN LISTS USER_SRCS)
  get_filename_component(base \"\${src}\" NAME)
  set(obj \"\${BIN_DIR}/\${base}.obj\")
  if(EXISTS \"\${obj}\")
    execute_process(COMMAND \"\${nm}\" --defined-only \"\${obj}\"
                    OUTPUT_VARIABLE syms OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
    string(REPLACE \"\\n\" \";\" syms \"\${syms}\")
    foreach(line \${syms})
      if(line MATCHES \"^[0-9a-fA-F]+ T (.+)$\")
        set(fn \${CMAKE_MATCH_1})
        if(NOT fn MATCHES \"^__cyg_profile|^plc_dbg_hook\")
          # MinGW prefixes symbol names with '_'; the C identifier has none.
          set(ident \"\${fn}\")
          if(ident MATCHES \"^_(.+)$\")
            set(ident \"\${CMAKE_MATCH_1}\")
          endif()
          list(APPEND pairs \"\${fn}|\${ident}\")
          math(EXPR count \"\${count} + 1\")
        endif()
      endif()
    endforeach()
  endif()
endforeach()
foreach(p \${pairs})
  string(REPLACE \"|\" \";\" p \${p})
  list(GET p 1 ident)
  file(APPEND \"\${OUT}\" \"extern void \${ident}(void);\\n\")
endforeach()
file(APPEND \"\${OUT}\" \"const plc_dbg_cfunc_t plc_dbg_cfuncs[] = {\\n\")
foreach(p \${pairs})
  string(REPLACE \"|\" \";\" p \${p})
  list(GET p 0 fn)
  list(GET p 1 ident)
  file(APPEND \"\${OUT}\" \"  {\\\"\${ident}\\\", (void *)\${ident}},\\n\")
endforeach()
file(APPEND \"\${OUT}\" \"};\\n\")
file(APPEND \"\${OUT}\" \"const uint32_t plc_dbg_cfunc_cnt = \${count};\\n\")
")
  add_custom_command(
    OUTPUT  "${CFUNCS_C}"
    COMMAND "${CMAKE_COMMAND}" -P "${CFUNCS_SCRIPT}"
    DEPENDS ${USER_OBJS}
    COMMENT "nm: generating C function breakpoint table"
    VERBATIM)
endif()

set(GEN_OBJS "")
foreach(gsrc ${GEN_SRCS})
  get_filename_component(gbase "${gsrc}" NAME)
  set(gobjfile "${CMAKE_CURRENT_BINARY_DIR}/${gbase}.obj")
  add_custom_command(
    OUTPUT  "${gobjfile}"
    COMMAND "${CMAKE_C_COMPILER}" -c -g -O0 -std=gnu99
            -DPLC_APP_DEBUG=1
            -include ${PLCRTE_ROOT}/tools/userapp/app_dbg.h
            "-I${PLCRTE_ROOT}/lib/C"
            "-I${CMAKE_CURRENT_BINARY_DIR}"
            "${gsrc}" -o "${gobjfile}"
    DEPENDS "${gsrc}" "${ST_FILE}" "${CMAKE_CURRENT_BINARY_DIR}/POUS.c"
    COMMENT "compiling generated ${gbase}"
    VERBATIM)
  list(APPEND GEN_OBJS "${gobjfile}")
endforeach()

set(SHIM_OBJ "${CMAKE_CURRENT_BINARY_DIR}/app_debug_shim.c.obj")
# Some Make implementations compare timestamps at whole-second resolution.
# Even a newly translated POUS.c can therefore look as old as its includer.
# Invalidate consumers once per translation, not on ordinary no-op builds.
file(REMOVE ${GEN_OBJS} ${USER_OBJS} "${SHIM_OBJ}")
add_custom_command(
  OUTPUT  "${SHIM_OBJ}"
  COMMAND "${CMAKE_C_COMPILER}" -c -g -O0 -std=gnu99
          -DPLC_APP_DEBUG=1
          "-I${PLCRTE_ROOT}/lib/C"
          "-I${PLCRTE_ROOT}/include"
          "-I${CMAKE_CURRENT_BINARY_DIR}"
          "${PLCRTE_ROOT}/tools/userapp/app_debug_shim.c" -o "${SHIM_OBJ}"
  DEPENDS "${PLCRTE_ROOT}/tools/userapp/app_debug_shim.c"
          "${CMAKE_CURRENT_BINARY_DIR}/LOCATED_VARIABLES.h"
  COMMENT "compiling app_debug_shim.c"
  VERBATIM)

add_custom_target(${APP_NAME} ALL
  COMMAND "${CMAKE_C_COMPILER}" -shared -g -O0
          -o "${CMAKE_CURRENT_BINARY_DIR}/${APP_NAME}.dll"
          "${SHIM_OBJ}" ${GEN_OBJS} ${USER_OBJS} "${CFUNCS_C}"
          -Wl,--export-all-symbols
  DEPENDS "${SHIM_OBJ}" ${GEN_OBJS} ${USER_OBJS} "${CFUNCS_C}"
  COMMENT "linking ${APP_NAME}.dll"
  VERBATIM)

# nm map of exported symbols for the debugger client
add_custom_command(TARGET ${APP_NAME} POST_BUILD
  COMMAND "${GCC_DIR}/nm.exe" --defined-only
          "${CMAKE_CURRENT_BINARY_DIR}/${APP_NAME}.dll"
          > "${CMAKE_CURRENT_BINARY_DIR}/cfuncs.map"
  VERBATIM)

message(STATUS "userapp '${APP_NAME}':")
message(STATUS "  ST file  : ${ST_FILE}")
message(STATUS "  C sources: ${C_SOURCES}")
message(STATUS "  output   : ${CMAKE_CURRENT_BINARY_DIR}/${APP_NAME}.dll")
