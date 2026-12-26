add_executable(glacier_field_tests "${CMAKE_CURRENT_LIST_DIR}/test_fields.cpp")
target_link_libraries(glacier_field_tests PRIVATE glacier_ui)
add_test(NAME glacier_fields COMMAND glacier_field_tests)
set_tests_properties(glacier_fields PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")

add_executable(glacier_side_tab_tests "${CMAKE_CURRENT_LIST_DIR}/test_side_tabs.cpp")
target_link_libraries(glacier_side_tab_tests PRIVATE glacier_ui)
add_test(NAME glacier_side_tabs COMMAND glacier_side_tab_tests)

add_executable(glacier_plain_text_tests "${CMAKE_CURRENT_LIST_DIR}/test_plain_text.cpp")
target_include_directories(glacier_plain_text_tests PRIVATE src)
target_link_libraries(glacier_plain_text_tests PRIVATE glacier_ui)
add_test(NAME glacier_plain_text COMMAND glacier_plain_text_tests)
set_tests_properties(glacier_plain_text PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")

add_executable(glacier_scroll_area_tests "${CMAKE_CURRENT_LIST_DIR}/test_scroll_area.cpp")
target_link_libraries(glacier_scroll_area_tests PRIVATE glacier_ui)
add_test(NAME glacier_scroll_area COMMAND glacier_scroll_area_tests)
set_tests_properties(glacier_scroll_area PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")

add_executable(glacier_developer_layout_tests "${CMAKE_CURRENT_LIST_DIR}/test_developer_layout.cpp")
target_link_libraries(glacier_developer_layout_tests PRIVATE glacier_ui)
glacier_compile_layout(glacier_developer_layout_tests tests/fixtures/Developer.ui.json DEVELOPER)
add_test(NAME glacier_developer_layout COMMAND glacier_developer_layout_tests
  "${CMAKE_CURRENT_LIST_DIR}/fixtures/Developer.ui.json")
set_tests_properties(glacier_developer_layout PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
