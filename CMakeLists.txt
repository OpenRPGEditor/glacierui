cmake_minimum_required(VERSION 3.25)
project(GlacierUI VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GLACIER_WITH_SDL3 "Enable the default SDL3 GPU/Window backend" ON)
option(GLACIER_WITH_GRC "Build grc and embed resources in applications" OFF)
option(GLACIER_WITH_SVG "Render SVG images with librsvg when available" ON)
option(GLACIER_DEV_LAYOUTS "Reconstruct layout JSON from C++ definitions in Debug builds" ON)
option(GLACIER_BUILD_TESTS "Build GlacierUI unit tests" ON)
option(GLACIER_BUILD_EXAMPLES "Build GlacierUI examples" ON)

add_library(glacier_ui STATIC
  src/core/Application.cpp
  src/core/MoLoader.cpp
  src/core/Translation.cpp
  src/core/LayoutDirection.cpp
  src/core/LineDiff.cpp
  src/core/ClipboardManager.cpp
  src/core/Cursor.cpp
  src/core/Keyboard.cpp
  src/core/DiagnosticBag.cpp
  src/core/Font.cpp
  src/core/SystemFonts.cpp
  src/core/Image.cpp
  src/core/Object.cpp
  src/core/Process.cpp
  src/core/Resource.cpp
  src/core/Settings.cpp
  src/core/SettingsManager.cpp
  src/core/TextShaper.cpp
  src/core/Theme.cpp
  src/core/SystemTheme.cpp
  src/core/StyleSheet.cpp
  src/core/CssLexer.cpp
  src/dock/DockManager.cpp
  src/dock/DockLayout.cpp
  src/dock/DockWidget.cpp
  src/layout/BoxLayout.cpp
  src/layout/GridLayout.cpp
  src/layout/Spring.cpp
  src/layout/Layout.cpp
  src/util/Utilities.cpp
  src/widgets/bars/MenuBar.cpp
  src/widgets/bars/StatusBar.cpp
  src/widgets/bars/ToolBar.cpp
  src/widgets/bars/ToolBarManager.cpp
  src/widgets/buttons/AbstractButton.cpp
  src/widgets/buttons/CheckBox.cpp
  src/widgets/buttons/PushButton.cpp
  src/widgets/buttons/RadioButton.cpp
  src/widgets/containers/GroupBox.cpp
  src/widgets/containers/HeaderedGroupBox.cpp
  src/widgets/containers/JsonLayout.cpp
  src/widgets/containers/LayoutEditor.cpp
  src/widgets/containers/LayoutEditorModes.cpp
  src/widgets/containers/LayoutProperties.cpp
  src/widgets/containers/ScrollArea.cpp
  src/widgets/containers/Splitter.cpp
  src/widgets/containers/SideTabBar.cpp
  src/widgets/containers/TabWidget.cpp
  src/widgets/core/FocusChain.cpp
  src/widgets/core/Widget.cpp
  src/widgets/dialogs/Dialog.cpp
  src/widgets/dialogs/ModalStack.cpp
  src/widgets/dialogs/FileDialog.cpp
  src/widgets/dialogs/Wizard.cpp
  src/widgets/dialogs/file/FileBrowser.cpp
  src/widgets/dialogs/DialogButtonBox.cpp
  src/widgets/display/Label.cpp
  src/widgets/display/MultiLineLabel.cpp
  src/widgets/display/Toasts.cpp
  src/widgets/display/ToolTip.cpp
  src/widgets/display/ProgressBar.cpp
  src/widgets/input/AbstractSlider.cpp
  src/widgets/input/ComboBox.cpp
  src/widgets/input/Dial.cpp
  src/widgets/input/DoubleSpinBox.cpp
  src/widgets/input/LineEdit.cpp
  src/widgets/input/PlainTextLayout.cpp
  src/widgets/input/TextEdit.cpp
  src/widgets/input/ScriptEditor.cpp
  src/widgets/input/ScrollBar.cpp
  src/widgets/input/Slider.cpp
  src/widgets/input/SpinBox.cpp
  src/widgets/views/TableView.cpp
  src/widgets/views/DiffView.cpp
  src/widgets/views/DiffMerge.cpp
  src/widgets/views/TreeView.cpp
  src/widgets/views/TreeViewDrag.cpp
  src/widgets/windows/Window.cpp
)
add_library(Glacier::UI ALIAS glacier_ui)

target_include_directories(glacier_ui
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_compile_features(glacier_ui PUBLIC cxx_std_23)

if(MSVC)
  target_compile_options(glacier_ui PRIVATE /W4 /permissive-)
else()
  target_compile_options(glacier_ui PRIVATE -Wall -Wextra -Wpedantic)
endif()

find_package(PkgConfig REQUIRED)
include(vendor/Dependencies.cmake)
include(src/render/Renderers.cmake)

if(WIN32)
  target_sources(glacier_ui PRIVATE src/platform/windows/Process.cpp)
else()
  target_sources(glacier_ui PRIVATE src/platform/posix/Process.cpp)
endif()

if(WIN32)
  target_sources(glacier_ui PRIVATE src/platform/windows/Clipboard.cpp)
elseif(GLACIER_WITH_SDL3)
  target_sources(glacier_ui PRIVATE src/platform/sdl/Clipboard.cpp)
else()
  target_sources(glacier_ui PRIVATE src/platform/NoClipboard.cpp)
endif()
if(GLACIER_WITH_SVG)
  pkg_check_modules(RSVG QUIET IMPORTED_TARGET librsvg-2.0>=2.52)
  if(RSVG_FOUND)
    target_link_libraries(glacier_ui PRIVATE PkgConfig::RSVG)
    target_compile_definitions(glacier_ui PUBLIC GLACIER_HAVE_SVG=1)
  else()
    message(STATUS "librsvg unavailable, using PNG icons")
  endif()
endif()
if(WIN32)
  target_sources(glacier_ui PRIVATE src/platform/windows/Desktop.cpp)
  target_link_libraries(glacier_ui PRIVATE user32 gdi32 shell32 ole32 uuid dwrite uxtheme)
elseif(APPLE)
  enable_language(OBJCXX)
  target_sources(glacier_ui PRIVATE src/platform/macos/Desktop.mm)
  set_source_files_properties(src/core/SettingsManager.cpp PROPERTIES LANGUAGE OBJCXX)
  set_property(TARGET glacier_ui PROPERTY OBJCXX_STANDARD 23)
  target_link_libraries(glacier_ui PRIVATE "-framework AppKit" "-framework CoreText")
else()
  target_sources(glacier_ui PRIVATE src/platform/linux/Freedesktop.cpp
    src/platform/linux/GnomeDesktop.cpp src/platform/linux/PlasmaDesktop.cpp)
  pkg_check_modules(FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
  target_link_libraries(glacier_ui PRIVATE PkgConfig::FONTCONFIG)
  pkg_check_modules(GIO QUIET IMPORTED_TARGET gio-2.0)
  if(GIO_FOUND)
    target_link_libraries(glacier_ui PRIVATE PkgConfig::GIO)
    target_compile_definitions(glacier_ui PRIVATE GLACIER_HAVE_GIO=1)
  endif()
  pkg_check_modules(GTK3 QUIET IMPORTED_TARGET gtk+-3.0)
  if(GTK3_FOUND)
    target_link_libraries(glacier_ui PRIVATE PkgConfig::GTK3)
    target_compile_definitions(glacier_ui PRIVATE GLACIER_HAVE_GTK3=1)
  endif()
endif()
pkg_check_modules(FRIBIDI REQUIRED IMPORTED_TARGET fribidi)
target_link_libraries(glacier_ui PRIVATE PNG::PNG Freetype::Freetype PkgConfig::FRIBIDI)
target_compile_definitions(glacier_ui PUBLIC GLACIER_WITH_HARFBUZZ=1
  PRIVATE GLACIER_ASSET_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT GLACIER_WITH_GRC)
  file(COPY assets/fonts assets/icons DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/assets")
endif()

if(GLACIER_BUILD_TESTS)
  enable_testing()
  add_executable(glacier_row_selection_tests tests/test_row_selection.cpp)
  target_include_directories(glacier_row_selection_tests PRIVATE include)
  add_test(NAME glacier_row_selection COMMAND glacier_row_selection_tests)


  add_executable(glacier_modal_stack_tests tests/test_modal_stack.cpp)
  target_link_libraries(glacier_modal_stack_tests PRIVATE glacier_ui)
  add_test(NAME glacier_modal_stack COMMAND glacier_modal_stack_tests)

  add_executable(glacier_disclosure_tests tests/test_disclosure.cpp)
  target_link_libraries(glacier_disclosure_tests PRIVATE glacier_ui)
  add_test(NAME glacier_disclosure COMMAND glacier_disclosure_tests)
  add_executable(glacier_dock_margins_tests tests/test_dock_margins.cpp)
  target_link_libraries(glacier_dock_margins_tests PRIVATE glacier_ui)
  add_test(NAME glacier_dock_margins COMMAND glacier_dock_margins_tests)

  add_executable(glacier_dock_focus_tests tests/test_dock_focus.cpp)
  target_link_libraries(glacier_dock_focus_tests PRIVATE glacier_ui)
  add_test(NAME glacier_dock_focus COMMAND glacier_dock_focus_tests)

  add_executable(glacier_process_tests tests/test_process.cpp)
  target_link_libraries(glacier_process_tests PRIVATE glacier_ui)
  add_test(NAME glacier_process COMMAND glacier_process_tests)
  set_tests_properties(glacier_process PROPERTIES TIMEOUT 20 ENVIRONMENT "GLACIER_PROCESS_REMOVE_ME=parent")

  # The existing test executables use assertions for both setup and checks.
  if(MSVC)
    set(GLACIER_ASSERTIONS /UNDEBUG)
  else()
    set(GLACIER_ASSERTIONS -UNDEBUG)
  endif()
  add_executable(glacier_mo_versions tests/test_mo_versions.cpp)
  target_link_libraries(glacier_mo_versions PRIVATE glacier_ui)
  add_test(NAME glacier_mo_versions COMMAND glacier_mo_versions "${CMAKE_CURRENT_BINARY_DIR}/mo-test")

  add_executable(glacier_direction_tests tests/test_layout_direction.cpp)
  target_link_libraries(glacier_direction_tests PRIVATE glacier_ui)
  add_test(NAME glacier_layout_direction COMMAND glacier_direction_tests)

  add_executable(glacier_translation_tests tests/test_translation.cpp)
  target_link_libraries(glacier_translation_tests PRIVATE glacier_ui)
  add_test(NAME glacier_translation COMMAND glacier_translation_tests "${CMAKE_CURRENT_BINARY_DIR}/translation-test")

  add_executable(glacier_file_dialog_tests tests/test_file_dialog.cpp)
  target_link_libraries(glacier_file_dialog_tests PRIVATE glacier_ui)
  add_test(NAME glacier_file_dialog COMMAND glacier_file_dialog_tests)
  set_tests_properties(glacier_file_dialog PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")

  add_executable(glacier_wizard_tests tests/test_wizard.cpp)
  target_link_libraries(glacier_wizard_tests PRIVATE glacier_ui)
  add_test(NAME glacier_wizard_tests COMMAND glacier_wizard_tests)

  include(tests/CMakeLists.txt)

  add_executable(glacier_interaction_tests tests/test_interactions.cpp)
  target_link_libraries(glacier_interaction_tests PRIVATE glacier_ui)
  add_test(NAME glacier_interaction_tests COMMAND glacier_interaction_tests)

  add_executable(glacier_tab_tests tests/test_tabs.cpp)
  target_link_libraries(glacier_tab_tests PRIVATE glacier_ui)
  target_compile_options(glacier_tab_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_tab_tests COMMAND glacier_tab_tests)

  if(GLACIER_WITH_SDL3 AND NOT WIN32)
    add_executable(glacier_clipboard_tests tests/test_clipboard.cpp)
    target_link_libraries(glacier_clipboard_tests PRIVATE glacier_ui)
    target_compile_options(glacier_clipboard_tests PRIVATE ${GLACIER_ASSERTIONS})
    add_test(NAME glacier_clipboard COMMAND glacier_clipboard_tests)
    set_tests_properties(glacier_clipboard PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
  endif()

  add_executable(glacier_toasts_tests tests/test_toasts.cpp)
  target_link_libraries(glacier_toasts_tests PRIVATE glacier_ui)
  add_test(NAME glacier_toasts COMMAND glacier_toasts_tests)

  add_executable(glacier_headered_group_tests tests/test_headered_group_box.cpp)
  target_link_libraries(glacier_headered_group_tests PRIVATE glacier_ui)
  add_test(NAME glacier_headered_group_tests COMMAND glacier_headered_group_tests)

  add_executable(glacier_line_diff_tests tests/test_line_diff.cpp)
  target_link_libraries(glacier_line_diff_tests PRIVATE glacier_ui)
  target_compile_options(glacier_line_diff_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_line_diff COMMAND glacier_line_diff_tests)

  add_executable(glacier_core_tests tests/test_core.cpp)
  target_link_libraries(glacier_core_tests PRIVATE glacier_ui)
  target_compile_options(glacier_core_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_core_tests COMMAND glacier_core_tests)
  set_tests_properties(glacier_core_tests PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")

  if(GLACIER_WITH_SDL3 AND TARGET SDL3::SDL3)
    add_executable(glacier_hidpi_tests tests/test_hidpi.cpp)
    target_link_libraries(glacier_hidpi_tests PRIVATE glacier_ui)
    add_test(NAME glacier_hidpi COMMAND glacier_hidpi_tests)
    set_tests_properties(glacier_hidpi PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
    add_executable(glacier_gpu_headless_tests tests/test_gpu_headless.cpp)
    target_link_libraries(glacier_gpu_headless_tests PRIVATE glacier_ui)
    target_compile_options(glacier_gpu_headless_tests PRIVATE ${GLACIER_ASSERTIONS})
    add_test(NAME glacier_gpu_headless_opengl COMMAND glacier_gpu_headless_tests)
    set_tests_properties(glacier_gpu_headless_opengl PROPERTIES
      ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl"
    )
    add_test(NAME glacier_gpu_headless_vulkan COMMAND glacier_gpu_headless_tests)
    set_tests_properties(glacier_gpu_headless_vulkan PROPERTIES
      ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=vulkan"
    )
  endif()
endif()

if(GLACIER_BUILD_EXAMPLES)
  add_executable(glacier_minimal examples/minimal.cpp)
  target_link_libraries(glacier_minimal PRIVATE glacier_ui)
  if(GLACIER_BUILD_TESTS)
    add_test(NAME minimal_example COMMAND glacier_minimal --smoke)
    set_tests_properties(minimal_example PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=opengl")
  endif()
  add_executable(glacier_demo examples/main_demo.cpp)
  target_link_libraries(glacier_demo PRIVATE glacier_ui)

endif()

if(GLACIER_BUILD_TESTS)
  add_executable(glacier_backend_tests tests/test_backend_registry.cpp)
  target_link_libraries(glacier_backend_tests PRIVATE glacier_ui)
  add_test(NAME glacier_backend_registry COMMAND glacier_backend_tests ${GLACIER_HAVE_OPENGL} ${GLACIER_HAVE_VULKAN})
endif()
if(GLACIER_BUILD_TESTS AND (GLACIER_HAVE_OPENGL OR GLACIER_HAVE_VULKAN OR WIN32))
  add_executable(glacier_native_tests tests/test_native.cpp)
  target_include_directories(glacier_native_tests PRIVATE src/render)
  target_link_libraries(glacier_native_tests PRIVATE glacier_ui)
  if(GLACIER_WITH_SDL3)
    target_link_libraries(glacier_native_tests PRIVATE SDL3::SDL3)
  endif()
endif()
if(GLACIER_BUILD_TESTS)
  add_executable(glacier_clipped_text_tests tests/test_clipped_text.cpp)
  target_link_libraries(glacier_clipped_text_tests PRIVATE glacier_ui)
  add_test(NAME glacier_clipped_text COMMAND glacier_clipped_text_tests)

  add_executable(glacier_font_tests tests/test_system_fonts.cpp)
  target_link_libraries(glacier_font_tests PRIVATE glacier_ui)
  add_test(NAME glacier_system_fonts COMMAND glacier_font_tests)
  set_tests_properties(glacier_system_fonts PROPERTIES SKIP_RETURN_CODE 77)
endif()

include(cmake/GlacierResources.cmake)
include(cmake/LayoutCompiler.cmake)

set(glacier_dev_layouts "$<AND:$<CONFIG:Debug>,$<BOOL:${GLACIER_DEV_LAYOUTS}>>")
target_sources(glacier_ui PRIVATE "$<${glacier_dev_layouts}:src/widgets/containers/LayoutSerializer.cpp>")
foreach(target glacier_ui glacier_layout_compiler)
  target_compile_definitions(${target} PUBLIC GLACIER_DEV_LAYOUTS=${glacier_dev_layouts})
endforeach()

include(cmake/ProjectLayouts.cmake)
if(GLACIER_BUILD_TESTS)
  add_executable(glacier_c_layout_tests tests/test_layout_c.c)
  target_compile_features(glacier_c_layout_tests PRIVATE c_std_11)
  glacier_compile_layout(glacier_c_layout_tests examples/layouts/Workspace.json WORKSPACE_C C)
  add_test(NAME glacier_c_layout COMMAND glacier_c_layout_tests)
  add_executable(glacier_compiled_layout_tests tests/test_compiled_layout.cpp)
  target_link_libraries(glacier_compiled_layout_tests PRIVATE glacier_ui)
  target_compile_options(glacier_compiled_layout_tests PRIVATE ${GLACIER_ASSERTIONS})
  glacier_compile_project(glacier_compiled_layout_tests UPPER_CASE ROOTS examples/layouts tests/fixtures)
  add_test(NAME glacier_compiled_layout COMMAND glacier_compiled_layout_tests
    "${CMAKE_CURRENT_SOURCE_DIR}/examples/layouts/Workspace.json" "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/Badge.widget.json")
  set_tests_properties(glacier_compiled_layout PROPERTIES ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen")
endif()
target_link_libraries(glacier_ui PUBLIC nlohmann_json::nlohmann_json)
target_link_libraries(glacier_ui PRIVATE ZLIB::ZLIB)
add_subdirectory(tools)
if(GLACIER_WITH_GRC)
  add_library(glacier_example_assets INTERFACE)
  glacier_add_resources(glacier_example_assets assets/glacier.grc)
  target_link_libraries(glacier_ui PRIVATE glacier_example_assets)

  if(GLACIER_BUILD_TESTS)
    add_executable(glacier_resource_tests tests/test_resources.cpp)
    target_link_libraries(glacier_resource_tests PRIVATE glacier_ui)
    # Deliberately overlap one inherited alias. Separate startup mounts would
    # reject either the nested test data or Glacier's built-in resources.
    glacier_add_resources(glacier_resource_tests PREFIX /direct FILES assets/icons)
    glacier_add_resources(glacier_resource_tests PREFIX /assets/icons FILES assets/icons/apply.png MANIFESTS tests/nested.grc)
    target_compile_definitions(glacier_resource_tests PRIVATE GLACIER_TEST_DEBUG=$<CONFIG:Debug>)
    add_test(NAME glacier_resources COMMAND glacier_resource_tests)
    add_test(NAME glacier_grc_cli COMMAND "${CMAKE_COMMAND}" "-DGRC=$<TARGET_FILE:grc>"
      "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/grc-tests/$<CONFIG>" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_grc.cmake")
  endif()
endif()

if(GLACIER_BUILD_TESTS AND (GLACIER_HAVE_OPENGL OR GLACIER_HAVE_VULKAN OR WIN32 OR APPLE))
  add_executable(glacier_shader_tests tests/test_shader_compiler.cpp)
  target_include_directories(glacier_shader_tests PRIVATE src/render)
  target_link_libraries(glacier_shader_tests PRIVATE glacier_ui)
  add_test(NAME glacier_shader_compiler COMMAND glacier_shader_tests)
  set_tests_properties(glacier_shader_compiler PROPERTIES ENVIRONMENT "XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-config")
endif()

if(GLACIER_BUILD_TESTS)
  add_executable(glacier_function_key_tests tests/test_function_keys.cpp)
  target_include_directories(glacier_function_key_tests PRIVATE src)
  target_link_libraries(glacier_function_key_tests PRIVATE glacier_ui)
  if(GLACIER_WITH_SDL3)
    target_link_libraries(glacier_function_key_tests PRIVATE SDL3::SDL3)
  endif()
  add_test(NAME glacier_function_keys COMMAND glacier_function_key_tests)

  add_executable(glacier_script_completion_tests tests/test_script_completion.cpp)
  target_link_libraries(glacier_script_completion_tests PRIVATE glacier_ui)
  add_test(NAME glacier_script_completion COMMAND glacier_script_completion_tests)

  add_executable(glacier_settings_tests tests/test_settings.cpp)
  target_link_libraries(glacier_settings_tests PRIVATE glacier_ui)
  target_compile_options(glacier_settings_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_settings COMMAND glacier_settings_tests)

  add_executable(glacier_json_layout_tests tests/test_json_layout.cpp)
  target_link_libraries(glacier_json_layout_tests PRIVATE glacier_ui)
  target_compile_options(glacier_json_layout_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_json_layout COMMAND glacier_json_layout_tests)
  add_executable(glacier_spring_tests tests/test_springs.cpp)
  target_link_libraries(glacier_spring_tests PRIVATE glacier_ui)
  target_compile_options(glacier_spring_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_springs COMMAND glacier_spring_tests)
endif()

option(GLACIER_BUILD_EDITOR "Build the standalone GlacierUI layout editor" ${PROJECT_IS_TOP_LEVEL})
add_subdirectory(tools/LayoutEditor)
include(cmake/GlacierApplications.cmake)
glacier_application_icon(glacier_demo glacier "GlacierUI Widget Gallery")
glacier_application_icon(glacier_editor designer "GlacierUI Layout Editor")
if(PROJECT_IS_TOP_LEVEL AND GLACIER_WITH_GRC AND (TARGET glacier_demo OR TARGET glacier_editor))
  install(FILES assets/icons/LICENSE.txt DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/GlacierUI" RENAME icons.txt COMPONENT GlacierApplications)
endif()
if(GLACIER_BUILD_TESTS)
  add_executable(glacier_layout_properties_tests tests/test_layout_properties.cpp)
  target_link_libraries(glacier_layout_properties_tests PRIVATE glacier_ui)
  add_test(NAME glacier_layout_properties COMMAND glacier_layout_properties_tests)
  add_executable(glacier_layout_editor_tests tests/test_layout_editor.cpp)
  target_include_directories(glacier_layout_editor_tests PRIVATE src)
  target_link_libraries(glacier_layout_editor_tests PRIVATE glacier_ui)
  target_compile_options(glacier_layout_editor_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_layout_editor COMMAND glacier_layout_editor_tests)
  add_executable(glacier_connection_router_tests tests/test_connection_router.cpp)
  target_link_libraries(glacier_connection_router_tests PRIVATE glacier_ui)
  target_compile_options(glacier_connection_router_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_connection_router COMMAND glacier_connection_router_tests)
endif()

if(GLACIER_BUILD_TESTS)
  add_executable(glacier_splitter_tests tests/test_splitter.cpp)
  target_link_libraries(glacier_splitter_tests PRIVATE glacier_ui)
  target_compile_options(glacier_splitter_tests PRIVATE ${GLACIER_ASSERTIONS})
  add_test(NAME glacier_splitter COMMAND glacier_splitter_tests)
endif()

add_subdirectory(tools/TranslationCompiler)
include(cmake/Translations.cmake)
foreach(locale IN ITEMS en de ja)
  glacier_add_translation(glacier_ui "i18n/po/${locale}.po" "glacier.${locale}")
  glacier_add_translation(glacier_designer "tools/LayoutEditor/i18n/po/${locale}.po" "glacier-designer.${locale}")
  if(GLACIER_BUILD_EXAMPLES AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/examples/i18n/po/${locale}.po")
    glacier_add_translation(glacier_demo "examples/i18n/po/${locale}.po" "glacier-examples.${locale}" glacier_minimal)
  endif()
endforeach()

if(GLACIER_BUILD_TESTS)
  add_executable(glacier_catalog_tests tests/test_catalogs.cpp)
  target_link_libraries(glacier_catalog_tests PRIVATE glacier_ui)
  add_dependencies(glacier_catalog_tests glacier_designer_glacier-designer.ja_catalog)
  add_test(NAME glacier_catalogs COMMAND glacier_catalog_tests "${CMAKE_BINARY_DIR}/locales")
endif()
