# Keep framework and application catalogs separate so either can be updated at runtime.
function(glacier_add_translation target input name)
  get_filename_component(source "${input}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
  set(output "${CMAKE_BINARY_DIR}/locales/${name}.mo")
  add_custom_command(OUTPUT "${output}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/locales"
    COMMAND gmo "${source}" -o "${output}"
    DEPENDS gmo "${source}"
    VERBATIM)
  add_custom_target("${target}_${name}_catalog" DEPENDS "${output}")
  add_dependencies("${target}" "${target}_${name}_catalog")
endfunction()
