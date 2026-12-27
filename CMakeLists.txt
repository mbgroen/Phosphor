cmake_minimum_required(VERSION 3.21)

project(Phosphor VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Svg Network SerialPort Multimedia)
qt_standard_project_setup(REQUIRES 6.5)

if(APPLE)
    # Video recording on macOS: AVFoundation, from Objective-C++ with ARC
    # (Qt's recorder there can't take the app's frames).
    enable_language(OBJCXX)
    set(PHOSPHOR_MAC_VIDEO src/sessions/MacVideoWriter.h src/sessions/MacVideoWriter.mm)
    set_source_files_properties(src/sessions/MacVideoWriter.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    set(PHOSPHOR_MAC_VIDEO_LIBS "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo"
                                "-framework Foundation")
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(VNCCLIENT REQUIRED IMPORTED_TARGET libvncclient)
pkg_check_modules(FREERDP REQUIRED IMPORTED_TARGET freerdp3 freerdp-client3 winpr3)
pkg_check_modules(LIBSSH REQUIRED IMPORTED_TARGET libssh)
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm)
pkg_check_modules(LIBCRYPTO REQUIRED IMPORTED_TARGET libcrypto libssl)
# Argon2id for the password of exported .phr files.
pkg_check_modules(SODIUM REQUIRED IMPORTED_TARGET libsodium)
# SPICE: spice-client-glib, built without GTK (scripts/build-spice.sh; MSYS2's
# spice-gtk package on Windows).
pkg_check_modules(SPICE REQUIRED IMPORTED_TARGET spice-client-glib-2.0)
find_package(Qt6Keychain REQUIRED)

# Packages for a distribution (scripts/package-deb.sh): no update check, updates
# come from the package manager, and nothing is bundled. Also turns on what's
# needed for that distribution's older Qt and FreeRDP. Off everywhere else.
option(PHOSPHOR_DISTRO_PACKAGE "Build for a distribution package (no update check)" OFF)
if(PHOSPHOR_DISTRO_PACKAGE)
    add_compile_definitions(PHOSPHOR_DISTRO_PACKAGE)   # the tests too
endif()

set(PHOSPHOR_ICNS ${CMAKE_SOURCE_DIR}/packaging/macos/Phosphor.icns)
set_source_files_properties(${PHOSPHOR_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)

qt_add_executable(Phosphor
    MACOSX_BUNDLE
    WIN32
    ${PHOSPHOR_ICNS}
    src/main.cpp
    src/core/ConnectionStore.h src/core/ConnectionStore.cpp
    src/core/SerialPorts.h src/core/SerialPorts.cpp
    src/core/ConnectionTransfer.h src/core/ConnectionTransfer.cpp
    src/core/ConnectionSync.h src/core/ConnectionSync.cpp
    src/core/ConnectionFilter.h src/core/ConnectionFilter.cpp
    src/core/NetworkBrowser.h src/core/NetworkBrowser.cpp
    src/core/OpenSsl.h src/core/OpenSsl.cpp
    src/core/SshKeys.h src/core/SshKeys.cpp
    src/core/AbortableSocket.h src/core/AbortableSocket.cpp
    src/core/HistoryStore.h src/core/HistoryStore.cpp
    src/core/Credentials.h src/core/Credentials.cpp
    src/core/QuickConnect.h src/core/QuickConnect.cpp
    src/core/RdpFile.h src/core/RdpFile.cpp
    src/core/VvFile.h src/core/VvFile.cpp
    src/core/Preferences.h src/core/Preferences.cpp
    src/core/Updater.h src/core/Updater.cpp
    src/core/PreviewCache.h src/core/PreviewCache.cpp
    src/core/Reachability.h src/core/Reachability.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/VncSession.h src/sessions/VncSession.cpp
    src/sessions/VncCertificate.h src/sessions/VncCertificate.cpp
    src/sessions/VncRsaAes.h src/sessions/VncRsaAes.cpp
    src/sessions/RdpSession.h src/sessions/RdpSession.cpp
    src/sessions/SshSession.h src/sessions/SshSession.cpp
    src/sessions/PortForwarder.h src/sessions/PortForwarder.cpp
    src/sessions/SerialSession.h src/sessions/SerialSession.cpp
    src/sessions/SpiceLoop.h src/sessions/SpiceLoop.cpp
    src/sessions/SpiceSession.h src/sessions/SpiceSession.cpp
    src/sessions/SessionAudio.h src/sessions/SessionAudio.cpp
    src/terminal/Terminal.h src/terminal/Terminal.cpp
    src/sftp/SftpWorker.h src/sftp/SftpWorker.cpp
    src/sftp/FileBrowser.h src/sftp/FileBrowser.cpp
    src/sftp/TransferList.h src/sftp/TransferList.cpp
    src/terminal/TerminalView.h src/terminal/TerminalView.cpp
    src/sessions/SessionManager.h src/sessions/SessionManager.cpp
    src/sessions/RemoteView.h src/sessions/RemoteView.cpp
    src/sessions/SessionRecorder.h src/sessions/SessionRecorder.cpp
    src/sessions/CastPlayer.h src/sessions/CastPlayer.cpp
    src/sessions/KeyMap.h src/sessions/KeyMap.cpp
)

file(GLOB PHOSPHOR_QML RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} qml/*.qml qml/*.js)
foreach(f IN LISTS PHOSPHOR_QML)
    get_filename_component(name ${f} NAME)
    # Serve QML from the module root so the singleton isn't shadowed by the
    # implicit same-directory import.
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
set_source_files_properties(qml/PTheme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

# Qt before 6.9 (Debian 13 has 6.8) has no Accessible.expandable/expanded, and
# a QML file that names them doesn't load. Build a copy of Sidebar.qml without
# those two lines there; the source stays as it is for every other Qt.
set(PHOSPHOR_SIDEBAR qml/Sidebar.qml)
if(Qt6_VERSION VERSION_LESS 6.9)
    file(READ qml/Sidebar.qml sidebar)
    string(REGEX REPLACE "\n[ \t]*Accessible\\.expand(able|ed):[^\n]*" "" sidebar "${sidebar}")
    set(PHOSPHOR_SIDEBAR ${CMAKE_CURRENT_BINARY_DIR}/qt68/Sidebar.qml)
    file(CONFIGURE OUTPUT ${PHOSPHOR_SIDEBAR} CONTENT "${sidebar}" @ONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS qml/Sidebar.qml)
    set_source_files_properties(${PHOSPHOR_SIDEBAR} PROPERTIES QT_RESOURCE_ALIAS Sidebar.qml)
endif()

qt_add_qml_module(Phosphor
    URI Phosphor
    VERSION 1.0
    # Keep the module folder apart from the program: on Linux both would be build/Phosphor.
    OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/qml/Phosphor
    QML_FILES
        qml/Main.qml
        qml/PTheme.qml
        ${PHOSPHOR_SIDEBAR}
        qml/SidebarItem.qml
        qml/ConnectionDrag.qml
        qml/HomePage.qml
        qml/ConnectionCard.qml
        qml/ConnectionRow.qml
        qml/SettingsPanel.qml
        qml/HistoryPage.qml
        qml/SessionPage.qml
        qml/ConnectionEditor.qml
        qml/PButton.qml
        qml/PTextField.qml
        qml/PIcon.qml
        qml/OsBadge.qml
        qml/Systems.js
        qml/Themes.js
        qml/NearbyPage.qml
        qml/FormRow.qml
        qml/FilesPanel.qml
        qml/ExportSheet.qml
        qml/ImportSheet.qml
        qml/TickBox.qml
        qml/PlayerWindow.qml
        qml/PDialog.qml
        qml/ShortcutsSheet.qml
        qml/FocusRing.qml
        qml/PMenuItem.qml
    RESOURCES
        icons/app.svg
        icons/app-amber.svg
        icons/app-blue.svg
        icons/record.svg
        icons/nearby.svg
        icons/grid.svg
        icons/star.svg
        icons/star-fill.svg
        icons/clock.svg
        icons/folder.svg
        icons/gear.svg
        icons/search.svg
        icons/bolt.svg
        icons/plus.svg
        icons/import.svg
        icons/trash.svg
        icons/shield.svg
        icons/monitor.svg
        icons/terminal.svg
        icons/serial.svg
        icons/vnc.svg
        icons/collapse.svg
        icons/expand.svg
        icons/close.svg
        icons/keyboard.svg
        icons/ctrl-alt-del.svg
        icons/media-play.svg
        icons/media-pause.svg
        icons/eye.svg
        icons/fit.svg
        icons/servers.svg
        icons/history.svg
        icons/list.svg
        icons/more.svg
        icons/play.svg
        icons/pulse.svg
        icons/pencil.svg
        icons/sidebar.svg
        icons/scanlines.svg
        icons/textsize.svg
        icons/file.svg
        icons/up.svg
        icons/home.svg
        icons/refresh.svg
        icons/folder-plus.svg
        icons/upload.svg
        icons/download.svg
        icons/split.svg
        icons/export.svg
        icons/chevron.svg
        icons/check.svg
)

# Phosphor's own fonts, so it looks the same on every platform: any .ttf or
# .otf in fonts/ (see fonts/README.md). Loaded in main.cpp from :/fonts.
file(GLOB PHOSPHOR_FONTS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} fonts/*.ttf fonts/*.otf)
if(PHOSPHOR_FONTS)
    qt_add_resources(Phosphor phosphor_fonts PREFIX / FILES ${PHOSPHOR_FONTS})
endif()

target_include_directories(Phosphor PRIVATE src)

if(APPLE)
    # Credentials lists the Keychain items older versions saved
    target_link_libraries(Phosphor PRIVATE "-framework Security" "-framework CoreFoundation")
    # Session recording writes video with AVFoundation on macOS
    target_sources(Phosphor PRIVATE ${PHOSPHOR_MAC_VIDEO})
    target_link_libraries(Phosphor PRIVATE ${PHOSPHOR_MAC_VIDEO_LIBS})

    # Sign with the "Phosphor Code Signing" certificate when it's in the
    # Keychain, so the Keychain recognises every build as the same app and
    # doesn't ask again for saved passwords. Without it, the linker's ad-hoc
    # signature is kept. See packaging/macos/SIGNING.md.
    if(NOT DEFINED PHOSPHOR_CODESIGN_IDENTITY)
        execute_process(COMMAND security find-identity -p codesigning
                        OUTPUT_VARIABLE _identities ERROR_QUIET)
        if(_identities MATCHES "\"Phosphor Code Signing\"")
            set(PHOSPHOR_CODESIGN_IDENTITY "Phosphor Code Signing")
        else()
            set(PHOSPHOR_CODESIGN_IDENTITY "")
        endif()
    endif()
    set(PHOSPHOR_CODESIGN_IDENTITY "${PHOSPHOR_CODESIGN_IDENTITY}" CACHE STRING
        "Code signing identity for Phosphor.app (empty: ad-hoc)")
    if(PHOSPHOR_CODESIGN_IDENTITY)
        message(STATUS "Signing Phosphor.app as \"${PHOSPHOR_CODESIGN_IDENTITY}\"")
        add_custom_command(TARGET Phosphor POST_BUILD
            COMMAND codesign --force --sign "${PHOSPHOR_CODESIGN_IDENTITY}" "$<TARGET_BUNDLE_DIR:Phosphor>"
            VERBATIM)
    endif()
endif()

if(WIN32)
    # Program icon and version details for Explorer
    set(PHOSPHOR_ICO ${CMAKE_SOURCE_DIR}/packaging/windows/Phosphor.ico)
    configure_file(packaging/windows/phosphor.rc.in ${CMAKE_BINARY_DIR}/phosphor.rc @ONLY)
    target_sources(Phosphor PRIVATE ${CMAKE_BINARY_DIR}/phosphor.rc)
endif()

target_compile_definitions(Phosphor PRIVATE
    PHOSPHOR_VERSION="${PROJECT_VERSION}")

# Release builds (scripts/package-*.sh) can replace themselves with a newer
# release; other builds only say that there is one.
option(PHOSPHOR_SELF_UPDATE "Install new releases from GitHub (release packages)" OFF)
if(PHOSPHOR_SELF_UPDATE)
    target_compile_definitions(Phosphor PRIVATE PHOSPHOR_SELF_UPDATE)
endif()

target_link_libraries(Phosphor PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Svg
    Qt6::Network
    Qt6::SerialPort
    Qt6::Multimedia
    PkgConfig::VNCCLIENT
    PkgConfig::LIBCRYPTO
    PkgConfig::SODIUM
    PkgConfig::SPICE
    PkgConfig::FREERDP
    PkgConfig::LIBSSH
    PkgConfig::VTERM
    Qt6Keychain::Qt6Keychain
)

set_target_properties(Phosphor PROPERTIES
    MACOSX_BUNDLE_GUI_IDENTIFIER app.phosphor.Phosphor
    MACOSX_BUNDLE_BUNDLE_NAME Phosphor
    MACOSX_BUNDLE_ICON_FILE Phosphor.icns
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in
)

# End-to-end SFTP check against a real server (see tests/sftp_test.cpp).
# Not built by default: cmake --build build --target phosphor-sftp-test
add_executable(phosphor-sftp-test EXCLUDE_FROM_ALL
    tests/sftp_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/SshSession.h src/sessions/SshSession.cpp
    src/sessions/PortForwarder.h src/sessions/PortForwarder.cpp
    src/terminal/Terminal.h src/terminal/Terminal.cpp src/core/Preferences.h src/core/Preferences.cpp
    src/sftp/SftpWorker.h src/sftp/SftpWorker.cpp
    src/sftp/FileBrowser.h src/sftp/FileBrowser.cpp
    src/sftp/TransferList.h src/sftp/TransferList.cpp
)
target_include_directories(phosphor-sftp-test PRIVATE src)
target_link_libraries(phosphor-sftp-test PRIVATE Qt6::Gui PkgConfig::LIBSSH PkgConfig::VTERM)

# "Connect through" a jump host, end to end: cmake --build build --target phosphor-jump-test
# (tests/jump_test.cpp shows the Docker setup)
add_executable(phosphor-jump-test EXCLUDE_FROM_ALL
    tests/jump_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/SshSession.h src/sessions/SshSession.cpp
    src/sessions/PortForwarder.h src/sessions/PortForwarder.cpp
    src/terminal/Terminal.h src/terminal/Terminal.cpp src/core/Preferences.h src/core/Preferences.cpp
    src/sftp/SftpWorker.h src/sftp/SftpWorker.cpp
    src/sftp/FileBrowser.h src/sftp/FileBrowser.cpp
    src/sftp/TransferList.h src/sftp/TransferList.cpp
)
target_include_directories(phosphor-jump-test PRIVATE src)
target_link_libraries(phosphor-jump-test PRIVATE Qt6::Gui PkgConfig::LIBSSH PkgConfig::VTERM)

# Export and import files: cmake --build build --target phosphor-transfer-test
add_executable(phosphor-transfer-test EXCLUDE_FROM_ALL
    tests/transfer_test.cpp
    src/core/ConnectionTransfer.h src/core/ConnectionTransfer.cpp
    src/core/ConnectionStore.h src/core/ConnectionStore.cpp
    src/core/Credentials.h src/core/Credentials.cpp
    src/core/PreviewCache.h src/core/PreviewCache.cpp
    src/core/RdpFile.h src/core/RdpFile.cpp
)
target_include_directories(phosphor-transfer-test PRIVATE src)
target_link_libraries(phosphor-transfer-test PRIVATE Qt6::Quick PkgConfig::LIBCRYPTO PkgConfig::SODIUM Qt6Keychain::Qt6Keychain)
if(APPLE)
    target_link_libraries(phosphor-transfer-test PRIVATE "-framework Security" "-framework CoreFoundation")
endif()

# Keeping connections in sync through a folder: cmake --build build --target phosphor-sync-test
add_executable(phosphor-sync-test EXCLUDE_FROM_ALL
    tests/sync_test.cpp
    src/core/ConnectionSync.h src/core/ConnectionSync.cpp
    src/core/ConnectionStore.h src/core/ConnectionStore.cpp
    src/core/PreviewCache.h src/core/PreviewCache.cpp
    src/core/RdpFile.h src/core/RdpFile.cpp
)
target_include_directories(phosphor-sync-test PRIVATE src)
target_link_libraries(phosphor-sync-test PRIVATE Qt6::Quick)

# Groups: make, rename, move into, delete: cmake --build build --target phosphor-groups-test
add_executable(phosphor-groups-test EXCLUDE_FROM_ALL
    tests/groups_test.cpp
    src/core/ConnectionStore.h src/core/ConnectionStore.cpp
    src/core/PreviewCache.h src/core/PreviewCache.cpp
    src/core/RdpFile.h src/core/RdpFile.cpp
)
target_include_directories(phosphor-groups-test PRIVATE src)
target_link_libraries(phosphor-groups-test PRIVATE Qt6::Quick)

# A serial console against a pseudo-terminal: cmake --build build --target phosphor-serial-test
add_executable(phosphor-serial-test EXCLUDE_FROM_ALL
    tests/serial_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/SerialSession.h src/sessions/SerialSession.cpp
    src/core/SerialPorts.h src/core/SerialPorts.cpp
    src/terminal/Terminal.h src/terminal/Terminal.cpp src/core/Preferences.h src/core/Preferences.cpp
)
target_include_directories(phosphor-serial-test PRIVATE src)
target_link_libraries(phosphor-serial-test PRIVATE Qt6::Gui Qt6::SerialPort PkgConfig::VTERM)

# Cancelling an SSH connection is instant: cmake --build build --target phosphor-ssh-cancel-test
# (tests/vnc_auth_test.sh runs it against a silent server and an unreachable address)
add_executable(phosphor-ssh-cancel-test EXCLUDE_FROM_ALL
    tests/ssh_cancel_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/SshSession.h src/sessions/SshSession.cpp
    src/sessions/PortForwarder.h src/sessions/PortForwarder.cpp
    src/terminal/Terminal.h src/terminal/Terminal.cpp src/core/Preferences.h src/core/Preferences.cpp
    src/sftp/SftpWorker.h src/sftp/SftpWorker.cpp
    src/sftp/FileBrowser.h src/sftp/FileBrowser.cpp
    src/sftp/TransferList.h src/sftp/TransferList.cpp
)
target_include_directories(phosphor-ssh-cancel-test PRIVATE src)
target_link_libraries(phosphor-ssh-cancel-test PRIVATE Qt6::Gui PkgConfig::LIBSSH PkgConfig::VTERM)

install(TARGETS Phosphor BUNDLE DESTINATION . RUNTIME DESTINATION bin)

# End-to-end RDP clipboard check against a server that shares its clipboard
# between clients (see tests/rdp_clipboard_test.cpp).
add_executable(phosphor-rdp-clipboard-test EXCLUDE_FROM_ALL
    tests/rdp_clipboard_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/RdpSession.h src/sessions/RdpSession.cpp
    src/sessions/KeyMap.h src/sessions/KeyMap.cpp
)
target_include_directories(phosphor-rdp-clipboard-test PRIVATE src)
target_link_libraries(phosphor-rdp-clipboard-test PRIVATE Qt6::Gui PkgConfig::FREERDP)

# VNC sign-in against a real server: cmake --build build --target phosphor-vnc-auth-test
# (tests/vnc_auth_test.sh runs it against TigerVNC and wayvnc in Docker)
add_executable(phosphor-vnc-auth-test EXCLUDE_FROM_ALL
    tests/vnc_auth_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/VncSession.h src/sessions/VncSession.cpp
    src/sessions/VncCertificate.h src/sessions/VncCertificate.cpp
    src/sessions/VncRsaAes.h src/sessions/VncRsaAes.cpp
    src/core/AbortableSocket.h src/core/AbortableSocket.cpp
)
target_include_directories(phosphor-vnc-auth-test PRIVATE src)
target_link_libraries(phosphor-vnc-auth-test PRIVATE Qt6::Gui PkgConfig::VNCCLIENT PkgConfig::LIBCRYPTO)

# Losing the VNC server and reconnecting: cmake --build build --target phosphor-vnc-reconnect-test
# (tests/vnc_reconnect_test.sh runs it against wayvnc in Docker)
add_executable(phosphor-vnc-reconnect-test EXCLUDE_FROM_ALL
    tests/vnc_reconnect_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/VncSession.h src/sessions/VncSession.cpp
    src/sessions/VncCertificate.h src/sessions/VncCertificate.cpp
    src/sessions/VncRsaAes.h src/sessions/VncRsaAes.cpp
    src/core/AbortableSocket.h src/core/AbortableSocket.cpp
)
target_include_directories(phosphor-vnc-reconnect-test PRIVATE src)
target_link_libraries(phosphor-vnc-reconnect-test PRIVATE Qt6::Gui PkgConfig::VNCCLIENT PkgConfig::LIBCRYPTO)

# SPICE against QEMU: cmake --build build --target phosphor-spice-test
# (tests/spice_test.sh runs it against a QEMU virtual machine in Docker)
add_executable(phosphor-spice-test EXCLUDE_FROM_ALL
    tests/spice_test.cpp
    src/core/VvFile.h src/core/VvFile.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/SpiceLoop.h src/sessions/SpiceLoop.cpp
    src/sessions/SpiceSession.h src/sessions/SpiceSession.cpp
    src/sessions/SessionAudio.h src/sessions/SessionAudio.cpp
    src/sessions/VncCertificate.h src/sessions/VncCertificate.cpp
    src/core/AbortableSocket.h src/core/AbortableSocket.cpp
    src/sessions/KeyMap.h src/sessions/KeyMap.cpp
)
target_include_directories(phosphor-spice-test PRIVATE src)
target_link_libraries(phosphor-spice-test PRIVATE Qt6::Gui Qt6::Multimedia PkgConfig::SPICE PkgConfig::FREERDP PkgConfig::LIBCRYPTO)

# Session recording with stand-in sessions: cmake --build build --target phosphor-recording-test
add_executable(phosphor-recording-test EXCLUDE_FROM_ALL
    tests/recording_test.cpp
    src/sessions/Session.h src/sessions/Session.cpp
    src/sessions/SessionRecorder.h src/sessions/SessionRecorder.cpp
    src/terminal/Terminal.h src/terminal/Terminal.cpp
)
target_include_directories(phosphor-recording-test PRIVATE src)
target_link_libraries(phosphor-recording-test PRIVATE Qt6::Gui Qt6::Multimedia PkgConfig::VTERM)
if(APPLE)
    target_sources(phosphor-recording-test PRIVATE ${PHOSPHOR_MAC_VIDEO})
    target_link_libraries(phosphor-recording-test PRIVATE ${PHOSPHOR_MAC_VIDEO_LIBS})
endif()

# Checking for and verifying updates: cmake --build build --target phosphor-updater-test
add_executable(phosphor-updater-test EXCLUDE_FROM_ALL
    tests/updater_test.cpp
    src/core/Updater.h src/core/Updater.cpp
)
target_include_directories(phosphor-updater-test PRIVATE src)
target_link_libraries(phosphor-updater-test PRIVATE Qt6::Core Qt6::Network PkgConfig::SODIUM)

# Playing terminal recordings: cmake --build build --target phosphor-cast-player-test
add_executable(phosphor-cast-player-test EXCLUDE_FROM_ALL
    tests/cast_player_test.cpp
    src/sessions/CastPlayer.h src/sessions/CastPlayer.cpp
    src/terminal/Terminal.h src/terminal/Terminal.cpp
)
target_include_directories(phosphor-cast-player-test PRIVATE src)
target_link_libraries(phosphor-cast-player-test PRIVATE Qt6::Gui PkgConfig::VTERM)

# Nearby computers over mDNS: cmake --build build --target phosphor-nearby-test
add_executable(phosphor-nearby-test EXCLUDE_FROM_ALL
    tests/nearby_test.cpp
    src/core/NetworkBrowser.h src/core/NetworkBrowser.cpp
)
target_include_directories(phosphor-nearby-test PRIVATE src)
target_link_libraries(phosphor-nearby-test PRIVATE Qt6::Core Qt6::Network)

# OpenSSL still works after a VNC password check: cmake --build build --target phosphor-openssl-test
add_executable(phosphor-openssl-test EXCLUDE_FROM_ALL
    tests/openssl_test.cpp
    src/core/OpenSsl.h src/core/OpenSsl.cpp
)
target_include_directories(phosphor-openssl-test PRIVATE src)
target_link_libraries(phosphor-openssl-test PRIVATE Qt6::Core PkgConfig::VNCCLIENT PkgConfig::LIBCRYPTO)

# The SSH key picker's key finder: cmake --build build --target phosphor-sshkeys-test
add_executable(phosphor-sshkeys-test EXCLUDE_FROM_ALL
    tests/sshkeys_test.cpp
    src/core/SshKeys.h src/core/SshKeys.cpp
)
target_include_directories(phosphor-sshkeys-test PRIVATE src)
target_link_libraries(phosphor-sshkeys-test PRIVATE Qt6::Core)

# Password storage, under a test service name: cmake --build build --target phosphor-credentials-test
add_executable(phosphor-credentials-test EXCLUDE_FROM_ALL
    tests/credentials_test.cpp
    src/core/Credentials.h src/core/Credentials.cpp
)
target_include_directories(phosphor-credentials-test PRIVATE src)
target_link_libraries(phosphor-credentials-test PRIVATE Qt6::Core Qt6Keychain::Qt6Keychain)
if(APPLE)
    target_link_libraries(phosphor-credentials-test PRIVATE "-framework Security" "-framework CoreFoundation")
endif()

# AES-EAX against the published test vectors: cmake --build build --target phosphor-eax-test
add_executable(phosphor-eax-test EXCLUDE_FROM_ALL
    tests/eax_test.cpp
    src/sessions/VncRsaAes.h src/sessions/VncRsaAes.cpp
    src/core/AbortableSocket.h src/core/AbortableSocket.cpp
)
target_include_directories(phosphor-eax-test PRIVATE src)
target_link_libraries(phosphor-eax-test PRIVATE Qt6::Core PkgConfig::VNCCLIENT PkgConfig::LIBCRYPTO)

if(WIN32)
    # The RSA-AES relay uses Winsock directly (sockets, select).
    target_link_libraries(Phosphor PRIVATE ws2_32)
    target_link_libraries(phosphor-vnc-auth-test PRIVATE ws2_32)
    target_link_libraries(phosphor-vnc-reconnect-test PRIVATE ws2_32)
    target_link_libraries(phosphor-eax-test PRIVATE ws2_32)
    target_link_libraries(phosphor-spice-test PRIVATE ws2_32)
endif()
