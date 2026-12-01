# Tests that need no GPU and no network (they also run in CI).
qt_add_executable(test_core test_core.cpp)
target_link_libraries(test_core PRIVATE brokkr_ui Qt6::Test)
target_compile_definitions(test_core PRIVATE BROKKR_CATALOG="${PROJECT_SOURCE_DIR}/app/catalog/models.json")
add_test(NAME core COMMAND test_core)
set_tests_properties(core PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
