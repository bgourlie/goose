# goose-ir-past, for ir/test/assigned.py: goose-ir with a type checker that says
# where a variable may be used before it is assigned, or a `let` assigned twice,
# and goes on. So the programs that `goose` refuses for that get to HIR.
#
# It has copies of three files of the compiler, with a few places changed (../patched.cmake).
set(goose-ir-past_files main.cpp typecheck_exprs.h typecheck_flow.h)

patched_file(goose-ir-past main.cpp
    [[#include "typecheck.h"]]
    [[#include "typecheck.h"
#include <past.h>]])

patched_file(goose-ir-past typecheck_exprs.h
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

patched_file(goose-ir-past typecheck_flow.h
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

patched_target(goose-ir-past main.cpp from_goose.cpp)
if(NOT goose-ir-past_changed)
    target_compile_definitions(goose-ir-past PRIVATE GOOSE_IR_PAST)
    target_include_directories(goose-ir-past BEFORE PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test")
endif()
