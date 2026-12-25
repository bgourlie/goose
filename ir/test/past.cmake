# goose-ir-past, for ir/test/assigned.py: goose-ir with a type checker that says
# where a variable may be used before it is assigned, or a `let` assigned twice,
# and goes on. So the programs that `goose` refuses for that get to HIR.
#
# It has copies of three files of the compiler, with a few places changed. Each has
# to be there once as it is given here. If one is not, src/ has changed, and only
# building this target fails.
set(past "${CMAKE_CURRENT_BINARY_DIR}/past")
set(pastchanged "")
file(GLOB pastheaders RELATIVE "${PROJECT_SOURCE_DIR}/src" "${PROJECT_SOURCE_DIR}/src/*.h")
list(REMOVE_ITEM pastheaders typecheck_exprs.h typecheck_flow.h)

function(past_file name)
    set(source "${PROJECT_SOURCE_DIR}/src/${name}")
    if(NOT EXISTS "${source}")
        set(pastchanged "${pastchanged} src/${name}, which is not there." PARENT_SCOPE)
        return()
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" text)
    string(REPLACE "\r\n" "\n" text "${text}")
    math(EXPR last "${ARGC} - 1")
    foreach(i RANGE 1 ${last} 2)
        math(EXPR j "${i} + 1")
        string(REPLACE "${ARGV${i}}" "" without "${text}")
        string(LENGTH "${text}" before)
        string(LENGTH "${without}" after)
        string(LENGTH "${ARGV${i}}" one)
        math(EXPR gone "${before} - ${after}")
        if(NOT gone EQUAL one)
            math(EXPR nth "${j} / 2")
            set(pastchanged "${pastchanged} src/${name}, change ${nth}.")
        endif()
        string(REPLACE "${ARGV${i}}" "${ARGV${j}}" text "${text}")
    endforeach()
    # The other headers are not beside it. src/ cannot be a place to look for them,
    # as <process.h> would then be found there.
    foreach(header ${pastheaders})
        string(REPLACE "#include \"${header}\"" "#include \"${PROJECT_SOURCE_DIR}/src/${header}\"" text "${text}")
    endforeach()
    set(pastchanged "${pastchanged}" PARENT_SCOPE)
    file(WRITE "${past}/${name}.new" "${text}")
    configure_file("${past}/${name}.new" "${past}/${name}" COPYONLY)
endfunction()

past_file(main.cpp
    [[#include "typecheck.h"]]
    [[#include "typecheck.h"
#include <past.h>]])

past_file(typecheck_exprs.h
    [[        if (lv.var && (!lv.var->isvar || !SafeUninitAccess(lv.var->type)))
            RequireAssigned(lv.var, n);]]
    [[        auto fine = lv.var && lv.var->isvar && SafeUninitAccess(lv.var->type);
        auto parts = lv.var && !lv.var->assigned && lv.var->type->kind == TY_ARRAY;
        if (parts && past.Goes(ast, fine ? "allowed" : "part", lv.var, n)) return lv;
        if (lv.var && !fine) RequireAssigned(lv.var, n);]]

    [[    if (vd->assigned) return;
    // Its initializer's check failed and reported why: a use is no error]]
    [[    if (vd->assigned || (use.empty() && past.Goes(ast, "use", vd, at))) return;
    // Its initializer's check failed and reported why: a use is no error]])

past_file(typecheck_flow.h
    [[            d->assigned = d->maybeassigned = false;
]]
    [[            d->assigned = d->maybeassigned = false;
            past.late.insert(d);
]]
    [[        if (!lv.var->isvar && lv.var->assigned)
            FixError(a, cat("cannot rebind let "]]
    [[        if (!lv.var->isvar && lv.var->assigned && !past.Goes(ast, "again", lv.var, a))
            FixError(a, cat("cannot rebind let "]]
    [[        CompoundAssign(a, lv.type, WholeWritable(lv));
        if (lv.var) RequireAssigned(lv.var, a);]]
    [[        CompoundAssign(a, lv.type, WholeWritable(lv));
        // What it is changed by may have assigned it.
        if (lv.var && !lv.var->isvar && lv.var->maybeassigned) past.Goes(ast, "again", lv.var, a);
        if (lv.var) RequireAssigned(lv.var, a);]]
    [[    if (lv.letbound && !lv.copyof)
        FixError(at, cat("cannot assign to let "]]
    [[    // What it has no value for yet is refused as a use.
    auto first = lv.var && past.late.count(lv.var) && !lv.var->maybeassigned;
    if (lv.letbound && !lv.copyof && !first && !(lv.var && past.Goes(ast, "again", lv.var, at)))
        FixError(at, cat("cannot assign to let "]]
    [[    if (!vd->isvar && vd->maybeassigned)
        FixError(at, cat("cannot ", verb]]
    [[    if (!vd->isvar && vd->maybeassigned && !past.Goes(ast, "again", vd, at))
        FixError(at, cat("cannot ", verb]])

if(pastchanged)
    add_custom_target(goose-ir-past
        COMMAND "${CMAKE_COMMAND}" -E echo "src/ has changed where ir/test/past.cmake changes it:${pastchanged}"
        COMMAND "${CMAKE_COMMAND}" -E false)
else()
    goose_ir(goose-ir-past)
    target_compile_definitions(goose-ir-past PRIVATE GOOSE_IR_PAST)
    target_include_directories(goose-ir-past BEFORE PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/test")
endif()
