!isEmpty(RTE_PRI_INCLUDED):error("rte.pri already included")
RTE_PRI_INCLUDED = 1

QT -= core
QMAKE_CFLAGS += -std=c99

defineReplace(qtLibraryName) {
   unset(LIBRARY_NAME)
   LIBRARY_NAME = $$1
   CONFIG(debug, debug|release) {
      !debug_and_release|build_pass {
          mac:RET = $$member(LIBRARY_NAME, 0)_debug
              else:win32:RET = $$member(LIBRARY_NAME, 0)d
      }
   }
   isEmpty(RET):RET = $$LIBRARY_NAME
   return($$RET)
}

isEmpty(RTE_LIBRARY_BASENAME) {
    RTE_LIBRARY_BASENAME = lib
}

DEFINES += RTE_LIBRARY_BASENAME=\\\"$$RTE_LIBRARY_BASENAME\\\"

RTE_SOURCE_TREE  = $$PWD
RTE_BUILD_TREE   = $$RTE_SOURCE_TREE/build

RTE_APP_PATH = $$RTE_BUILD_TREE/

LIBS += D:\Qt\Qt5.14.2\Tools\mingw730_32\i686-w64-mingw32\lib\libws2_32.a
LIBS += -L$$RTE_SOURCE_TREE -lexample
