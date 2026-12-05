# SPDX-FileCopyrightText: 2026 Gautier LABARRE
# SPDX-License-Identifier: GPL-3.0-or-later

find_package(Qt6 REQUIRED COMPONENTS Test)

function(rivage_test name)
    add_executable(${name} ${name}.cpp ${ARGN})
    target_link_libraries(${name} PRIVATE rivage_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    # No window to open
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

rivage_test(tst_format)
rivage_test(tst_ignorerules)
rivage_test(tst_language)
rivage_test(tst_models)
rivage_test(tst_client fakedaemon.h)

# The widget's metadata.json and the AppStream releases repeat the project version: they must not drift apart
add_test(NAME versions_match
         COMMAND ${CMAKE_COMMAND}
                 -DMETADATA=${PROJECT_SOURCE_DIR}/plasmoid/io.github.gautierlabarre.rivage.monitor/metadata.json
                 -DMETAINFO=${PROJECT_SOURCE_DIR}/io.github.gautierlabarre.Rivage.metainfo.xml
                 -DEXPECTED=${PROJECT_VERSION}
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/check_plasmoid_version.cmake)

# The graph is copied verbatim into the Plasma widget (a Plasma package must be self-contained):
# make sure the two files do not diverge
add_test(NAME sparkline_copies_identical
         COMMAND ${CMAKE_COMMAND} -E compare_files
                 ${PROJECT_SOURCE_DIR}/qml/Sparkline.qml
                 ${PROJECT_SOURCE_DIR}/plasmoid/io.github.gautierlabarre.rivage.monitor/contents/ui/Sparkline.qml)
