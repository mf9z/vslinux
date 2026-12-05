# Core library: everything except main(), so the tests can link against it.
add_library(novacore STATIC
    core/Settings.cpp            core/Settings.h
    core/Theme.cpp               core/Theme.h
    core/ThemeManager.cpp        core/ThemeManager.h
    core/IconProvider.cpp        core/IconProvider.h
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

# Icons and themes are compiled into the library (Q_INIT_RESOURCE in main).
set_target_properties(novacore PROPERTIES AUTORCC ON)
target_include_directories(novacore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(novacore PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::Concurrent)
target_compile_definitions(novacore PUBLIC
    NOVA_VERSION="${PROJECT_VERSION}"
    QT_USE_QSTRINGBUILDER
    QT_NO_FOREACH)
target_compile_options(novacore PUBLIC
    -Wall -Wextra -Wno-unused-parameter
    $<$<BOOL:${NOVA_NATIVE}>:-march=native>)

qt_add_executable(novastudio main.cpp)
target_link_libraries(novastudio PRIVATE novacore)
set_target_properties(novastudio PROPERTIES OUTPUT_NAME novastudio)

include(GNUInstallDirs)
install(TARGETS novastudio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_SOURCE_DIR}/packaging/novastudio.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${CMAKE_SOURCE_DIR}/resources/icons/app/novastudio.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
