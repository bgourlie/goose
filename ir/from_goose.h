// Goose IR — from a Goose file to HIR: the compiler's own parser and checker, and
// then translate.h. It is compiled apart from the rest, because it takes in all
// of the compiler.
#pragma once

namespace goose::hir {

struct FromGoose {
    bool accepted = false;  // By the compiler, which has said on standard error what it has to say.
    string notcovered;      // What HIR, or the translation, has no form for yet, and where.
    Module module;          // If there is nothing like that. What its functions reach is not said yet (uses.h).
    // Of a translation function by function: each that the program can get to, and why
    // it is not covered, if so.
    struct Part { string name, place, notcovered; };
    vector<Part> parts;
};

// The compiler looks for the standard library in the directory given, if one is,
// and else where this program is. `functions`: function by function, and not as a whole.
// `judge`: the compiler goes on to the end, since a part of what it refuses is only found there.
FromGoose TranslateFile(const string &path, const string &stdlib, const char *argv0, bool debug, bool functions = false, bool judge = false);

// Calls it where a call can go as deep as in the compiler.
int OnLargeStack(const function<int()> &f);

// The runtime's text for a program in C: what comes before the program's types, and what comes
// after them. If it does not stand alone, it is linked with what `goose --emit-runtime` writes.
struct Runtime { string before, after; };
Runtime RuntimeText(bool standalone);

}  // namespace goose::hir
