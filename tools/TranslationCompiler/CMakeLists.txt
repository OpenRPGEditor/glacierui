add_library(glacier_translation_compiler STATIC TranslationCompiler.cpp Format.cpp)
target_compile_features(glacier_translation_compiler PUBLIC cxx_std_23)
target_include_directories(glacier_translation_compiler PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(glacier_translation_compiler PRIVATE nlohmann_json::nlohmann_json)

add_executable(gmo main.cpp)
target_link_libraries(gmo PRIVATE glacier_translation_compiler)
set_target_properties(gmo PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

if(GLACIER_BUILD_TESTS)
  add_executable(glacier_translation_compiler_tests "${GlacierUI_SOURCE_DIR}/tests/test_translation_compiler.cpp")
  target_link_libraries(glacier_translation_compiler_tests PRIVATE glacier_translation_compiler glacier_ui)
  add_test(NAME glacier_translation_compiler COMMAND glacier_translation_compiler_tests)
endif()
