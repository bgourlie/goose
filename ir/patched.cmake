# Copies of files of the compiler with a few places changed, for programs that need a
# compiler that does something else. src/ stays as it is.
#
#   set(NAME_files main.cpp typecheck.h)    # All that NAME has a copy of.
#   patched_file(NAME main.cpp OLD NEW [OLD NEW]...)
#   patched_target(NAME SOURCE...)
#
# writes patched/NAME/main.cpp in the build folder. Each OLD has to be there once as it is given.
# If one is not, src/ has changed, and only building the target NAME fails.
file(GLOB patched_headers RELATIVE "${PROJECT_SOURCE_DIR}/src" "${PROJECT_SOURCE_DIR}/src/*.h")

function(patched_file name file)
    set(source "${PROJECT_SOURCE_DIR}/src/${file}")
    if(NOT EXISTS "${source}")
        set(${name}_changed "${${name}_changed} src/${file}, which is not there." PARENT_SCOPE)
        return()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    math(EXPR last "${ARGC} - 1")
    foreach(i RANGE 2 ${last} 2)
        math(EXPR j "${i} + 1")
        string(REPLACE "${ARGV${i}}" "" without "${text}")
        string(LENGTH "${text}" before)
        string(LENGTH "${without}" after)
        string(LENGTH "${ARGV${i}}" one)
        math(EXPR gone "${before} - ${after}")
        if(NOT gone EQUAL one)
            math(EXPR nth "${i} / 2")
            set(${name}_changed "${${name}_changed} src/${file}, change ${nth}.")
        endif()
        string(REPLACE "${ARGV${i}}" "${ARGV${j}}" text "${text}")
    endforeach()
    # The other headers are not beside it. src/ cannot be a place to look for them,
    # as <process.h> would then be found there.
    foreach(header ${patched_headers})
        if(NOT header IN_LIST ${name}_files)
            string(REPLACE "#include \"${header}\"" "#include \"${PROJECT_SOURCE_DIR}/src/${header}\"" text "${text}")
        endif()
    endforeach()
    set(${name}_changed "${${name}_changed}" PARENT_SCOPE)
    set(to "${CMAKE_CURRENT_BINARY_DIR}/patched/${name}/${file}")
    file(WRITE "${to}.new" "${text}")
    configure_file("${to}.new" "${to}" COPYONLY)
endfunction()

# The program, of the SOURCEs, with the copies to be included as <NAME/main.cpp>.
function(patched_target name)
    if(${name}_changed)
        add_custom_target(${name}
            COMMAND "${CMAKE_COMMAND}" -E echo "src/ has changed where ${name} changes it:${${name}_changed}"
            COMMAND "${CMAKE_COMMAND}" -E false)
    else()
        goose_ir(${name} ${ARGN})
        target_include_directories(${name} BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/patched")
    endif()
endfunction()
