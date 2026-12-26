# goose-with-ir: goose, with C from HIR for the functions that ir/c.h can print, and
# without the optimizer and the removal of bounds checks (docs/design/ir_stage2.md).
# It has copies of three files of the compiler, with a few places changed (patched.cmake).
set(goose-with-ir_files main.cpp optimize.h codegen_emit.h)

patched_file(goose-with-ir main.cpp
    [[        Optimizer opt(ast, optlevel);]]
    [[        hir::MakeForC(ast);
        Optimizer opt(ast, optlevel);]]
    [[            bce.RunAll();]]
    [[            bce.explain = false;]])

patched_file(goose-with-ir optimize.h
    [[        // Reachability and use counts from the roots.
        ReachRoots();]]
    [[        // Reachability and use counts from the roots.
        ReachRoots();
        if (hir::NOOPTIMIZER) return;]])

patched_file(goose-with-ir codegen_emit.h
    [[inline void CodeGen::EmitSpec(FnSpec *sp, bool er) {]]
    [[inline void CodeGen::EmitSpec(FnSpec *sp, bool er) {
    if (hir::EmitFromIr(*this, sp, er)) return;]])

patched_target(goose-with-ir with_goose.cpp)
