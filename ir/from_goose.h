// Goose IR — from a Goose file to HIR: the compiler's own parser and checker, and
// then translate.h. It is compiled apart from the rest, because it takes in all
// of the compiler.
#pragma once

namespace goose::hir {

struct FromGoose {
    bool accepted = false;  // By the compiler, which has said on standard error what it has to say.
    string notcovered;      // What HIR, or the translation, has no form for yet, and where.
    Module module;          // If there is nothing like that.
    // Of a translation function by function: each that the program can get to, and why
    // it is not covered, if so.
    struct Part { string name, place, notcovered; };
    vector<Part> parts;
};

// The compiler looks for the standard library in the directory given, if one is,
// and else where this program is. `functions`: function by function, and not as a whole.
FromGoose TranslateFile(const string &path, const string &stdlib, const char *argv0, bool debug, bool functions = false);

}  // namespace goose::hir
