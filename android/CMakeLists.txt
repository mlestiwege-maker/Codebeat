cmake_minimum_required(VERSION 3.16)

project(CodebeatCompanion VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick Network Concurrent)
# Optional but expected on Android: enables the microphone button.
# (Without it the app still builds/runs; voice input is disabled.)
find_package(Qt6 COMPONENTS Multimedia QUIET)

qt_standard_project_setup()

qt_add_executable(CodebeatCompanionApp
    main.cpp
    companion_client.cpp
    companion_client.hpp
)

target_link_libraries(CodebeatCompanionApp PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::Network
    Qt6::Concurrent
)

if(Qt6Multimedia_FOUND)
    target_link_libraries(CodebeatCompanionApp PRIVATE Qt6::Multimedia)
    target_compile_definitions(CodebeatCompanionApp PRIVATE CODEBEAT_HAS_MULTIMEDIA=1)
endif()

qt_add_qml_module(CodebeatCompanionApp
    URI CodebeatCompanion
    VERSION 1.0
    RESOURCE_PREFIX "/qt/qml"
    QML_FILES
        qml/Main.qml
        qml/MicButton.qml
        qml/codebeat_icon.png
)

# --- Android packaging -------------------------------------------------
if(ANDROID)
    set_target_properties(CodebeatCompanionApp PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "org.codebeat.companion"
        QT_ANDROID_APP_NAME "Codebeat"
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_TARGET_SDK_VERSION 35
        QT_ANDROID_VERSION_CODE 1
        QT_ANDROID_VERSION_NAME "1.0"
    )
endif()

install(TARGETS CodebeatCompanionApp
    BUNDLE DESTINATION .
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)
