# SPDX-FileCopyrightText: 2026 Gautier LABARRE
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.21)
project(rivage VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
include(GNUInstallDirs)

option(RIVAGE_BUILD_TESTS "Compiler les tests (puis : ctest --test-dir build)" OFF)
option(RIVAGE_INSTALL_PLASMOID "Installer aussi le widget Plasma (share/plasma/plasmoids)" ON)
option(RIVAGE_DEV_QML_DIR "Développement : lire les .qml depuis $RIVAGE_QML_DIR (ne pas activer pour un paquet)" OFF)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 LinguistTools)
qt_standard_project_setup()
# Le module QML est embarqué dans l'exécutable (qrc:/qt/qml/Rivage) : l'application
# fonctionne partout où on la copie, sans fichiers QML à côté (Qt >= 6.5)
if(COMMAND qt_policy)
    qt_policy(SET QTP0001 NEW)
endif()

# Logique sans interface (client RPC, modèles, règles d'ignore) : partagée avec les tests
add_library(rivage_core STATIC
    src/transmissionclient.h src/transmissionclient.cpp
    src/jsonlistmodel.h src/jsonlistmodel.cpp
    src/torrentmodel.h src/torrentmodel.cpp
    src/jsonmodel.h src/jsonmodel.cpp
    src/ignorerules.h src/ignorerules.cpp
    src/language.h src/language.cpp
)
target_include_directories(rivage_core PUBLIC src)
target_link_libraries(rivage_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network)

# Optionnel : permet de sélectionner le fichier dans Dolphin au double-clic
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
# Logo embarqué : icône de la fenêtre (utile même hors installation)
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
# Les fichiers QML sont rangés dans qml/ mais exposés à la racine du module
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

# Traductions, embarquées dans l'exécutable (:/i18n/rivage_<langue>.qm). Les sources sont en français :
# rivage_en traduit tout, rivage_fr ne donne que les formes du pluriel. Mise à jour après avoir changé des textes :
#   cmake --build build --target update_translations   (Qt >= 6.7 ; sinon lupdate à la main)
qt_add_translations(rivage
    TS_FILES i18n/rivage_en.ts i18n/rivage_fr.ts
    RESOURCE_PREFIX /i18n
)

# Le .desktop contient le chemin absolu de l'exécutable : le lanceur n'a pas besoin que ~/.local/bin soit dans le PATH
configure_file(rivage.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/rivage.desktop @ONLY)

install(TARGETS rivage RUNTIME DESTINATION bin)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/rivage.desktop DESTINATION share/applications)
install(DIRECTORY icons/hicolor DESTINATION share/icons)
if(RIVAGE_INSTALL_PLASMOID)
    # Avec le préfixe ~/.local : même endroit que « kpackagetool6 --install » (relancer plasmashell ensuite)
    install(DIRECTORY plasmoid/org.rivage.monitor DESTINATION share/plasma/plasmoids)

    # Traductions du widget (gettext, comme tout Plasma) : textes source en anglais, plasmoid/po/<langue>.po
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
                    RENAME plasma_applet_org.rivage.monitor.mo)
        endforeach()
        add_custom_target(plasmoid_translations ALL DEPENDS ${plasmoid_mo_files})
    else()
        message(WARNING "msgfmt (gettext) introuvable : le widget Plasma sera installé sans traductions")
    endif()
endif()

if(RIVAGE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
