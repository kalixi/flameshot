target_sources(woodyshot PRIVATE arrow/arrowtool.h arrow/arrowtool.cpp)
target_sources(woodyshot PRIVATE pixelate/pixelatetool.h pixelate/pixelatetool.cpp)
target_sources(woodyshot PRIVATE circle/circletool.h circle/circletool.cpp)
target_sources(woodyshot PRIVATE copy/copytool.h copy/copytool.cpp)
target_sources(woodyshot PRIVATE exit/exittool.h exit/exittool.cpp)

if (ENABLE_IMGUR)
target_sources(
  woodyshot
        PRIVATE imgupload/storages/imgur/imguruploader.h
        imgupload/storages/imgur/imguruploader.cpp
        imgupload/storages/imguploaderbase.h
        imgupload/storages/imguploaderbase.cpp
        imgupload/imguploadertool.h
        imgupload/imguploadertool.cpp
        imgupload/imguploadermanager.h
        imgupload/imguploadermanager.cpp
)
endif()
target_sources(woodyshot PRIVATE line/linetool.h line/linetool.cpp)
target_sources(woodyshot PRIVATE marker/markertool.h marker/markertool.cpp)
target_sources(woodyshot PRIVATE move/movetool.h move/movetool.cpp)
target_sources(woodyshot PRIVATE pencil/penciltool.h pencil/penciltool.cpp)
target_sources(
  woodyshot
  PRIVATE pin/pintool.h
          pin/pinwidget.h
          pin/pintool.cpp
          pin/pinwidget.cpp)
target_sources(woodyshot PRIVATE rectangle/rectangletool.h rectangle/rectangletool.cpp)
target_sources(woodyshot PRIVATE redo/redotool.h redo/redotool.cpp)
target_sources(woodyshot PRIVATE save/savetool.h save/savetool.cpp)
target_sources(woodyshot PRIVATE accept/accepttool.h accept/accepttool.cpp)
target_sources(woodyshot PRIVATE selection/selectiontool.h selection/selectiontool.cpp)
target_sources(woodyshot PRIVATE undo/undotool.h undo/undotool.cpp)

target_sources(
  woodyshot
  PRIVATE abstractactiontool.cpp
          abstractpathtool.cpp
          abstracttwopointtool.cpp
          capturecontext.cpp
          toolfactory.cpp
          abstractactiontool.h
          abstractpathtool.h
          abstracttwopointtool.h
          capturetool.h
          toolfactory.h)
