# SPDX-FileCopyrightText: 2026 Gautier LABARRE
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.21)
project(rivage VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

# Application ID (reverse DNS): desktop file, icon and Wayland app_id share it
set(RIVAGE_APP_ID io.github.gautierlabarre.Rivage)

option(RIVAGE_BUILD_TESTS "Build the tests (then: ctest --test-dir build)" OFF)
option(RIVAGE_INSTALL_PLASMOID "Also install the Plasma widget (share/plasma/plasmoids)" ON)
option(RIVAGE_USE_KEYCHAIN "Store the RPC password in the desktop secret store (needs QtKeychain for Qt 6)" ON)
option(RIVAGE_DEV_QML_DIR "Development: read the .qml files from $RIVAGE_QML_DIR (never enable in a package)" OFF)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 LinguistTools)
qt_standard_project_setup()
# The QML module is embedded in the executable (qrc:/qt/qml/Rivage): the application
# runs wherever it is copied, with no QML files next to it (Qt >= 6.5)
if(COMMAND qt_policy)
    qt_policy(SET QTP0001 NEW)
endif()

# UI-less logic (RPC client, models, ignore rules): shared with the tests
add_library(rivage_core STATIC
    src/transmissionclient.h src/transmissionclient.cpp
    src/jsonlistmodel.h src/jsonlistmodel.cpp
    src/torrentmodel.h src/torrentmodel.cpp
    src/jsonmodel.h src/jsonmodel.cpp
    src/ignorerules.h src/ignorerules.cpp
    src/language.h src/language.cpp
    src/secretstore.h src/secretstore.cpp
)
target_include_directories(rivage_core PUBLIC src)
target_compile_definitions(rivage_core PUBLIC RIVAGE_APP_ID="${RIVAGE_APP_ID}" RIVAGE_VERSION="${PROJECT_VERSION}")
target_link_libraries(rivage_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network)

# RPC password in KWallet / Secret Service rather than in the settings file
if(RIVAGE_USE_KEYCHAIN)
    find_package(Qt6Keychain QUIET)
    if(Qt6Keychain_FOUND)
        target_link_libraries(rivage_core PUBLIC Qt6Keychain::Qt6Keychain)
        target_compile_definitions(rivage_core PUBLIC HAVE_QTKEYCHAIN)
    else()
        message(WARNING "QtKeychain (Qt 6) not found: the RPC password will be stored in the settings file "
                        "(owner-only permissions). Install qtkeychain-qt6 / qt6keychain-dev, "
                        "or pass -DRIVAGE_USE_KEYCHAIN=OFF to silence this warning.")
    endif()
endif()

# Optional: lets a double-click select the file in Dolphin
find_package(Qt6 QUIET COMPONENTS DBus)
if(Qt6DBus_FOUND)
    target_link_libraries(rivage_core PUBLIC Qt6::DBus)
    target_compile_definitions(rivage_core PUBLIC HAVE_QTDBUS)
endif()

qt_add_executable(rivage
    src/main.cpp
    src/kdecolors.h src/kdecolors.cpp
    src/singleinstance.h src/singleinstance.cpp
)
# Embedded logo: window icon (useful even when not installed)
qt_add_resources(rivage rivage_icons PREFIX /icons FILES icons/rivage.png)

set(QML_SOURCES
    qml/Main.qml
    qml/Theme.qml
    qml/TorrentDelegate.qml
    qml/AddDialog.qml
    qml/SettingsDialog.qml
    qml/DetailsPanel.qml
    qml/IconButton.qml
    qml/SegmentedControl.qml
    qml/Sparkline.qml
)
# QML files live in qml/ but are exposed at the root of the module
foreach(f ${QML_SOURCES})
    get_filename_component(base ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${base})
endforeach()
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(rivage
    URI Rivage
    VERSION 1.0
    QML_FILES ${QML_SOURCES}
)

if(RIVAGE_DEV_QML_DIR)
    target_compile_definitions(rivage PRIVATE RIVAGE_DEV_QML_DIR)
endif()

target_link_libraries(rivage PRIVATE
    rivage_core Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)

# Translations, embedded in the executable (:/i18n/rivage_<lang>.qm). Source strings are in English:
# rivage_fr translates everything, rivage_en only holds the plural forms. To update after changing strings:
#   cmake --build build --target update_translations   (Qt >= 6.7; otherwise run lupdate by hand)
qt_add_translations(rivage
    TS_FILES i18n/rivage_en.ts i18n/rivage_fr.ts
    RESOURCE_PREFIX /i18n
)

# The .desktop file holds the absolute path of the executable: the launcher does not need ~/.local/bin in PATH
configure_file(${RIVAGE_APP_ID}.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/${RIVAGE_APP_ID}.desktop @ONLY)

install(TARGETS rivage RUNTIME DESTINATION bin)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${RIVAGE_APP_ID}.desktop DESTINATION share/applications)
install(DIRECTORY icons/hicolor DESTINATION share/icons)
# AppStream metadata (software centres, Flathub, AppImage catalogues)
install(FILES ${RIVAGE_APP_ID}.metainfo.xml DESTINATION share/metainfo)
if(RIVAGE_INSTALL_PLASMOID)
    # With the ~/.local prefix: same place as "kpackagetool6 --install" (restart plasmashell afterwards)
    install(DIRECTORY plasmoid/io.github.gautierlabarre.rivage.monitor DESTINATION share/plasma/plasmoids)

    # Widget translations (gettext, like the rest of Plasma): English source strings, plasmoid/po/<lang>.po
    find_package(Gettext)
    if(GETTEXT_MSGFMT_EXECUTABLE)
        set(plasmoid_mo_files)
        foreach(lang fr)
            set(mo ${CMAKE_CURRENT_BINARY_DIR}/plasmoid-${lang}.mo)
            add_custom_command(OUTPUT ${mo}
                COMMAND ${GETTEXT_MSGFMT_EXECUTABLE} --check -o ${mo} ${CMAKE_CURRENT_SOURCE_DIR}/plasmoid/po/${lang}.po
                DEPENDS plasmoid/po/${lang}.po
                VERBATIM)
            list(APPEND plasmoid_mo_files ${mo})
            install(FILES ${mo} DESTINATION ${CMAKE_INSTALL_LOCALEDIR}/${lang}/LC_MESSAGES
                    RENAME plasma_applet_io.github.gautierlabarre.rivage.monitor.mo)
        endforeach()
        add_custom_target(plasmoid_translations ALL DEPENDS ${plasmoid_mo_files})
    else()
        message(WARNING "msgfmt (gettext) not found: the Plasma widget will be installed without translations")
    endif()
endif()

if(RIVAGE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
