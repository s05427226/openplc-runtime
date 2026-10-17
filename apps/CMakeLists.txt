#############################################################################
# apps/ - standalone programs built from the runtime libraries
#
# Unlike the runtime itself these are complete applications: they have their
# own main() and are linked against the modules they use.
#############################################################################

ADD_SUBDIRECTORY(slave_io)
ADD_SUBDIRECTORY(ib_probe)
