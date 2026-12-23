cmake_minimum_required(VERSION 3.22)
project(AxiomMatter VERSION 1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
enable_testing()
add_custom_command(OUTPUT radial.inc
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/src/tables.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/radial.bin" radial.inc
    DEPENDS radial.bin src/tables.py VERBATIM)
add_custom_command(OUTPUT h2.inc
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/src/curves.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/native/h2.csv" h2.inc
    DEPENDS native/h2.csv src/curves.py VERBATIM)
add_custom_command(OUTPUT sg.inc
    COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/src/sg.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/para/sg.bin" sg.inc
    DEPENDS para/sg.bin src/sg.py VERBATIM)
add_library(matter_core STATIC src/motion.cpp src/wave.cpp src/models.cpp src/cryo.cpp src/para.cpp sg.inc src/force.cpp src/integrator.cpp
        src/observe.cpp src/edit.cpp src/archive.cpp src/spin.cpp src/plasma.cpp radial.inc h2.inc)
target_include_directories(matter_core PUBLIC include src PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
set_target_properties(matter_core PROPERTIES POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN TRUE)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(matter_core PRIVATE -ffp-contract=off -Wall -Wextra -Wpedantic)
endif()
add_library(axiom_matter SHARED src/api.cpp)
target_compile_definitions(axiom_matter PRIVATE AXIOM_BUILD)
target_include_directories(axiom_matter PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
set_target_properties(axiom_matter PROPERTIES EXPORT_NAME Matter)
add_library(Axiom::Matter ALIAS axiom_matter)
target_link_libraries(axiom_matter PRIVATE matter_core)
set_target_properties(axiom_matter PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN TRUE)
add_executable(matter_nist tests/nist.cpp)
target_link_libraries(matter_nist PRIVATE matter_core)
add_test(NAME nist_lfs COMMAND matter_nist "${CMAKE_CURRENT_SOURCE_DIR}/tests/nist")
find_program(BULK_RUSTC rustc)
if(BULK_RUSTC)
    add_custom_command(OUTPUT radial_oracle COMMAND ${BULK_RUSTC} -O --edition=2024
        "${CMAKE_CURRENT_SOURCE_DIR}/generate.rs" -o radial_oracle DEPENDS generate.rs native/potential.rt)
    add_custom_command(OUTPUT sg_oracle COMMAND ${BULK_RUSTC} -O --edition=2024
        "${CMAKE_CURRENT_SOURCE_DIR}/para/check.rs" -o sg_oracle DEPENDS para/potential.rt para/check.rs)
    add_custom_target(matter_oracle ALL DEPENDS radial_oracle sg_oracle)
    add_test(NAME rattle_para COMMAND ${Python3_EXECUTABLE}
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/sg.py" "${CMAKE_CURRENT_BINARY_DIR}/sg_oracle")
    add_test(NAME rattle_potential COMMAND ${Python3_EXECUTABLE}
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/radial.py" "${CMAKE_CURRENT_BINARY_DIR}/radial_oracle")
endif()
install(TARGETS axiom_matter EXPORT AxiomMatterTargets LIBRARY DESTINATION lib RUNTIME DESTINATION bin ARCHIVE DESTINATION lib)
include(CMakePackageConfigHelpers)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/AxiomMatterConfigVersion.cmake"
    VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(EXPORT AxiomMatterTargets FILE AxiomMatterConfig.cmake
    NAMESPACE Axiom:: DESTINATION lib/cmake/AxiomMatter)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/AxiomMatterConfigVersion.cmake" DESTINATION lib/cmake/AxiomMatter)
add_executable(axiom-loop examples/loop/main.c)
target_compile_features(axiom-loop PRIVATE c_std_99)
target_link_libraries(axiom-loop PRIVATE Axiom::Matter)
add_test(NAME c_game_loop COMMAND axiom-loop)
install(FILES include/axiom.h include/axiom_cluster.h include/axiom_cryo.h include/axiom_wave.h include/axiom_motion.h DESTINATION include)
add_executable(matter_wave tests/wave.cpp)
target_link_libraries(matter_wave PRIVATE axiom_matter)
add_test(NAME acoustics COMMAND matter_wave)
add_executable(matter_science tests/science.cpp)
target_link_libraries(matter_science PRIVATE matter_core)
add_test(NAME mechanics COMMAND matter_science)
add_executable(matter_c_api tests/api.c)
target_link_libraries(matter_c_api PRIVATE axiom_matter)
add_test(NAME matter_api COMMAND matter_c_api)
add_executable(axiom-run examples/experiments.cpp)
target_link_libraries(axiom-run PRIVATE axiom_matter)
set_target_properties(axiom-run PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
install(TARGETS axiom-run RUNTIME DESTINATION bin)
add_executable(matter_spin tests/spin.cpp)
target_include_directories(matter_spin PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(matter_spin PRIVATE matter_core)
add_test(NAME spontaneous_pairs COMMAND matter_spin)
add_executable(matter_origin tests/origin.cpp)
target_link_libraries(matter_origin PRIVATE axiom_matter)
add_test(NAME recombination COMMAND matter_origin)
add_executable(axiom-ground examples/ground.cpp)
target_link_libraries(axiom-ground PRIVATE axiom_matter)
set_target_properties(axiom-ground PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
install(TARGETS axiom-ground RUNTIME DESTINATION bin)
add_executable(matter_cluster tests/cluster.cpp)
target_link_libraries(matter_cluster PRIVATE axiom_matter)
add_test(NAME cluster_mechanics COMMAND matter_cluster)
add_test(NAME cluster_feed COMMAND axiom-run origin chain --verify --every 250)
add_test(NAME cluster_binding COMMAND axiom-ground chain/isolated.axm cluster-result --verify --blocks 14 --population 192)
set_tests_properties(cluster_binding PROPERTIES DEPENDS cluster_feed TIMEOUT 150)
add_test(NAME python_binding COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/python_api.py")
add_executable(matter_cryo tests/cryo.cpp)
target_link_libraries(matter_cryo PRIVATE matter_core)
add_test(NAME path_integrals COMMAND matter_cryo)
set_tests_properties(path_integrals PROPERTIES TIMEOUT 180)
install(FILES python/axiom.py DESTINATION python)
install(FILES examples/experiments.cpp examples/ground.cpp examples/journey.py examples/convergence.py examples/capture_series.py examples/prepare.py examples/crystal.py examples/solid_convergence.py examples/forge.py examples/isotherm.py examples/echo.py examples/report.py examples/growth_study.py
        examples/hold.py examples/hold_report.py examples/plateau_study.py examples/create.py examples/journal.py
        examples/recast.py examples/audit.py examples/join.py examples/batch.py examples/batch_report.py examples/peaks.py DESTINATION examples)
install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/../bin/peaks-rt" DESTINATION bin OPTIONAL)
install(FILES examples/loop/CMakeLists.txt examples/loop/main.c DESTINATION examples/loop)
install(FILES README.md DESTINATION .)
add_test(NAME synthesis COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/forge.py")
add_test(NAME centre_dynamics COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/motion.py")
add_test(NAME thermal_control COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/anneal.py")
set_tests_properties(synthesis thermal_control PROPERTIES LABELS "end_to_end;python" TIMEOUT 400)
