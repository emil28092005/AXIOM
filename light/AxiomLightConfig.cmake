if(NOT TARGET Axiom::Light)
    get_filename_component(_axli_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
    add_library(Axiom::Light SHARED IMPORTED)
    set_target_properties(Axiom::Light PROPERTIES
        IMPORTED_LOCATION "${_axli_root}/lib/libaxiom_light.so"
        INTERFACE_INCLUDE_DIRECTORIES "${_axli_root}/include")
    unset(_axli_root)
endif()
