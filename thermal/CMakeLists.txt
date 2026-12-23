# Usable from the whole laboratory and the standalone 96-centre SDK.
add_executable(axiom-thermal compute.cpp)
add_executable(axiom-isobar isobar/compute.cpp)
add_executable(thermal-science selftest.cpp)
foreach(t IN ITEMS axiom-thermal axiom-isobar thermal-science)
    add_dependencies(${t} matter_core)
    target_include_directories(${t} PRIVATE "${CMAKE_BINARY_DIR}/matter"
        "${CMAKE_CURRENT_SOURCE_DIR}/../layers")
    target_link_libraries(${t} PRIVATE matter_core ZLIB::ZLIB)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${t} PRIVATE -ffp-contract=off -Wall -Wextra -Wpedantic)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
            target_compile_options(${t} PRIVATE -mavx2)
        endif()
    endif()
endforeach()
add_test(NAME thermal_science COMMAND thermal-science)
add_test(NAME thermal_measure COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/test_thermal.py" "$<TARGET_FILE:axiom-thermal>")
set_tests_properties(thermal_science thermal_measure PROPERTIES TIMEOUT 150 LABELS "thermal")
add_subdirectory(response)
add_test(NAME isobar_measure COMMAND "${Python3_EXECUTABLE}" -B
    "${CMAKE_CURRENT_SOURCE_DIR}/isobar/test_isobar.py" "$<TARGET_FILE:axiom-isobar>")
set_tests_properties(isobar_measure PROPERTIES TIMEOUT 150 LABELS "thermal"
    ENVIRONMENT "AXIOM_RESPONSE_LIBRARY=$<TARGET_FILE:axiom_response>")
add_subdirectory(free)
