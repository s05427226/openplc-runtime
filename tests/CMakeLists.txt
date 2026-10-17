#############################################################################
# tests/ - host side unit tests (enabled with -DPLC_RTE_TESTS=ON)
#############################################################################

ADD_EXECUTABLE(test_filters unit/test_filters.c)
TARGET_LINK_LIBRARIES(test_filters PRIVATE plc_mod_io_filters)

ADD_TEST(NAME filters COMMAND test_filters)
