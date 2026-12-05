# Unit and integration tests (QtTest). Run with: ctest --preset release
function(nova_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE novacore Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    # Headless, and isolated from the developer's real settings.
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/home/config;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/home/data;XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/home/cache"
        TIMEOUT 120)
endfunction()

nova_add_test(tst_diagnosticparser)
nova_add_test(tst_cpplexer)
nova_add_test(tst_gdbmiparser)
nova_add_test(tst_theme)
nova_add_test(tst_solution)
nova_add_test(tst_breakpoints)
nova_add_test(tst_buildmanager)
nova_add_test(tst_debugger)
