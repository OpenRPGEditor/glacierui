add_executable(glacier_field_tests "${CMAKE_CURRENT_LIST_DIR}/test_fields.cpp")
target_link_libraries(glacier_field_tests PRIVATE glacier_ui)
add_test(NAME glacier_fields COMMAND glacier_field_tests)
set_tests_properties(glacier_fields PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")

add_executable(glacier_side_tab_tests "${CMAKE_CURRENT_LIST_DIR}/test_side_tabs.cpp")
target_link_libraries(glacier_side_tab_tests PRIVATE glacier_ui)
add_test(NAME glacier_side_tabs COMMAND glacier_side_tab_tests)
