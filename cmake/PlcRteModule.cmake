#############################################################################
# PlcRteModule.cmake
#
# Single entry point for every library of the runtime. Using it guarantees:
#   * public headers live in <module>/include and are the only ones exported
#   * private headers live in <module>/src and are never visible outside
#   * dependencies are explicit and checked against the layer whitelist
#   * a library can be excluded per platform (PLATFORMS ...)
#
# Layer rules (who may link against whom)
#   core     -> pal, plus the runtime service modules listed in
#               PLC_RTE_CORE_SERVICE_MODULES (the kernel needs the project
#               file staging and the network setup to boot an application)
#   modules  -> pal, core, other modules (explicitly listed), proto
#   bsp      -> pal, core, modules
#   pal      -> nothing
#   proto    -> nothing
#############################################################################

SET(PLC_RTE_LAYER_WHITELIST
    "core:pal"
    "modules:pal,core,modules,proto"
    "bsp:pal,core,modules"
    "pal:"
    "proto:"
    CACHE INTERNAL "")

# The only modules the kernel is allowed to call into. Keep this list as
# short as possible: everything here is a layering exception.
SET(PLC_RTE_CORE_SERVICE_MODULES
    plc_mod_storage      # project file staging + library name
    plc_mod_netconfig    # network interface setup
    CACHE INTERNAL "runtime service modules linked by core")

# Global collectors filled in by plc_add_module() / plc_add_stage_library()
DEFINE_PROPERTY(GLOBAL PROPERTY PLC_RTE_ALL_LIBS
    BRIEF_DOCS "all runtime libraries" FULL_DOCS "all runtime libraries")
DEFINE_PROPERTY(GLOBAL PROPERTY PLC_RTE_APP_SOURCES
    BRIEF_DOCS "sources of the final executable" FULL_DOCS "sources of the final executable")
DEFINE_PROPERTY(GLOBAL PROPERTY PLC_RTE_TARGET_LAYERS
    BRIEF_DOCS "target -> layer map" FULL_DOCS "target -> layer map")
DEFINE_PROPERTY(GLOBAL PROPERTY PLC_RTE_PENDING_CHECKS
    BRIEF_DOCS "deferred layer checks" FULL_DOCS "deferred layer checks")

FUNCTION(PLC_RTE_GET_LAYER out_var)
    FILE(RELATIVE_PATH _rel "${CMAKE_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
    STRING(REPLACE "/" ";" _parts "${_rel}")
    LIST(GET _parts 0 _layer)
    # The directory holding the PAL backends is called "platform", the layer
    # it implements is "pal".
    IF(_layer STREQUAL "platform")
        SET(_layer "pal")
    ENDIF()
    SET(${out_var} "${_layer}" PARENT_SCOPE)
ENDFUNCTION()

FUNCTION(PLC_RTE_REGISTER_LAYER target layer)
    SET_PROPERTY(GLOBAL APPEND PROPERTY PLC_RTE_TARGET_LAYERS "${target}:${layer}")
ENDFUNCTION()

FUNCTION(PLC_RTE_GET_TARGET_LAYER target out_var)
    GET_PROPERTY(_layers GLOBAL PROPERTY PLC_RTE_TARGET_LAYERS)
    SET(${out_var} "" PARENT_SCOPE)
    FOREACH(_entry IN LISTS _layers)
        STRING(REPLACE ":" ";" _pair "${_entry}")
        LIST(GET _pair 0 _t)
        LIST(GET _pair 1 _l)
        IF(_t STREQUAL "${target}")
            SET(${out_var} "${_l}" PARENT_SCOPE)
            RETURN()
        ENDIF()
    ENDFOREACH()
ENDFUNCTION()

#############################################################################
# plc_add_library(<name> SOURCES ... DEPS ... INCLUDES ... PLATFORMS ...)
#
#   name       CMake target name (e.g. plc_pal, plc_core, plc_mod_net)
#   SOURCES    source files
#   DEPS       targets this library links against (must respect the layers)
#   INCLUDES   additional public include directories
#   PLATFORMS  list of platforms the library is built for (default: all)
#############################################################################
FUNCTION(PLC_ADD_LIBRARY name)
    CMAKE_PARSE_ARGUMENTS(M "" "" "SOURCES;DEPS;INCLUDES;PLATFORMS" ${ARGN})

    IF(M_PLATFORMS AND NOT PLC_PLATFORM IN_LIST M_PLATFORMS)
        MESSAGE(STATUS "Skipping library '${name}' (not built for ${PLC_PLATFORM})")
        RETURN()
    ENDIF()

    PLC_RTE_GET_LAYER(_layer)

    # Resolve and check every dependency. Targets that are registered later
    # (core links runtime service modules) are verified by
    # plc_rte_verify_layers() once the whole tree has been configured.
    SET(_i 0)
    FOREACH(_dep IN LISTS M_DEPS)
        PLC_RTE_GET_TARGET_LAYER(${_dep} _dep_layer)
        IF(_dep_layer STREQUAL "")
            SET_PROPERTY(GLOBAL APPEND PROPERTY PLC_RTE_PENDING_CHECKS
                "${name}:${_layer}:${_dep}")
        ELSE()
            PLC_RTE_CHECK_ONE_LAYER(${name} "${_layer}" ${_dep} "${_dep_layer}")
        ENDIF()
        MATH(EXPR _i "${_i} + 1")
    ENDFOREACH()

    ADD_LIBRARY(${name} STATIC ${M_SOURCES})
    SET_TARGET_PROPERTIES(${name} PROPERTIES
        POSITION_INDEPENDENT_CODE ON
        C_STANDARD 99
        ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/lib")

    # Public: <library>/include. Private: <library>/src.
    TARGET_INCLUDE_DIRECTORIES(${name} PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${M_INCLUDES}
        ${PLC_RTE_GEN_INCLUDE_DIR})
    IF(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src)
        TARGET_INCLUDE_DIRECTORIES(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    ENDIF()

    TARGET_LINK_LIBRARIES(${name} PUBLIC ${M_DEPS})

    PLC_RTE_APPLY_DEFAULT_FLAGS(${name})

    IF(PLC_RTE_WERROR AND NOT MSVC)
        TARGET_COMPILE_OPTIONS(${name} PRIVATE -Werror)
    ENDIF()

    PLC_RTE_REGISTER_LAYER(${name} "${_layer}")
    SET_PROPERTY(GLOBAL APPEND PROPERTY PLC_RTE_ALL_LIBS ${name})
ENDFUNCTION()

#############################################################################
# plc_add_module(<name> ...) - convenience wrapper for modules/ that prefixes
# the target with "plc_mod_".
#############################################################################
FUNCTION(PLC_ADD_MODULE name)
    PLC_ADD_LIBRARY(plc_mod_${name} ${ARGN})
ENDFUNCTION()

#############################################################################
# plc_rte_verify_layers() - run once, after every subdirectory was added.
# Validates the dependencies that pointed at targets which did not exist yet.
#############################################################################
FUNCTION(PLC_RTE_VERIFY_LAYERS)
    GET_PROPERTY(_pending GLOBAL PROPERTY PLC_RTE_PENDING_CHECKS)
    FOREACH(_entry IN LISTS _pending)
        STRING(REPLACE ":" ";" _parts "${_entry}")
        LIST(GET _parts 0 _target)
        LIST(GET _parts 1 _layer)
        LIST(GET _parts 2 _dep)

        PLC_RTE_GET_TARGET_LAYER(${_dep} _dep_layer)
        IF(_dep_layer STREQUAL "")
            MESSAGE(FATAL_ERROR
                "plc_add_library(${_target}): dependency '${_dep}' is not a "
                "known runtime target.")
        ENDIF()
        PLC_RTE_CHECK_ONE_LAYER(${_target} "${_layer}" ${_dep} "${_dep_layer}")
    ENDFOREACH()
ENDFUNCTION()

FUNCTION(PLC_RTE_CHECK_ONE_LAYER target layer dep dep_layer)
    # The kernel has a small, explicit list of runtime service modules it is
    # allowed to call into (see PLC_RTE_CORE_SERVICE_MODULES).
    IF(layer STREQUAL "core" AND dep IN_LIST PLC_RTE_CORE_SERVICE_MODULES)
        RETURN()
    ENDIF()

    SET(_found FALSE)
    SET(_allowed "")
    FOREACH(_entry IN LISTS PLC_RTE_LAYER_WHITELIST)
        STRING(REGEX REPLACE ":.*$" "" _entry_layer "${_entry}")
        IF(_entry_layer STREQUAL "${layer}")
            STRING(REGEX REPLACE "^[^:]*:" "" _allowed "${_entry}")
            SET(_found TRUE)
        ENDIF()
    ENDFOREACH()

    IF(NOT _found)
        MESSAGE(FATAL_ERROR
            "plc_add_library(${target}): unknown layer '${layer}'. "
            "Expected one of: core, modules, bsp, pal, proto.")
    ENDIF()

    STRING(REPLACE "," ";" _allowed_list "${_allowed}")

    IF(NOT dep_layer IN_LIST _allowed_list)
        MESSAGE(FATAL_ERROR
            "plc_add_library(${target}): layer '${layer}' may not depend on "
            "'${dep}' (layer '${dep_layer}'). Allowed layers: ${_allowed_list}")
    ENDIF()
ENDFUNCTION()

#############################################################################
# plc_add_app_sources(<src...>) - sources compiled directly into the final
# executable (i.e. the file holding main()).
#############################################################################
FUNCTION(PLC_ADD_APP_SOURCES)
    SET_PROPERTY(GLOBAL APPEND PROPERTY PLC_RTE_APP_SOURCES ${ARGN})
ENDFUNCTION()
