#############################################################################
# tests/ - host side unit tests (enabled with -DPLC_RTE_TESTS=ON)
#
# They run on the development machine without any PLC hardware: the filter
# algorithms are pure C, and PLCIB talks over the in memory CAN channel.
#############################################################################

ADD_EXECUTABLE(test_filters unit/test_filters.c)
TARGET_LINK_LIBRARIES(test_filters PRIVATE plc_mod_io_filters)
ADD_TEST(NAME filters COMMAND test_filters)

ADD_EXECUTABLE(test_ib unit/test_ib.c)
TARGET_LINK_LIBRARIES(test_ib PRIVATE plc_mod_ib)
ADD_TEST(NAME ib COMMAND test_ib)

ADD_EXECUTABLE(test_ib_deadline unit/test_ib_deadline.c)
TARGET_LINK_LIBRARIES(test_ib_deadline PRIVATE plc_mod_ib)
ADD_TEST(NAME ib_deadline COMMAND test_ib_deadline)
SET_TESTS_PROPERTIES(ib_deadline PROPERTIES TIMEOUT 5)

# The remote I/O driver is compiled in for this build so that the CPU side
# and the slave side can be exercised against each other.
ADD_EXECUTABLE(test_ib_iom unit/test_ib_iom.c unit/io_fixture.c
    ${PROJECT_SOURCE_DIR}/modules/ib/src/ib_iom.c)
TARGET_COMPILE_DEFINITIONS(test_ib_iom PRIVATE IB_IOM_ENABLED=1)
TARGET_LINK_LIBRARIES(test_ib_iom PRIVATE plc_mod_io_registry)
ADD_TEST(NAME ib_iom COMMAND test_ib_iom)

ADD_EXECUTABLE(test_io unit/test_io.c unit/io_fixture.c)
TARGET_LINK_LIBRARIES(test_io PRIVATE plc_mod_io_registry)
ADD_TEST(NAME io COMMAND test_io)

# Inject I/O failures into the storage implementation only. Test files and
# command traffic stay in a private working directory and in memory.
ADD_LIBRARY(runtime_storage OBJECT ${PROJECT_SOURCE_DIR}/modules/storage/src/plc_file.c)
TARGET_INCLUDE_DIRECTORIES(runtime_storage PRIVATE
    ${PROJECT_SOURCE_DIR}/modules/storage/include ${PROJECT_SOURCE_DIR}/platform/include)
TARGET_COMPILE_DEFINITIONS(runtime_storage PRIVATE fwrite=runtime_fwrite fclose=runtime_fclose
    pal_rename=runtime_rename pal_lib_ext=runtime_lib_ext)
ADD_EXECUTABLE(test_runtime unit/test_runtime.c $<TARGET_OBJECTS:runtime_storage>
    ${PROJECT_SOURCE_DIR}/modules/ib/src/ib_iom.c)
TARGET_COMPILE_DEFINITIONS(test_runtime PRIVATE IB_IOM_ENABLED=1 IB_IOM_TIMEOUT_MS=100)
TARGET_LINK_LIBRARIES(test_runtime PRIVATE plc_mod_debug plc_mod_io_registry)
FILE(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/runtime-test)
ADD_TEST(NAME runtime COMMAND test_runtime)
SET_TESTS_PROPERTIES(runtime PROPERTIES TIMEOUT 30
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/runtime-test)

ADD_EXECUTABLE(test_debug unit/test_debug.c unit/debug_fixture.c)
TARGET_LINK_LIBRARIES(test_debug PRIVATE plc_mod_debug)
ADD_TEST(NAME debug COMMAND test_debug)
SET_TESTS_PROPERTIES(debug PROPERTIES TIMEOUT 10)

# Real TCP is opt-in and loopback-only. Keep it outside the offline CTest suite.
IF(UNIX AND NOT CMAKE_CROSSCOMPILING)
    ADD_EXECUTABLE(bench_debug EXCLUDE_FROM_ALL bench_debug.c unit/debug_fixture.c)
    SET_TARGET_PROPERTIES(bench_debug PROPERTIES C_STANDARD 11)
    TARGET_LINK_LIBRARIES(bench_debug PRIVATE plc_mod_debug)
ENDIF()

IF(PLC_PLATFORM MATCHES "^(posix|linux|win32)$" AND PLC_HAVE_INCIDENT_ATOMICS)
    # Replace only the clocks and final publication in the fixture. Exercise
    # the real scan owner, config reader, ring, writer, PAL thread and files.
    ADD_LIBRARY(incident_fixture OBJECT
        ${PROJECT_SOURCE_DIR}/core/src/plc_runtime.c
        ${PROJECT_SOURCE_DIR}/modules/storage/src/plc_incident.c
        ${PROJECT_SOURCE_DIR}/modules/storage/src/incident_csv.c)
    TARGET_INCLUDE_DIRECTORIES(incident_fixture PRIVATE
        ${PROJECT_SOURCE_DIR}/core/include ${PROJECT_SOURCE_DIR}/modules/storage/include
        ${PROJECT_SOURCE_DIR}/platform/include)
    TARGET_COMPILE_DEFINITIONS(incident_fixture PRIVATE PLC_HAVE_INCIDENT=1
        pal_time_us=incident_now pal_gettimeofday=incident_wall pal_rename=incident_rename)
    ADD_EXECUTABLE(test_incident unit/test_incident.c $<TARGET_OBJECTS:incident_fixture>)
    SET_TARGET_PROPERTIES(incident_fixture test_incident PROPERTIES C_STANDARD 11)
    TARGET_LINK_LIBRARIES(test_incident PRIVATE plc_mod_debug plc_mod_io_registry)
    ADD_TEST(NAME incident COMMAND test_incident ${PROJECT_SOURCE_DIR}/examples/incident)
    SET_TESTS_PROPERTIES(incident PROPERTIES TIMEOUT 15)
ENDIF()

ADD_EXECUTABLE(test_ib_cycle unit/test_ib_cycle.c unit/io_fixture.c
    ${PROJECT_SOURCE_DIR}/modules/ib/src/ib_iom.c)
TARGET_COMPILE_DEFINITIONS(test_ib_cycle PRIVATE IB_IOM_ENABLED=1
    IB_IOM_TIMEOUT_MS=100 IB_IOM_CYCLE_MS=5)
TARGET_LINK_LIBRARIES(test_ib_cycle PRIVATE plc_mod_io_registry)
ADD_TEST(NAME ib_cycle COMMAND test_ib_cycle)
SET_TESTS_PROPERTIES(ib_cycle ib_iom PROPERTIES TIMEOUT 15)

# Build just the user shim with an empty generated location table.
FILE(WRITE ${CMAKE_CURRENT_BINARY_DIR}/LOCATED_VARIABLES.h "")
ADD_EXECUTABLE(test_scan unit/test_scan.c)
TARGET_INCLUDE_DIRECTORIES(test_scan PRIVATE ${PROJECT_SOURCE_DIR}/tools/userapp
    ${PROJECT_SOURCE_DIR}/core/include ${CMAKE_CURRENT_BINARY_DIR})
TARGET_INCLUDE_DIRECTORIES(test_scan SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/lib/C)
SET_TARGET_PROPERTIES(test_scan PROPERTIES C_EXTENSIONS ON)
ADD_TEST(NAME scan COMMAND test_scan)

# Exercise target code on the host with deterministic RT primitives.
ADD_EXECUTABLE(test_rt unit/test_rt.c
    ${PROJECT_SOURCE_DIR}/platform/rtthread/pal_irq_rtthread.c
    ${PROJECT_SOURCE_DIR}/platform/rtthread/pal_time_rtthread.c
    ${PROJECT_SOURCE_DIR}/platform/rtthread/pal_thread_rtthread.c
    ${PROJECT_SOURCE_DIR}/platform/baremetal/stm32f2/pal_mutex_baremetal.c)
TARGET_INCLUDE_DIRECTORIES(test_rt PRIVATE unit/rt_stub ${PROJECT_SOURCE_DIR}/platform/include)
ADD_TEST(NAME rt COMMAND test_rt)
SET_TESTS_PROPERTIES(rt PROPERTIES TIMEOUT 5)

ADD_EXECUTABLE(test_static_loader unit/test_static_loader.c
    ${PROJECT_SOURCE_DIR}/core/src/plc_app_loader.c
    ${PROJECT_SOURCE_DIR}/platform/static/pal_dl_static.c)
TARGET_COMPILE_DEFINITIONS(test_static_loader PRIVATE PLC_STATIC_APPS=1)
TARGET_INCLUDE_DIRECTORIES(test_static_loader PRIVATE
    ${PROJECT_SOURCE_DIR}/core/include ${PROJECT_SOURCE_DIR}/platform/include)
ADD_TEST(NAME static_loader COMMAND test_static_loader)

# Keep fault injection local to this copy of the slave. Calls that succeed
# still create and join native PAL threads.
ADD_LIBRARY(slave_fixture OBJECT ${PROJECT_SOURCE_DIR}/modules/ib/src/ib_slave.c)
TARGET_INCLUDE_DIRECTORIES(slave_fixture PRIVATE ${PROJECT_SOURCE_DIR}/platform/include)
TARGET_COMPILE_DEFINITIONS(slave_fixture PRIVATE
    pal_mutex_init=slave_mutex_init pal_mutex_destroy=slave_mutex_destroy
    pal_thread_create=slave_thread_create pal_thread_join=slave_thread_join)
ADD_EXECUTABLE(test_slave unit/test_slave.c $<TARGET_OBJECTS:slave_fixture>
    ${PROJECT_SOURCE_DIR}/modules/ib/src/ib_msg.c)
TARGET_LINK_LIBRARIES(test_slave PRIVATE plc_pal)
ADD_TEST(NAME slave COMMAND test_slave)
SET_TESTS_PROPERTIES(slave PROPERTIES TIMEOUT 15)
