cmake_minimum_required(VERSION 3.21)
project(linuxlink VERSION 1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(KF6GuiAddons REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-app-1.0)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2 WebSockets Network DBus Multimedia)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(linuxlink
    src/main.cpp
    src/Backend.cpp src/Backend.h
    src/QrProvider.cpp src/QrProvider.h
    src/Features.cpp
    src/MirrorReceiver.cpp src/MirrorReceiver.h
    src/VirtualInput.cpp src/VirtualInput.h
    src/VirtualMonitor.cpp src/VirtualMonitor.h
    third_party/qrcodegen.cpp
)
set_source_files_properties(qml/LinkStyle.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(linuxlink
    URI LinuxLink
    VERSION 1.0
    QML_FILES qml/Main.qml qml/LinkStyle.qml qml/Card.qml qml/Btn.qml qml/Chip.qml qml/DeviceBar.qml qml/SyncModel.qml qml/PageFrame.qml qml/HomePage.qml
        qml/NotificationsPage.qml qml/MessagesPage.qml qml/PhotosPage.qml qml/FilesPage.qml qml/ScreenPage.qml qml/MirrorWindow.qml
)
target_include_directories(linuxlink PRIVATE third_party src)
target_link_libraries(linuxlink PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick
    Qt6::QuickControls2 Qt6::WebSockets Qt6::Network Qt6::DBus Qt6::Multimedia KF6::GuiAddons PkgConfig::GST)
