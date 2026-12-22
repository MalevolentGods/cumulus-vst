# Copy only into the build's private scan directory. Never modify a user VST3 folder.
function(cumulus_stage target)
    get_target_property(bundle ${target} SMTG_PLUGIN_PACKAGE_PATH)
    if(WIN32 AND NOT CMAKE_CONFIGURATION_TYPES)
        # The SDK sets this directory only for multi-configuration generators.
        get_target_property(arch ${target} SMTG_WIN_ARCHITECTURE_NAME)
        set_target_properties(${target} PROPERTIES LIBRARY_OUTPUT_DIRECTORY
            "${bundle}/Contents/${arch}")
    endif()
    smtg_target_add_plugin_resources(${target} RESOURCES "THIRD_PARTY_NOTICES.md")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${PROJECT_BINARY_DIR}/scan"
        COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${bundle}"
            "${PROJECT_BINARY_DIR}/scan/Cumulus.vst3"
        VERBATIM)
    if(WIN32 AND target STREQUAL "Cumulus")
        # Distribution copy: the single-file form of a VST3 on Windows (the
        # module DLL named .vst3). Tests keep using the bundle in scan/.
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${PROJECT_BINARY_DIR}/dist"
            COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:${target}>"
                "${PROJECT_BINARY_DIR}/dist/Cumulus.vst3"
            COMMAND "${CMAKE_COMMAND}" -E copy "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
                "${PROJECT_BINARY_DIR}/dist/THIRD_PARTY_NOTICES.md"
            VERBATIM)
    endif()
    if(APPLE)
        set(prepare "${PROJECT_SOURCE_DIR}/tools/prepare-macos-bundle.sh")
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${prepare}")
        add_test(NAME macos_moduleinfo COMMAND /bin/bash
            "${PROJECT_SOURCE_DIR}/tests/integration/macos-moduleinfo.sh"
            "${PROJECT_BINARY_DIR}/scan/Cumulus.vst3" "${prepare}"
            "$<TARGET_FILE:moduleinfotool>" "${PROJECT_VERSION}")
        # Seal the entire private bundle after all resources are present.
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND /bin/bash "${prepare}"
                "${PROJECT_BINARY_DIR}/scan/Cumulus.vst3" "$<TARGET_FILE:moduleinfotool>" "${PROJECT_VERSION}"
            COMMAND /usr/bin/codesign --force --sign - --timestamp=none
                "${PROJECT_BINARY_DIR}/scan/Cumulus.vst3"
            COMMAND /usr/bin/codesign --verify --strict
                "${PROJECT_BINARY_DIR}/scan/Cumulus.vst3"
            VERBATIM)
    endif()
endfunction()
