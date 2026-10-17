#############################################################################
# modules/ - functional modules of the runtime
#
# Every module is self contained: public headers in <module>/include, private
# headers in <module>/src, and the only way in is plc_add_module() which
# enforces the layer rules (see cmake/PlcRteModule.cmake).
#############################################################################

ADD_SUBDIRECTORY(io/registry)
ADD_SUBDIRECTORY(io/dio)
ADD_SUBDIRECTORY(io/filters)
ADD_SUBDIRECTORY(io/aio)

ADD_SUBDIRECTORY(comm/net)
ADD_SUBDIRECTORY(comm/netconfig)

ADD_SUBDIRECTORY(diag)
ADD_SUBDIRECTORY(debug)
ADD_SUBDIRECTORY(storage)

# Internal bus: CPU <-> IO / comm modules over CAN today, socket ready.
ADD_SUBDIRECTORY(ib)
