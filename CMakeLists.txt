cmake_minimum_required(VERSION 3.20)
project(codebeat VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(CODEBEAT_BUILD_GUI "Build Qt GUI shell" ON)
option(CODEBEAT_BUILD_STANDBY "Build standby listener daemon" ON)

add_library(codebeat_core INTERFACE)
target_include_directories(codebeat_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(codebeat_train training/lm_train.cpp)
target_link_libraries(codebeat_train PRIVATE codebeat_core)
set_target_properties(codebeat_train PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

add_executable(codebeat_repl runtime/repl.cpp)
target_link_libraries(codebeat_repl PRIVATE codebeat_core)
set_target_properties(codebeat_repl PROPERTIES
    CXX_STANDARD 20
    CXX_STANDARD_REQUIRED ON
)

if(CODEBEAT_BUILD_GUI)
    find_package(Qt6 COMPONENTS Widgets Concurrent QUIET OPTIONAL_COMPONENTS WebEngineWidgets)
    if(Qt6_FOUND)
        qt_standard_project_setup()
        qt_add_executable(codebeat_gui
            runtime/gui_main.cpp
            runtime/mainwindow.cpp
            runtime/mainwindow.hpp
            runtime/splash.cpp
            runtime/splash.hpp
            ai/model_router.cpp
            ai/model_router.hpp
            runtime/dashboard/theme.hpp
            runtime/dashboard/theme.cpp
            runtime/dashboard/sparkline.hpp
            runtime/dashboard/sparkline.cpp
            runtime/dashboard/segmented_bar.hpp
            runtime/dashboard/segmented_bar.cpp
            runtime/dashboard/toggle_switch.hpp
            runtime/dashboard/toggle_switch.cpp
            runtime/dashboard/title_bar.hpp
            runtime/dashboard/title_bar.cpp
            runtime/dashboard/nav_sidebar.hpp
            runtime/dashboard/nav_sidebar.cpp
            runtime/dashboard/stat_strip.hpp
            runtime/dashboard/stat_strip.cpp
            runtime/dashboard/right_rail.hpp
            runtime/dashboard/right_rail.cpp
            runtime/dashboard/bottom_panels.hpp
            runtime/dashboard/bottom_panels.cpp
            runtime/dashboard/charts_panel.hpp
            runtime/dashboard/charts_panel.cpp
            runtime/dashboard/status_bar.hpp
            runtime/dashboard/status_bar.cpp
            runtime/dashboard/files_panel.hpp
            runtime/dashboard/files_panel.cpp
            runtime/dashboard/terminal_panel.hpp
            runtime/dashboard/terminal_panel.cpp
            runtime/dashboard/system_stats.hpp
            runtime/dashboard/system_stats.cpp
            runtime/dashboard/editor_panel.hpp
            runtime/dashboard/editor_panel.cpp
            runtime/dashboard/monitor_panel.hpp
            runtime/dashboard/monitor_panel.cpp
            runtime/dashboard/info_pages.hpp
            runtime/dashboard/info_pages.cpp
            runtime/dashboard/browser_panel.hpp
            runtime/dashboard/browser_panel.cpp
            runtime/dashboard/brain_icon.hpp
            runtime/dashboard/brain_icon.cpp
            runtime/dashboard/brain_orb.hpp
            runtime/dashboard/brain_orb.cpp
            runtime/dashboard/home_backdrop.hpp
            runtime/dashboard/home_backdrop.cpp
            runtime/dashboard/ring_gauge.hpp
            runtime/dashboard/ring_gauge.cpp
            runtime/dashboard/dock_bar.hpp
            runtime/dashboard/dock_bar.cpp
            runtime/dashboard/chat_store.hpp
            runtime/dashboard/chat_store.cpp
            runtime/dashboard/conversations_panel.hpp
            runtime/dashboard/conversations_panel.cpp
            runtime/dashboard/markdown_html.hpp
            runtime/dashboard/markdown_html.cpp
            runtime/dashboard/tasks_panel.hpp
            runtime/dashboard/tasks_panel.cpp
            runtime/dashboard/workflow_builder.hpp
            runtime/dashboard/workflow_builder.cpp
            runtime/dashboard/setup_wizard.hpp
            runtime/dashboard/setup_wizard.cpp
            runtime/dashboard/phone_sync_server.hpp
            runtime/dashboard/phone_sync_server.cpp
        )
        target_link_libraries(codebeat_gui PRIVATE Qt6::Widgets Qt6::Concurrent codebeat_core)
        target_compile_definitions(codebeat_gui PRIVATE CODEBEAT_HAS_QT=1)

        if(TARGET Qt6::WebEngineWidgets)
            target_link_libraries(codebeat_gui PRIVATE Qt6::WebEngineWidgets)
            target_compile_definitions(codebeat_gui PRIVATE CODEBEAT_HAS_WEBENGINE=1)
        else()
            message(WARNING "Qt6 WebEngineWidgets not found. The Browser tab will show a static fallback panel.")
        endif()
        set_target_properties(codebeat_gui PROPERTIES
            CXX_STANDARD 20
            CXX_STANDARD_REQUIRED ON
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
            LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
        )

        find_package(qtermwidget6 QUIET)
        if(TARGET qtermwidget6)
            target_link_libraries(codebeat_gui PRIVATE qtermwidget6)
            target_compile_definitions(codebeat_gui PRIVATE CODEBEAT_HAS_QTERMWIDGET=1)
        else()
            message(WARNING "qtermwidget6 not found (install libqtermwidget-dev). "
                             "The Terminal tab will show a static fallback panel instead of a real shell.")
        endif()
    else()
        message(WARNING "Qt6 Widgets not found. GUI target 'codebeat_gui' will not be built.")
    endif()
endif()

if(CODEBEAT_BUILD_STANDBY)
    add_executable(codebeat_standby_listener background/standby_listener.cpp)
    target_link_libraries(codebeat_standby_listener PRIVATE codebeat_core)
    set_target_properties(codebeat_standby_listener PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
    )
endif()

install(TARGETS codebeat_train codebeat_repl
    RUNTIME DESTINATION bin
)

if(TARGET codebeat_gui)
    install(TARGETS codebeat_gui
        RUNTIME DESTINATION bin
    )
endif()

if(TARGET codebeat_standby_listener)
    install(TARGETS codebeat_standby_listener
        RUNTIME DESTINATION bin
    )
endif()

install(DIRECTORY data/ DESTINATION share/codebeat/data)
install(FILES run_gui.sh train.sh repl.sh quickstart.sh
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE
    DESTINATION bin
)
