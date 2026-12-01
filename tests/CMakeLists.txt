# Tests that need no GPU and no network (they also run in CI).
# The worker's MP4 writer is compiled in too, for the round trip with the app's reader.
qt_add_executable(test_core test_core.cpp ${PROJECT_SOURCE_DIR}/engine/src/Mp4Writer.cpp)
target_include_directories(test_core PRIVATE ${PROJECT_SOURCE_DIR}/engine/src)
target_link_libraries(test_core PRIVATE brokkr_ui Qt6::Test)
target_compile_definitions(test_core PRIVATE BROKKR_CATALOG="${PROJECT_SOURCE_DIR}/app/catalog/models.json")
add_test(NAME core COMMAND test_core)
set_tests_properties(core PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
