# Copies the DLLs used by TARGET_FILE to OUTPUT_DIR, leaving out the ones that belong to Windows
file(TO_CMAKE_PATH "$ENV{PATH}" _path)
set(_directories ${OUTPUT_DIR} ${_path})
foreach (_prefix ${SEARCH_DIR})
    list(APPEND _directories ${_prefix}/bin)
endforeach ()

file(GET_RUNTIME_DEPENDENCIES
        EXECUTABLES ${TARGET_FILE}
        RESOLVED_DEPENDENCIES_VAR _resolved
        UNRESOLVED_DEPENDENCIES_VAR _unresolved
        DIRECTORIES ${_directories}
        PRE_EXCLUDE_REGEXES "api-ms-.*" "ext-ms-.*"
        POST_EXCLUDE_REGEXES ".*[Ss]ystem32.*" ".*[Ww]indows.*")

file(COPY ${_resolved} DESTINATION ${OUTPUT_DIR})

if (_unresolved)
    message(WARNING "Unresolved dependencies: ${_unresolved}")
endif ()
