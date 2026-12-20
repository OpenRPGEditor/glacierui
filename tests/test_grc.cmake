file(MAKE_DIRECTORY "${WORK}")
set(output "${WORK}/resources.cpp")
set(depfile "${output}.d")
set(manifest "${CMAKE_CURRENT_LIST_DIR}/nested.grc")

# Run the same binary in both modes, then check its default after a Debug run.
function(check_mode debug)
  execute_process(COMMAND "${GRC}" -o "${output}" --depfile "${depfile}" ${ARGN} "${manifest}"
    COMMAND_ERROR_IS_FATAL ANY)
  file(READ "${output}" source)
  file(READ "${depfile}" dependencies)
  if(NOT source MATCHES ":/test/tools/reset.svg" OR NOT dependencies MATCHES "nested.grc" OR
      dependencies MATCHES "/(missing|unused)[.]" OR source MATCHES "excluded|unused|hidden")
    message(FATAL_ERROR "Unexpected embedded resources or dependencies for ${ARGN}")
  endif()
  foreach(asset IN ITEMS glacier.svg glacier.png)
    if(debug)
      if(NOT source MATCHES "${asset}" OR NOT dependencies MATCHES "${asset}")
        message(FATAL_ERROR "Missing Debug resource or dependency ${asset}")
      endif()
    elseif(source MATCHES "${asset}" OR dependencies MATCHES "${asset}")
      message(FATAL_ERROR "Unexpected development resource or dependency ${asset}")
    endif()
  endforeach()
endfunction()

check_mode(TRUE --config Debug)
check_mode(FALSE)
check_mode(FALSE --config Release)
check_mode(FALSE --config RelWithDebInfo)

foreach(mode IN ITEMS "\"typo\"" "null" "1")
  file(WRITE "${WORK}/invalid.grc" "{\"files\":[{\"path\":\"missing\",\"embed\":${mode}}]}")
  execute_process(COMMAND "${GRC}" -o "${output}" "${WORK}/invalid.grc"
    RESULT_VARIABLE result ERROR_VARIABLE error)
  if(NOT result STREQUAL "1" OR NOT error MATCHES "Invalid embed mode")
    message(FATAL_ERROR "Expected a manifest diagnostic for ${mode}, got ${result} ${error}")
  endif()
endforeach()
