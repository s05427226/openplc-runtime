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
