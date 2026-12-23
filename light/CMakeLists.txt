cmake_minimum_required(VERSION 3.22)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(AxiomLight VERSION 1.0 LANGUAGES C CXX)
    enable_testing()
endif()
find_program(RUSTC rustc REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(library "${CMAKE_CURRENT_BINARY_DIR}/libaxiom_light.so")
add_custom_command(OUTPUT "${library}"
    COMMAND "${RUSTC}" -C opt-level=3 -C panic=abort -C link-arg=-Wl,-soname,libaxiom_light.so
        --crate-type cdylib --edition 2021 --crate-name axiom_light fast.rs -o "${library}"
    DEPENDS fast.rs native/vertex.rt
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" VERBATIM)
add_custom_target(axiom-light-library ALL DEPENDS "${library}")
add_library(axiom_light SHARED IMPORTED GLOBAL)
add_library(Axiom::Light ALIAS axiom_light)
set_target_properties(axiom_light PROPERTIES
    IMPORTED_LOCATION "${library}" INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}")
add_dependencies(axiom_light axiom-light-library)
add_executable(axiom-light-example example.c)
target_compile_features(axiom-light-example PRIVATE c_std_11)
target_link_libraries(axiom-light-example PRIVATE axiom_light m)
set_target_properties(axiom-light-example PROPERTIES BUILD_RPATH_USE_ORIGIN TRUE INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
install(PROGRAMS "${library}" DESTINATION lib)
install(TARGETS axiom-light-example RUNTIME DESTINATION bin)
install(FILES axiom_light.h DESTINATION include)
install(FILES AxiomLightConfig.cmake DESTINATION lib/cmake/AxiomLight)

add_test(NAME light_c COMMAND axiom-light-example)
set_tests_properties(light_c PROPERTIES PASS_REGULAR_EXPRESSION "p and e- formed H")
if(TARGET axiom_triad)
    set(native_triad "AXIOM_TRIAD_LIBRARY=$<TARGET_FILE:axiom_triad>")
endif()
add_test(NAME light_science COMMAND ${CMAKE_COMMAND} -E env ${native_triad}
    "AXIOM_LIGHT_LIBRARY=${library}" "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/test_light.py")
set_tests_properties(light_c light_science PROPERTIES TIMEOUT 150 LABELS light)
