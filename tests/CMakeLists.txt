# SPDX-FileCopyrightText: 2026 Gautier LABARRE
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)

function(rivage_test name)
    add_executable(${name} ${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE rivage_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    # Pas de fenêtre à ouvrir
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

rivage_test(tst_format)
rivage_test(tst_ignorerules)
rivage_test(tst_language)
rivage_test(tst_models)
rivage_test(tst_client fakedaemon.h)

# La courbe est copiée à l'identique dans le widget Plasma (un paquet Plasma doit être autonome) :
# on s'assure que les deux fichiers ne divergent pas
add_test(NAME sparkline_copies_identical
         COMMAND ${CMAKE_COMMAND} -E compare_files
                 ${PROJECT_SOURCE_DIR}/qml/Sparkline.qml
                 ${PROJECT_SOURCE_DIR}/plasmoid/org.rivage.monitor/contents/ui/Sparkline.qml)
