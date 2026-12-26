#pragma once
// Which values need no variable in C, but can stand where they are used (docs/design/ir.md, Appendix B).
//
// HIR gives each step of a computation a name. If each of these were a variable, that would cost nothing
// with clang and gcc, which have the same machine code for both. But TinyCC stores each variable, and
// loads it again.
#include "inplace.h"

namespace goose::hir {

struct Folds {
    const Module &m;
    const Function &f;
    const InPlace &place;

    set<int> names;         // What a whole variable holds, or how long that is, if it stays the same up to the last use.
    set<int> folds;         // What only the next operation uses, and once.

    Folds(const Module &_m, const Function &_f, const InPlace &_place) : m(_m), f(_f), place(_place) { Find(f.body); }

    bool Has(const Op &o) const { return o.results.size() == 1 && (names.count(o.results[0]) || folds.count(o.results[0])); }

    // How often an operation itself uses a value.
    static int Times(const Op &o, int v) {
        int n = 0;
        auto Is = [&](const Val &x) { n += !x.Immediate() && x.id == v; };
        for (auto &a : o.args) {
            if (auto x = get_if<Val>(&a)) Is(*x);
            auto p = get_if<Place>(&a);
            if (!p) continue;
            n += p->onvalue && p->base == v;
            for (auto &s : p->steps) if (s.kind == S_INDEX) Is(s.index);
        }
        return n;
    }

    // Whether one is printed so that everything it uses is read before it changes anything. The head of a loop
    // is read again and again.
    static bool ReadsFirst(const Op &o) {
        switch (o.kind) {
            // A `return` stores its results one by one, but the caller has new variables for them.
            case OP_STORE: case OP_STORE_INIT: case OP_WRITE: case OP_PUSH: case OP_CALL: case OP_IF: case OP_RETURN: return true;
            default: return Quiet(o);
        }
    }

    // One that gives an expression in C. It has each operand once, and is of its own type. DIV and MOD can have
    // more of them.
    static bool Expression(const Op &o) {
        switch (o.kind) {
            case OP_LOAD: case OP_LEN:
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_NEG: case OP_AND: case OP_OR: case OP_XOR: case OP_INV: case OP_SHL: case OP_SHR:
            case OP_NOT: case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE: case OP_WRAP: case OP_CONV: return true;
            default: return false;
        }
    }

    // Whether this one takes an expression for the value: as an operand, or as what it stores somewhere.
    static bool Takes(const Op &o, int v) {
        auto at = o.kind == OP_STORE || o.kind == OP_STORE_INIT || o.kind == OP_WRITE || o.kind == OP_PUSH ? 1 : 0;
        if (at == 0 && o.kind != OP_IF && o.kind != OP_CALL && o.kind != OP_RETURN && !Expression(o)) return false;
        return any_of(o.args.begin() + at, o.args.end(), [&](auto &a) { auto x = get_if<Val>(&a); return x && !x->Immediate() && x->id == v; });
    }

    bool Name(const Block &b, size_t i) const {
        auto &o = b.ops[i];
        auto p = o.kind == OP_LOAD || o.kind == OP_LEN ? get_if<Place>(&o.args[0]) : nullptr;
        auto slice = o.kind == OP_LEN ? get_if<Val>(&o.args[0]) : nullptr;
        // A parameter keeps its variable for itself.
        if (slice && find(f.params.begin(), f.params.end(), slice->id) != f.params.end()) return true;
        if (p ? p->onvalue || !p->steps.empty() : !slice || !names.count(slice->id)) return false;
        // Those in the blocks of an operation are not found here.
        auto left = place.uses[o.results[0]];
        for (i++; i < b.ops.size() && left; i++) {
            auto n = Times(b.ops[i], o.results[0]);
            if (n && !ReadsFirst(b.ops[i])) return false;
            left -= n;
            if (left && !Quiet(b.ops[i])) return false;
        }
        return !left;
    }

    static constexpr int DEEPEST = 8;

    void Find(const Block &b) {
        int waits = -1, deep = 0;       // What the last operation gives, if the next one could take it, and how many are in that.
        for (size_t i = 0; i < b.ops.size(); i++) {
            auto &o = b.ops[i];
            for (auto &inner : o.blocks) Find(inner);
            auto v = o.results.size() == 1 ? o.results[0] : -1;
            auto kind = v >= 0 ? m.types[f.values[v].type].kind : T_FIXED;
            auto number = kind == T_INT || kind == T_BOOL;
            // This does nothing where it stands, and uses nothing. Nor does one that nobody needs.
            if ((number || kind == T_REF || kind == T_SLICE) && Name(b, i)) { names.insert(v); continue; }
            auto taken = waits >= 0 && deep < DEEPEST && Takes(o, waits);
            if (taken) folds.insert(waits);
            deep = taken ? deep + 1 : 0;
            waits = number && place.uses[v] == 1 && Expression(o) ? v : -1;
        }
    }
};

}
