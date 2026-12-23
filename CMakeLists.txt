cmake_minimum_required(VERSION 3.22)
project(Axiom LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(Vulkan REQUIRED)
find_program(GLSL glslangValidator REQUIRED)
find_program(XXD xxd REQUIRED)
add_custom_command(OUTPUT shader.h COMMAND ${GLSL} -V ${CMAKE_CURRENT_SOURCE_DIR}/shaders/matter.comp -o matter.spv COMMAND ${XXD} -i matter.spv shader.h DEPENDS shaders/matter.comp shaders/quantum.glsl shaders/studio.glsl shaders/field.glsl)
add_custom_command(OUTPUT bulk_shader.h
    COMMAND ${GLSL} -V ${CMAKE_CURRENT_SOURCE_DIR}/shaders/bulk.comp -o bulk.spv
    COMMAND ${XXD} -i -n bulk_spv bulk.spv bulk_shader.h
    DEPENDS shaders/bulk.comp VERBATIM)
add_library(scene STATIC src/render.cpp shader.h bulk_shader.h)
target_compile_definitions(scene PRIVATE AX_MANY)
target_include_directories(scene PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(scene PUBLIC Qt6::Gui Vulkan::Vulkan)
add_executable(axiom src/main.cpp)
target_include_directories(axiom PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(axiom PRIVATE Qt6::Widgets scene)
find_program(RUSTC rustc REQUIRED)
add_custom_command(OUTPUT kernel COMMAND ${RUSTC} -O --edition=2024 ${CMAKE_CURRENT_SOURCE_DIR}/physics/main.rs -o kernel DEPENDS physics/main.rs physics/kernel.rs)
add_custom_target(physics ALL DEPENDS kernel)
add_dependencies(axiom physics)
enable_testing()
add_subdirectory(matter)
add_library(matter_view STATIC src/matter/view.cpp src/matter/session.cpp src/matter/missions.cpp)
target_include_directories(matter_view PUBLIC src)
target_link_libraries(matter_view PUBLIC axiom_matter scene)
target_link_libraries(axiom PRIVATE matter_view)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(ZLIB REQUIRED)
add_subdirectory(thermal)
add_subdirectory(triad)
add_subdirectory(light)

# Orthorhombic para-hydrogen extension. Reuse the native solver, GPU
# renderer and Rattle tables. No kernel compilation on the user machine.
add_executable(axiom-layers layers/main.cpp layers/viewer.cpp layers/ring.cpp
    layers/detector.cpp layers/media.cpp layers/motion_ui.cpp layers/motion_media.cpp
    layers/birth_ui.cpp layers/birth_media.cpp)
add_library(axiom96 SHARED layers/drive.cpp)
target_link_options(axiom96 PRIVATE "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/layers/exports.map")
set_property(TARGET axiom96 APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/layers/exports.map")
add_executable(axiom-shift-example layers/example96.c)
target_compile_features(axiom-shift-example PRIVATE c_std_11)
target_link_libraries(axiom-shift-example PRIVATE axiom96)
add_executable(layers-tests layers/tests.cpp)
foreach(t IN ITEMS axiom-layers layers-tests axiom96)
    add_dependencies(${t} matter_core)
    target_include_directories(${t} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/matter")
    target_link_libraries(${t} PRIVATE matter_core ZLIB::ZLIB)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${t} PRIVATE -ffp-contract=off -Wall -Wextra -Wpedantic)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
            target_compile_options(${t} PRIVATE -mavx2)
        endif()
    endif()
endforeach()
target_link_libraries(axiom-layers PRIVATE axiom96 matter_view Qt6::Widgets)
set_target_properties(axiom-layers PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN;$ORIGIN/matter")
add_test(NAME layers_science COMMAND layers-tests)
add_test(NAME layers_ui COMMAND axiom-layers --layers-test)
add_test(NAME layers_pair COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/layers/test_pair.py")
add_test(NAME layers_record COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_96_LIBRARY=$<TARGET_FILE:axiom96>" "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/layers/test_5011.py")
add_test(NAME layers_samples COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/layers/verify96.py" --all)
add_test(NAME layers_resume COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>" "$<TARGET_FILE:axiom-layers>" --layers-live-test)
add_test(NAME drive_c COMMAND axiom-shift-example "${CMAKE_CURRENT_SOURCE_DIR}/sample/layers/mix" 90)
set_tests_properties(drive_c PROPERTIES PASS_REGULAR_EXPRESSION "2400 fs   ABABAB   HCP 96")
add_test(NAME drive_ui COMMAND axiom-layers --drive96-test)
add_test(NAME drive_samples COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_96_LIBRARY=$<TARGET_FILE:axiom96>" "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/layers/test_slip.py" --all)
add_test(NAME layers_trace_ui COMMAND axiom-layers --trace96-test)
add_test(NAME layers_gltf COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LAYERS=$<TARGET_FILE:axiom-layers>" "AXIOM_96_LIBRARY=$<TARGET_FILE:axiom96>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/layers/test_glb.py")
add_test(NAME layers_origin COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LAYERS=$<TARGET_FILE:axiom-layers>" "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/layers/test_trace.py" --all)
set_tests_properties(layers_science layers_ui layers_samples layers_resume drive_c drive_ui drive_samples
    layers_trace_ui layers_origin layers_gltf layers_pair layers_record PROPERTIES
    ENVIRONMENT "AXIOM_SAMPLE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}/sample;AXIOM_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/run.sh;AXIOM_DETECTOR=${CMAKE_CURRENT_SOURCE_DIR}/bin/detector-rt;QT_QPA_PLATFORM=offscreen;OPENBLAS_NUM_THREADS=1;OMP_NUM_THREADS=1"
    TIMEOUT 550 LABELS "layers")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/bin/detector-rt")
    add_test(NAME layers_rattle COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/layers/detector/test.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/bin/detector-rt")
    set_tests_properties(layers_rattle PROPERTIES TIMEOUT 60 LABELS "layers")
endif()

add_test(NAME physics COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/physics.py ${CMAKE_CURRENT_BINARY_DIR}/kernel)
add_test(NAME viewport COMMAND axiom --test)
set_tests_properties(viewport PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
add_test(NAME stability COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/stability.py ${CMAKE_CURRENT_BINARY_DIR}/kernel)
add_test(NAME sweep COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/compare.py ${CMAKE_CURRENT_BINARY_DIR}/kernel ${CMAKE_CURRENT_SOURCE_DIR}/sample/water.xyz ${CMAKE_CURRENT_BINARY_DIR}/sweep.csv)
add_custom_command(OUTPUT hydrogen COMMAND ${RUSTC} -O --edition=2024 ${CMAKE_CURRENT_SOURCE_DIR}/quantum/src/main.rs -o hydrogen DEPENDS quantum/src/main.rs quantum/src/model.rs)
add_custom_target(quantum ALL DEPENDS hydrogen)
add_dependencies(axiom quantum)
add_test(NAME hydrogen COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/quantum.py ${CMAKE_CURRENT_BINARY_DIR}/hydrogen)
add_executable(hydrogen_tests tests/motion.cpp)
target_include_directories(hydrogen_tests PRIVATE src)
target_link_libraries(hydrogen_tests PRIVATE Qt6::Core)
add_dependencies(hydrogen_tests quantum)
add_test(NAME collision COMMAND hydrogen_tests)
add_test(NAME quantum_ui COMMAND axiom --quantum-test)
qt_add_resources(axiom curves PREFIX "/" FILES quantum/curves.csv)
add_custom_command(OUTPUT vibration COMMAND ${RUSTC} -O --edition=2024 ${CMAKE_CURRENT_SOURCE_DIR}/quantum/src/vibration.rs -o vibration DEPENDS quantum/src/vibration.rs quantum/src/levels.rs)
add_custom_target(nuclear ALL DEPENDS vibration)
add_dependencies(axiom nuclear)
add_test(NAME nuclear_levels COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/levels.py ${CMAKE_CURRENT_BINARY_DIR}/vibration ${CMAKE_CURRENT_BINARY_DIR}/hydrogen)
add_executable(precision_tests tests/high.cpp)
target_include_directories(precision_tests PRIVATE src)
target_link_libraries(precision_tests PRIVATE Qt6::Core)
add_dependencies(precision_tests quantum)
qt_add_resources(axiom detailed PREFIX "/" FILES quantum/ccq.bin quantum/ccq.csv)
qt_add_resources(precision_tests detailed_tests PREFIX "/" FILES quantum/ccq.bin quantum/ccq.csv tests/probes.csv)
add_test(NAME precision COMMAND precision_tests)

# Measure the shader's raw output separately from the nonlinear display palette.
set(PROBE_DIR "${CMAKE_CURRENT_BINARY_DIR}/probe")
add_custom_command(OUTPUT "${PROBE_DIR}/shader.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${PROBE_DIR}"
    COMMAND ${GLSL} -V "-I${CMAKE_CURRENT_SOURCE_DIR}/shaders"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/density.comp" -o "${PROBE_DIR}/density.spv"
    COMMAND ${XXD} -i -n matter_spv "${PROBE_DIR}/density.spv" "${PROBE_DIR}/shader.h"
    DEPENDS tests/density.comp shaders/quantum.glsl
    VERBATIM)
add_executable(density_tests tests/gpu.cpp src/render.cpp "${PROBE_DIR}/shader.h")
target_include_directories(density_tests PRIVATE "${PROBE_DIR}" src)
target_link_libraries(density_tests PRIVATE Qt6::Gui Vulkan::Vulkan)
qt_add_resources(density_tests gpu_tests PREFIX "/" FILES quantum/ccq.bin quantum/ccq.csv tests/probes.csv)
add_test(NAME vulkan_density COMMAND density_tests)

# Native electronic surface and multiscale workshop.
add_library(tblite SHARED IMPORTED)
set_target_properties(tblite PROPERTIES
    IMPORTED_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/vendor/tblite/libtblite.so.0"
    INTERFACE_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/vendor/tblite/include")
configure_file(vendor/tblite/libtblite.so.0 libtblite.so.0 COPYONLY)
add_library(chemistry STATIC src/studio/molecule.cpp src/studio/workshop.cpp src/studio/dynamics.cpp src/studio/field.cpp src/studio/modes.cpp src/studio/study.cpp)
target_include_directories(chemistry PUBLIC src/studio)
target_link_libraries(chemistry PUBLIC tblite Qt6::Gui Vulkan::Vulkan)
target_link_libraries(axiom PRIVATE chemistry)
set_target_properties(axiom PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE
    INSTALL_RPATH "$ORIGIN;$ORIGIN/matter;$ORIGIN/../vendor/tblite")
add_custom_command(OUTPUT ensemble COMMAND ${RUSTC} -O --edition=2024
    ${CMAKE_CURRENT_SOURCE_DIR}/dynamics/main.rs -o ensemble
    DEPENDS dynamics/main.rs dynamics/native/verlet.rt)
add_custom_target(ensemble_kernel ALL DEPENDS ensemble)
add_dependencies(axiom ensemble_kernel)
add_test(NAME verlet COMMAND ${Python3_EXECUTABLE}
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/verlet.py ${CMAKE_CURRENT_BINARY_DIR}/ensemble)
add_executable(field_tests tests/field.cpp)
target_include_directories(field_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(field_tests PRIVATE chemistry scene)
set_target_properties(field_tests PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN")
add_test(NAME molecular_field COMMAND field_tests)
set_tests_properties(molecular_field PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=1;OPENBLAS_NUM_THREADS=1")
add_executable(chemistry_tests tests/workshop.cpp)
target_link_libraries(chemistry_tests PRIVATE chemistry)
add_dependencies(chemistry_tests ensemble_kernel)
set_target_properties(chemistry_tests PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "$ORIGIN;$ORIGIN/matter;$ORIGIN/../vendor/tblite")
add_test(NAME chemistry COMMAND chemistry_tests)
set_tests_properties(chemistry PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=1;OPENBLAS_NUM_THREADS=1")
add_test(NAME workshop_ui COMMAND axiom --studio-test)
set_tests_properties(workshop_ui PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=1;OPENBLAS_NUM_THREADS=1")

set_tests_properties(chemistry workshop_ui molecular_field verlet PROPERTIES TIMEOUT 180)
file(GLOB MATTER_RECORDINGS CONFIGURE_DEPENDS sample/matter/*.axr)
foreach(recording ${MATTER_RECORDINGS})
    get_filename_component(name "${recording}" NAME)
    configure_file("${recording}" "sample/matter/${name}" COPYONLY)
endforeach()
foreach(index RANGE 0 7)
    configure_file("sample/matter/feed/${index}.axm" "sample/matter/feed/${index}.axm" COPYONLY)
endforeach()
configure_file("sample/matter/crystal64.axq" "sample/matter/crystal64.axq" COPYONLY)
file(GLOB_RECURSE BUILTIN_EXPERIMENT CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "sample/matter/connected/*")
foreach(asset IN LISTS BUILTIN_EXPERIMENT)
    configure_file("${asset}" "${asset}" COPYONLY)
endforeach()
add_executable(matter_sessions tests/materials.cpp)
target_link_libraries(matter_sessions PRIVATE matter_view)
add_test(NAME recordings COMMAND matter_sessions)
foreach(level RANGE 0 4)
    add_test(NAME challenge_${level} COMMAND matter_sessions ${level})
    set_tests_properties(challenge_${level} PROPERTIES TIMEOUT 150)
endforeach()
add_library(matter_ui STATIC src/matter/provenance.cpp src/matter/experiment.cpp src/matter/experiment_media.cpp src/matter/kinetics.cpp src/matter/widgets.cpp src/matter/scene.cpp src/matter/panel.cpp src/matter/conditions.cpp src/matter/plot.cpp src/matter/window.cpp src/matter/input.cpp src/matter/dialogs.cpp src/matter/verify.cpp src/matter/movie.cpp src/matter/origin.cpp src/matter/ground.cpp src/matter/solid.cpp src/matter/solid_view.cpp src/matter/bond.cpp src/matter/pressure.cpp)
target_link_libraries(matter_ui PUBLIC matter_view Qt6::Widgets)
target_link_libraries(axiom PRIVATE matter_ui)
add_library(matter_transfer STATIC src/matter/transfer.cpp)
target_link_libraries(matter_transfer PUBLIC chemistry matter_view)
target_link_libraries(axiom PRIVATE matter_transfer)
add_test(NAME materials_ui COMMAND axiom --matter-test)
add_test(NAME materials_bridge COMMAND axiom --bridge-test)
set_tests_properties(materials_ui materials_bridge PROPERTIES TIMEOUT 180 ENVIRONMENT "OMP_NUM_THREADS=1;OPENBLAS_NUM_THREADS=1")
add_executable(transfer_tests tests/transfer.cpp)
target_link_libraries(transfer_tests PRIVATE matter_transfer)
add_test(NAME local_refinement COMMAND transfer_tests)
set_tests_properties(local_refinement PROPERTIES ENVIRONMENT "OMP_NUM_THREADS=1;OPENBLAS_NUM_THREADS=1")
add_dependencies(transfer_tests ensemble_kernel)
# Verify the shipped measurements against all raw pressure streams and
# the game assets. The long sampling run itself remains an explicit option.
add_test(NAME material_chain COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/chain.py")
add_test(NAME echo_location COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/matter/examples/echo.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/sample/matter/isotherm.csv"
    "${CMAKE_CURRENT_BINARY_DIR}/echo-check" --verify)
set_tests_properties(echo_location PROPERTIES TIMEOUT 250)
add_executable(growth_tests tests/growth.cpp)
target_include_directories(growth_tests PRIVATE src/matter)
add_test(NAME anneal_controller COMMAND growth_tests)
add_test(NAME anneal_records COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    ${Python3_EXECUTABLE} -B "${CMAKE_CURRENT_SOURCE_DIR}/matter/examples/growth_study.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/sample/matter/feed"
    "${CMAKE_CURRENT_SOURCE_DIR}/sample/matter/growth/plan.csv"
    "${CMAKE_CURRENT_SOURCE_DIR}/sample/matter/growth" --check)
add_test(NAME complete_journey COMMAND axiom --journey-test)
set_tests_properties(complete_journey PROPERTIES TIMEOUT 210 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;OMP_NUM_THREADS=1;OPENBLAS_NUM_THREADS=1")
# Verify creation against the recorded checkpoints, cumulative decisions,
# scattering intensities and the acoustic response of each sample.
set(MATTER_SAMPLES "${CMAKE_CURRENT_SOURCE_DIR}/sample/matter")
function(experiment_check name script)
    add_test(NAME ${name} COMMAND ${CMAKE_COMMAND} -E env
        "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
        "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/matter/examples/${script}.py" ${ARGN})
    set_tests_properties(${name} PROPERTIES TIMEOUT 150 LABELS "experiments")
endfunction()
experiment_check(hold_records hold "${MATTER_SAMPLES}/continuation/start.axq" "${MATTER_SAMPLES}/continuation" --check)
experiment_check(plateau_records plateau_study "${MATTER_SAMPLES}/growth" "${MATTER_SAMPLES}/plateau" --check)
experiment_check(creation_batch batch "${MATTER_SAMPLES}/batch/plan.csv" "${MATTER_SAMPLES}/batch" --check)
experiment_check(joined_batch batch "${MATTER_SAMPLES}/paired/plan.csv" "${MATTER_SAMPLES}/paired" --joined --check)
experiment_check(joined_audit audit "${MATTER_SAMPLES}/paired")
experiment_check(creation_audit audit "${MATTER_SAMPLES}/connected" "${MATTER_SAMPLES}/auto" "${MATTER_SAMPLES}/retry" "${MATTER_SAMPLES}/batch")
add_test(NAME motion_round_trip COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/recast.py")
set_tests_properties(motion_round_trip PROPERTIES TIMEOUT 150)
add_test(NAME game_impulses COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/impulse.py")
add_test(NAME game_feedback COMMAND ${CMAKE_COMMAND} -E env
    "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/tests/feedback.py")
add_test(NAME drive_molecules COMMAND axiom --motion-demo "${CMAKE_CURRENT_BINARY_DIR}/motion-demo")
set_tests_properties(drive_molecules PROPERTIES TIMEOUT 150
    ENVIRONMENT "AXIOM_MOTION=${MATTER_SAMPLES}/connected/material/expanded.axq")
foreach(folder auto retry connected recast feedback)
    add_test(NAME replay_${folder} COMMAND axiom --auto-demo "${CMAKE_CURRENT_BINARY_DIR}/preview-${folder}")
    set_tests_properties(replay_${folder} PROPERTIES TIMEOUT 180
        ENVIRONMENT "AXIOM_EXPERIMENT=${MATTER_SAMPLES}/${folder}")
endforeach()
add_test(NAME acquisition COMMAND ${CMAKE_COMMAND} -E env "QT_QPA_PLATFORM=offscreen"
    "AXIOM_RUNNER=${CMAKE_CURRENT_SOURCE_DIR}/run.sh" "AXIOM_LIBRARY=$<TARGET_FILE:axiom_matter>"
    "AXIOM_EXPERIMENT=${MATTER_SAMPLES}/auto" "$<TARGET_FILE:axiom>" --auto-test)
set_tests_properties(acquisition PROPERTIES TIMEOUT 120)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/bin/peaks-rt" AND EXISTS "/proc/cpuinfo")
    file(STRINGS /proc/cpuinfo cpu_flags REGEX "^flags" LIMIT_COUNT 1)
    if(cpu_flags MATCHES " avx2 ")
        add_test(NAME reflections COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/matter/tests/peaks.py" "${CMAKE_CURRENT_SOURCE_DIR}/bin/peaks-rt")
        experiment_check(sample_diffraction peaks "${MATTER_SAMPLES}/auto" --verify)
    endif()
endif()
