target_sources(woodyshot PRIVATE
    flameshot.h
    flameshotdaemon.h
    qguiappcurrentscreen.h
)

target_sources(woodyshot PRIVATE
    capturerequest.cpp
    flameshot.cpp
    flameshotdaemon.cpp
    qguiappcurrentscreen.cpp
)

if (UNIX AND NOT APPLE)
target_sources(woodyshot PRIVATE
    flameshotdbusadapter.h
    flameshotdbusadapter.cpp
    globalshortcutsportal.h
    globalshortcutsportal.cpp
)
endif ()

if (USE_KDSINGLEAPPLICATION)
if (NOT WIN32)
target_sources(woodyshot PRIVATE
    signaldaemon.h
    signaldaemon.cpp
)
endif ()
endif ()

if (WIN32)
    target_sources(woodyshot PRIVATE globalshortcutfilter.h globalshortcutfilter.cpp)
endif ()
