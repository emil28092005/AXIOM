if(NOT TARGET Axiom::Triad)
    get_filename_component(_axtr_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
    add_library(Axiom::Triad SHARED IMPORTED)
    set_target_properties(Axiom::Triad PROPERTIES
        IMPORTED_LOCATION "${_axtr_root}/lib/libaxiom_triad.so"
        INTERFACE_INCLUDE_DIRECTORIES "${_axtr_root}/include")
    set(AxiomTriad_TABLES "${_axtr_root}/share/axiom/triad")
    unset(_axtr_root)
endif()
