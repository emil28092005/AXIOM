find_package(Vulkan REQUIRED)
find_package(ZLIB REQUIRED)
find_program(GLSL glslangValidator REQUIRED)
find_program(XXD xxd REQUIRED)
function(wave_shader name source)
    add_custom_command(OUTPUT "${name}.hpp"
        COMMAND "${GLSL}" -V "${CMAKE_CURRENT_SOURCE_DIR}/${source}" -o "${name}.spv"
        COMMAND "${XXD}" -i "${name}.spv" "${name}.hpp"
        DEPENDS "${source}" VERBATIM)
endfunction()
wave_shader(wfft fft.comp)
wave_shader(wturn transpose.comp)
add_executable(axiom-wave main.cpp gpu.cpp wfft.hpp wturn.hpp)
target_compile_features(axiom-wave PRIVATE cxx_std_20)
target_compile_options(axiom-wave PRIVATE -ffp-contract=off -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
target_include_directories(axiom-wave PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(axiom-wave PRIVATE axiom_triad Vulkan::Vulkan ZLIB::ZLIB)
# A clean build can run from the build tree. Installed binaries also work
# when the entire project or SDK is moved.
set_target_properties(axiom-wave PROPERTIES BUILD_RPATH_USE_ORIGIN TRUE BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
install(TARGETS axiom-wave RUNTIME DESTINATION bin)
add_test(NAME triad_fft COMMAND axiom-wave --check-fft --software)
set_tests_properties(triad_fft PROPERTIES TIMEOUT 90 LABELS triad)
