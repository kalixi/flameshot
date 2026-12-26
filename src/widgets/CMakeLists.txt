add_subdirectory(panel)
add_subdirectory(capture)

# Required to generate MOC
target_sources(
        woodyshot
        PRIVATE
        draggablewidgetmaker.h
        imagelabel.h
        trayicon.h
        loadspinner.h
        notificationwidget.h
        orientablepushbutton.h

        colorpickerwidget.h
        capture/capturetoolobjects.h
)

if (ENABLE_IMGUR)
target_sources(
    woodyshot
    PRIVATE
        uploadhistory.ui
        uploadlineitem.ui
        uploadhistory.h
        uploadlineitem.h
        imguploaddialog.h
)
endif()

target_sources(
        woodyshot
        PRIVATE
        draggablewidgetmaker.cpp
        imagelabel.cpp
        trayicon.cpp
        loadspinner.cpp
        notificationwidget.cpp
        orientablepushbutton.cpp
        colorpickerwidget.cpp
        capture/capturetoolobjects.cpp
)

if (ENABLE_IMGUR)
target_sources(
    woodyshot
    PRIVATE
        uploadhistory.cpp
        uploadlineitem.cpp
        imguploaddialog.cpp
)
endif()

if (NOT DISABLE_UPDATE_CHECKER)
    target_sources(
            woodyshot
            PRIVATE
            updatenotificationwidget.h
            updatenotificationwidget.cpp
    )
endif()