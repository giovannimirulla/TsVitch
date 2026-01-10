file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES ${TARGET_FILE}
    RESOLVED_DEPENDENCIES_VAR _resolved_deps
    UNRESOLVED_DEPENDENCIES_VAR _unresolved_deps
    DIRECTORIES ${OUTPUT_DIR} 
		${CMAKE_PREFIX_PATH}/bin 
		${CMAKE_BINARY_DIR}/bin
		$ENV{PATH}
    PRE_EXCLUDE_REGEXES "api-ms-.*" "ext-ms-.*"
    POST_EXCLUDE_REGEXES ".*[Ss]ystem32.*" ".*[Ww]indows.*"
)

foreach(_dll ${_resolved_deps})
    file(COPY ${_dll} DESTINATION ${OUTPUT_DIR}/deps)
	message(STATUS "COPY " ${_dll} " to deps" )
endforeach()

if(_unresolved_deps)
    message(WARNING "Unresolved dependencies: ${_unresolved_deps}")
endif()
