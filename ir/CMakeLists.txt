# goose-ir, the program that works on Goose's intermediate representation
# (docs/design/ir.md), and goose-ir-shape, one of its tests. Not part of a
# normal build: `cmake --build DIR --target goose-ir goose-ir-shape`.

# goose-ir is a compiler as well, with from_goose.cpp in place of goose's
# src/main.cpp, which that includes.
get_target_property(sources goose SOURCES)
list(REMOVE_ITEM sources src/main.cpp)
list(TRANSFORM sources PREPEND "${PROJECT_SOURCE_DIR}/" REGEX "^src/")
add_executable(goose-ir main.cpp from_goose.cpp ${sources})
foreach(prop INCLUDE_DIRECTORIES COMPILE_DEFINITIONS COMPILE_OPTIONS LINK_OPTIONS LINK_LIBRARIES)
    set_property(TARGET goose-ir PROPERTY ${prop} "$<TARGET_PROPERTY:goose,${prop}>")
endforeach()
set_property(TARGET goose-ir PROPERTY C_STANDARD 11)
add_dependencies(goose-ir goose_version tcc_runtime)

add_executable(goose-ir-shape test/shape.cpp)
if(MSVC)
    target_compile_options(goose-ir-shape PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_compile_definitions(goose-ir-shape PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(goose-ir-shape PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()

foreach(target goose-ir goose-ir-shape)
    target_compile_features(${target} PRIVATE cxx_std_20)
    # Blocks may be nested deeper than the 1 MB of stack allow that Windows gives.
    if(MSVC)
        target_link_options(${target} PRIVATE /STACK:67108864)
    elseif(MINGW)
        target_link_options(${target} PRIVATE LINKER:--stack,67108864)
    endif()
endforeach()
