# Unit and integration tests (QtTest). Run with: ctest --preset release
function(vsl_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE vslcore Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    # Headless, and isolated from the developer's real settings.
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/home/config;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/home/data;XDG_CACHE_HOME=${CMAKE_CURRENT_BINARY_DIR}/home/cache"
        TIMEOUT 120)
endfunction()

vsl_add_test(tst_diagnosticparser)
vsl_add_test(tst_cpplexer)
vsl_add_test(tst_gdbmiparser)
vsl_add_test(tst_theme)
vsl_add_test(tst_solution)
vsl_add_test(tst_breakpoints)
vsl_add_test(tst_buildmanager)
vsl_add_test(tst_debugger)
vsl_add_test(tst_perf)
vsl_add_test(tst_quickrun)
vsl_add_test(tst_updater)
