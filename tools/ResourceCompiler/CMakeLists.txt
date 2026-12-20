find_package(nlohmann_json REQUIRED)

add_executable(grc main.cpp)
target_compile_features(grc PRIVATE cxx_std_23)
target_link_libraries(grc PRIVATE nlohmann_json::nlohmann_json ZLIB::ZLIB)
set_target_properties(grc PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
