# Core library: everything except main(), so the tests can link against it.
add_library(vslcore STATIC
    core/Settings.cpp            core/Settings.h
    core/Theme.cpp               core/Theme.h
    core/ThemeManager.cpp        core/ThemeManager.h
    core/IconProvider.cpp        core/IconProvider.h
    core/Updater.cpp             core/Updater.h
    project/Solution.cpp         project/Solution.h
    project/ProjectTemplates.cpp project/ProjectTemplates.h
    build/Diagnostic.h
    build/DiagnosticParser.cpp   build/DiagnosticParser.h
    build/BuildManager.cpp       build/BuildManager.h
    build/Runner.cpp             build/Runner.h
    build/LiveAnalyzer.cpp       build/LiveAnalyzer.h
    debug/GdbMiParser.cpp        debug/GdbMiParser.h
    debug/Debugger.cpp           debug/Debugger.h
    debug/BreakpointStore.cpp    debug/BreakpointStore.h
    editor/CppLexer.cpp          editor/CppLexer.h
    editor/CppHighlighter.cpp    editor/CppHighlighter.h
    editor/CodeEditor.cpp        editor/CodeEditor.h
    editor/Completer.cpp         editor/Completer.h
    editor/FindBar.cpp           editor/FindBar.h
    editor/EditorView.cpp        editor/EditorView.h
    editor/DocumentTabs.cpp      editor/DocumentTabs.h
    panels/SolutionExplorer.cpp  panels/SolutionExplorer.h
    panels/OutputPane.cpp        panels/OutputPane.h
    panels/ErrorList.cpp         panels/ErrorList.h
    panels/PropertiesPane.cpp    panels/PropertiesPane.h
    panels/TerminalPane.cpp      panels/TerminalPane.h
    panels/TaskList.cpp          panels/TaskList.h
    panels/FindResults.cpp       panels/FindResults.h
    panels/DebugPanes.cpp        panels/DebugPanes.h
    panels/ToolWindowHeader.cpp  panels/ToolWindowHeader.h
    dialogs/StartWindow.cpp      dialogs/StartWindow.h
    dialogs/NewProjectDialog.cpp dialogs/NewProjectDialog.h
    dialogs/AddNewItemDialog.cpp dialogs/AddNewItemDialog.h
    dialogs/OptionsDialog.cpp    dialogs/OptionsDialog.h
    dialogs/ThemeEditorPage.cpp  dialogs/ThemeEditorPage.h
    dialogs/ProjectPropertiesDialog.cpp dialogs/ProjectPropertiesDialog.h
    dialogs/FindInFilesDialog.cpp dialogs/FindInFilesDialog.h
    dialogs/AboutDialog.cpp      dialogs/AboutDialog.h
    ui/TitleBar.cpp              ui/TitleBar.h
    ui/CommandSearch.cpp         ui/CommandSearch.h
    ui/MainWindow.cpp            ui/MainWindow.h
    ui/MainWindowActions.cpp
    ${CMAKE_SOURCE_DIR}/resources/resources.qrc
)

# The commit the binary is built from (vsl_commit.h), refreshed on every build
# but only rewritten when it changes.
set(VSL_GENERATED ${CMAKE_BINARY_DIR}/generated)
execute_process(COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${VSL_GENERATED}/vsl_commit.h
                -P ${CMAKE_SOURCE_DIR}/cmake/GitCommit.cmake)
add_custom_target(vsl_commit
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_SOURCE_DIR} -DOUT=${VSL_GENERATED}/vsl_commit.h
            -P ${CMAKE_SOURCE_DIR}/cmake/GitCommit.cmake
    BYPRODUCTS ${VSL_GENERATED}/vsl_commit.h
    VERBATIM)
add_dependencies(vslcore vsl_commit)
target_include_directories(vslcore PRIVATE ${VSL_GENERATED})

# Self-updater, for installs made by scripts/install.sh. Only Updater.cpp sees
# these paths, so toggling the option doesn't rebuild everything.
if(VSL_UPDATER)
    set_source_files_properties(core/Updater.cpp PROPERTIES COMPILE_DEFINITIONS
        "VSL_UPDATER=1;VSL_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\";VSL_BUILD_DIR=\"${CMAKE_BINARY_DIR}\";VSL_INSTALL_PREFIX=\"${CMAKE_INSTALL_PREFIX}\"")
endif()

# Icons and themes are compiled into the library (Q_INIT_RESOURCE in main).
set_target_properties(vslcore PROPERTIES AUTORCC ON)
target_include_directories(vslcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(vslcore PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::Concurrent)
target_compile_definitions(vslcore PUBLIC
    VSL_VERSION="${PROJECT_VERSION}"
    QT_USE_QSTRINGBUILDER
    QT_NO_FOREACH)
target_compile_options(vslcore PUBLIC
    -Wall -Wextra -Wno-unused-parameter
    $<$<BOOL:${VSL_NATIVE}>:-march=native>)

qt_add_executable(vslinux main.cpp)
target_link_libraries(vslinux PRIVATE vslcore)
set_target_properties(vslinux PROPERTIES OUTPUT_NAME vslinux)

include(GNUInstallDirs)
install(TARGETS vslinux RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# Absolute Exec path, so the menu entry works even when the install prefix
# (~/.local for scripts/install.sh) isn't on the desktop session's PATH.
configure_file(${CMAKE_SOURCE_DIR}/packaging/vslinux.desktop.in ${CMAKE_BINARY_DIR}/vslinux.desktop @ONLY)
install(FILES ${CMAKE_BINARY_DIR}/vslinux.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/app/vslinux.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
