cmake_minimum_required(VERSION 3.21)
project(linuxlink VERSION 1.2 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(KF6GuiAddons REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0 gstreamer-app-1.0)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Qml Quick QuickControls2 WebSockets Network DBus Multimedia LinguistTools)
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
    QML_FILES qml/Main.qml qml/LinkStyle.qml qml/Card.qml qml/Btn.qml qml/Chip.qml qml/DevicePanel.qml qml/SyncModel.qml qml/PageFrame.qml qml/HomePage.qml
        qml/NotificationsPage.qml qml/MessagesPage.qml qml/PhotosPage.qml qml/FilesPage.qml qml/ScreenPage.qml qml/MirrorWindow.qml
)
qt_add_translations(linuxlink TS_FILES i18n/linuxlink_pt.ts i18n/linuxlink_es.ts)
target_include_directories(linuxlink PRIVATE third_party src)
target_link_libraries(linuxlink PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick
    Qt6::QuickControls2 Qt6::WebSockets Qt6::Network Qt6::DBus Qt6::Multimedia KF6::GuiAddons PkgConfig::GST)

# ---------- instalação e pacotes (.deb / .rpm) ----------
include(GNUInstallDirs)
install(TARGETS linuxlink RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/linuxlink.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/linuxlink.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES packaging/autostart.desktop DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart RENAME linuxlink.desktop)
install(FILES packaging/servicemenu.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/kio/servicemenus RENAME linuxlink.desktop)
install(FILES packaging/firewalld.xml DESTINATION lib/firewalld/services RENAME linuxlink.xml)
# opcional: quem quiser toque e caneta copia para /etc/udev/rules.d
install(FILES packaging/60-linuxlink-uinput.rules DESTINATION ${CMAKE_INSTALL_DATADIR}/linuxlink)
install(FILES ../LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/linuxlink)

set(CPACK_PACKAGE_NAME linuxlink)
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Link Android devices to KDE Plasma over the local network")
set(CPACK_PACKAGE_CONTACT "GGSuave <108074033+GGSuave@users.noreply.github.com>")
set(CPACK_PACKAGING_INSTALL_PREFIX /usr)
set(CPACK_STRIP_FILES ON)

set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "openssl, avahi-daemon, libkscreen-bin, xdg-desktop-portal-kde, qml6-module-qtquick, qml6-module-qtquick-window, qml6-module-qtquick-controls, qml6-module-qtquick-templates, qml6-module-qtquick-layouts, qml6-module-qtquick-dialogs, qml6-module-qtqml-models, qml6-module-qtqml-workerscript, qml6-module-qtmultimedia, gstreamer1.0-pipewire, gstreamer1.0-plugins-base, gstreamer1.0-plugins-good, gstreamer1.0-plugins-bad, gstreamer1.0-libav")
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "gstreamer1.0-plugins-ugly, qt6-wayland")

set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE MIT)
set(CPACK_RPM_PACKAGE_REQUIRES "openssl, avahi, libkscreen, xdg-desktop-portal-kde, qt6-qtdeclarative, qt6-qtmultimedia, pipewire-gstreamer, gstreamer1-plugins-base, gstreamer1-plugins-good, gstreamer1-plugins-bad-free, gstreamer1-plugin-libav")
# pastas que já pertencem ao sistema
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION /etc/xdg /etc/xdg/autostart /usr/share/applications
    /usr/share/icons /usr/share/icons/hicolor /usr/share/icons/hicolor/scalable /usr/share/icons/hicolor/scalable/apps
    /usr/share/kio /usr/share/kio/servicemenus /usr/lib/firewalld /usr/lib/firewalld/services /usr/share/licenses)
include(CPack)
