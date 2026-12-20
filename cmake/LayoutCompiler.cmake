include_guard(GLOBAL)

add_library(glacier_layout_compiler STATIC "${CMAKE_CURRENT_LIST_DIR}/../tools/LayoutCompiler/LayoutCompiler.cpp")
target_compile_features(glacier_layout_compiler PUBLIC cxx_std_23)
target_include_directories(glacier_layout_compiler
  PUBLIC "${CMAKE_CURRENT_LIST_DIR}/../tools/LayoutCompiler"
  PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../include" "${CMAKE_CURRENT_LIST_DIR}/../src")
target_link_libraries(glacier_layout_compiler PRIVATE nlohmann_json::nlohmann_json)

add_executable(guic "${CMAKE_CURRENT_LIST_DIR}/../tools/LayoutCompiler/main.cpp")
target_link_libraries(guic PRIVATE glacier_layout_compiler)
set_target_properties(guic PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

function(glacier_compile_layout target input symbol)
  if(NOT "${symbol}" MATCHES "^[a-zA-Z][a-zA-Z0-9_]*$")
    message(FATAL_ERROR "Invalid layout symbol '${symbol}'")
  endif()
  get_filename_component(source "${input}" ABSOLUTE)
  set(directory "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}")
  if(ARGC EQUAL 3)
    set(header "${directory}/${symbol}.hpp")
  elseif(ARGC EQUAL 4 AND ARGV3 STREQUAL "C")
    set(header "${directory}/${symbol}.h")
  else()
    message(FATAL_ERROR "Expected glacier_compile_layout(target input symbol [C])")
  endif()
  add_custom_command(OUTPUT "${header}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${directory}"
    COMMAND guic "${source}" "${header}" "${symbol}"
    DEPENDS guic "${source}"
    VERBATIM)
  target_sources("${target}" PRIVATE "${header}")
  target_include_directories("${target}" PRIVATE "${directory}")
endfunction()
