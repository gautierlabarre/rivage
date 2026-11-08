cmake_minimum_required(VERSION 3.21)
project(rivage VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)
qt_standard_project_setup()
# Le module QML est embarqué dans l'exécutable (qrc:/qt/qml/Rivage) : l'application
# fonctionne partout où on la copie, sans fichiers QML à côté (Qt >= 6.5)
if(COMMAND qt_policy)
    qt_policy(SET QTP0001 NEW)
endif()

qt_add_executable(rivage
    src/main.cpp
    src/transmissionclient.h src/transmissionclient.cpp
    src/torrentmodel.h src/torrentmodel.cpp
    src/kdecolors.h src/kdecolors.cpp
)

set(QML_SOURCES
    qml/Main.qml
    qml/Theme.qml
    qml/TorrentDelegate.qml
    qml/AddDialog.qml
    qml/SettingsDialog.qml
    qml/IconButton.qml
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

target_link_libraries(rivage PRIVATE
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)

# Optionnel : permet de sélectionner le fichier dans Dolphin au double-clic
find_package(Qt6 QUIET COMPONENTS DBus)
if(Qt6DBus_FOUND)
    target_link_libraries(rivage PRIVATE Qt6::DBus)
    target_compile_definitions(rivage PRIVATE HAVE_QTDBUS)
endif()

# Le .desktop contient le chemin absolu de l'exécutable : le lanceur n'a pas besoin que ~/.local/bin soit dans le PATH
configure_file(rivage.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/rivage.desktop @ONLY)

install(TARGETS rivage RUNTIME DESTINATION bin)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/rivage.desktop DESTINATION share/applications)
install(FILES icons/rivage.svg DESTINATION share/icons/hicolor/scalable/apps)
