# goose-ir, the program that works on Goose's intermediate representation
# (docs/design/ir.md). Not part of a normal build: `cmake --build DIR --target
# goose-ir`.
add_executable(goose-ir main.cpp)
target_compile_features(goose-ir PRIVATE cxx_std_20)
if(MSVC)
    target_compile_options(goose-ir PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_compile_definitions(goose-ir PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(goose-ir PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()
