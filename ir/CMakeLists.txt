# goose-ir, the program that works on Goose's intermediate representation
# (docs/design/ir.md), goose-with-ir, the compiler with C from it, and goose-ir-shape
# and goose-ir-past, for its tests. Not part of a normal build:
# `cmake --build DIR --target goose-ir goose-with-ir goose-ir-shape goose-ir-past`.

function(ir_options name)
    target_compile_features(${name} PRIVATE cxx_std_20)
    # Blocks may be nested deeper than the 1 MB of stack allow that Windows gives.
    if(MSVC)
        target_link_options(${name} PRIVATE /STACK:67108864)
    elseif(MINGW)
        target_link_options(${name} PRIVATE LINKER:--stack,67108864)
    endif()
endfunction()

# goose-ir is a compiler as well, with from_goose.cpp in place of goose's
# src/main.cpp, which that includes.
get_target_property(sources goose SOURCES)
list(REMOVE_ITEM sources src/main.cpp)
list(TRANSFORM sources PREPEND "${PROJECT_SOURCE_DIR}/" REGEX "^src/")
function(goose_ir name)
    add_executable(${name} ${ARGN} ${sources})
    foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_OPTIONS LINK_LIBRARIES)
        set_property(TARGET ${name} PROPERTY ${prop} "$<TARGET_PROPERTY:goose,${prop}>")
    endforeach()
    set_property(TARGET ${name} PROPERTY C_STANDARD 11)
    add_dependencies(${name} goose_version tcc_runtime)
    ir_options(${name})
endfunction()
goose_ir(goose-ir main.cpp from_goose.cpp)
include(patched.cmake)
include(test/past.cmake)
include(with_ir.cmake)

add_executable(goose-ir-shape test/shape.cpp)
if(MSVC)
    target_compile_options(goose-ir-shape PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_compile_definitions(goose-ir-shape PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(goose-ir-shape PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()
ir_options(goose-ir-shape)
