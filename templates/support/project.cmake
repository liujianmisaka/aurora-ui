function(aurora_project_resources target)
    add_custom_target(${target}_project_assets ALL
        COMMAND pwsh -NoProfile -File "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/stage-resources.ps1"
            -Source "${CMAKE_CURRENT_SOURCE_DIR}" -Build "$<TARGET_FILE_DIR:${target}>"
            -Compiler "${AURORA_RESOURCE_COMPILER}"
        DEPENDS ${ARGN} VERBATIM)
endfunction()
