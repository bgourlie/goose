// What goose-ir-past adds to the type checker (past.cmake).
#pragma once

namespace goose {

// Whether the checker goes on past an error about the assignment of a variable,
// which it only does for one that is declared without a value. It says so on
// standard error: `past: FILE:LINE: KIND NAME`.
//
//   use      it may be used before it is assigned
//   part     the same, of a part of an array
//   allowed  the same, where the checker has nothing against it
//   again    it is a `let`, and may be assigned already
struct Past {
    set<const VarDef *> late;       // Those that are declared without a value.
    set<string> said;

    bool Goes(const Ast &ast, const char *kind, const VarDef *vd, const Node *at) {
        if (!late.count(vd)) return false;
        auto s = cat("past: ", ast.sources[at->line.fileidx].first, ":", at->line.line, ": ", kind, " ", vd->name, "\n");
        if (said.insert(s).second) fputs(s.c_str(), stderr);
        return true;
    }
};
inline Past past;

}  // namespace goose
