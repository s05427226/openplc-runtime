#############################################################################
# modules/storage - project / application file staging
#
# Implements the contract declared in modules/storage/include/plc_file.h.
#############################################################################

SET(STORAGE_SOURCES src/plc_file.c)
IF(PLC_PLATFORM MATCHES "^(posix|linux|win32)$")
    INCLUDE(CheckCSourceCompiles)
    SET(CMAKE_C_STANDARD 11)
    CHECK_C_SOURCE_COMPILES("
        #include <stdatomic.h>
        #if ATOMIC_INT_LOCK_FREE != 2
        #error lock-free unsigned required
        #endif
        int main(void) { atomic_uint a = 0; return atomic_load(&a); }"
        PLC_HAVE_INCIDENT_ATOMICS)
    IF(PLC_HAVE_INCIDENT_ATOMICS)
        LIST(APPEND STORAGE_SOURCES src/plc_incident.c src/incident_config.c src/incident_csv.c)
    ELSE()
        MESSAGE(STATUS "Incident recorder disabled: lock-free C11 atomics unavailable")
    ENDIF()
ENDIF()

PLC_ADD_MODULE(storage
    SOURCES ${STORAGE_SOURCES}
    DEPS    plc_pal plc_core)

IF(PLC_PLATFORM MATCHES "^(posix|linux|win32)$" AND PLC_HAVE_INCIDENT_ATOMICS)
    SET_PROPERTY(TARGET plc_mod_storage PROPERTY C_STANDARD 11)
    TARGET_COMPILE_DEFINITIONS(plc_mod_storage PUBLIC PLC_HAVE_INCIDENT=1)
ENDIF()
