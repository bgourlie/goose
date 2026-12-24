# goose-ir, the program that works on Goose's intermediate representation
# (docs/design/ir.md), and goose-ir-shape, one of its tests. Not part of a
# normal build: `cmake --build DIR --target goose-ir goose-ir-shape`.
add_executable(goose-ir main.cpp)
add_executable(goose-ir-shape test/shape.cpp)
foreach(target goose-ir goose-ir-shape)
    target_compile_features(${target} PRIVATE cxx_std_20)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /EHsc)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
    endif()
    # Blocks may be nested deeper than the 1 MB of stack allow that Windows gives.
    if(MSVC)
        target_link_options(${target} PRIVATE /STACK:67108864)
    elseif(MINGW)
        target_link_options(${target} PRIVATE LINKER:--stack,67108864)
    endif()
endforeach()
