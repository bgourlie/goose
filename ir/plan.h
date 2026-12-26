// Goose IR — what has to be known of all functions of a module before the code of one can be
// written: how they are called, and how many data stacks a program needs. It is worked out from
// MIR alone, so it is the same for C and for machine code, and anew after each pass that changes
// a function.
#pragma once
#include "verify.h"
#include "inplace.h"

namespace goose::hir {

// An array of a fixed size of more bytes than this is handed over by a pointer to it, and given
// where a pointer says.
constexpr int64_t BY_POINTER = 256;
inline bool ByPointer(const Module &m, TypeId t) { return m.types[t].kind == T_FIXED && m.RoomOf(t).size > BY_POINTER; }

// How many data stacks a program can have (GS_MAX_STACKS in runtime.h).
constexpr int64_t MAXSTACKS = 1024;

struct Plan {
    struct Of {
        int stacks = 0;         // How many data stacks it uses itself, counted from the first that its caller leaves it.
        int64_t all = 0;        // And together with what it calls. If there is one, it is told which is the first.
        int own = -1;           // Which of its results the call itself gives: the first that needs no place to go to.
        bool placed = false;    // It is told where it was called from: a failure in a library is one of the program's line that called it. Where the program can be entered, nobody has called it.
        vector<bool> keeps;     // Of each parameter that comes by a pointer, whether what is there stays as it is. Then it need not be a copy.
    };
    vector<Of> of;              // Each function.
    int64_t all = 0;            // How many data stacks the program needs, whichever way it is entered.
    vector<Returning> from;     // ReturnsFrom.
    string wrong;               // Why there is no plan, or "".

    explicit Plan(const Module &m) : of(m.functions.size()), from(ReturnsFrom(m)) {
        for (size_t i = 0; i < of.size(); i++) {
            auto &f = m.functions[i];
            if (f.external) { of[i].own = f.results.empty() ? -1 : 0; continue; }
            if (!f.mir) { wrong = cat(f.name, f.declared ? " has no body here" : " is not MIR"); return; }
            for (size_t r = 0; r < f.results.size() && of[i].own < 0; r++)
                if (m.types[f.results[r]].kind != T_GROW && !ByPointer(m, f.results[r])) of[i].own = (int)r;
            of[i].stacks = Stacks(m, f.body);
            Keeps(m, f, of[i].keeps);
        }
        for (auto again = true; again;) {
            again = false;
            for (size_t i = 0; i < of.size(); i++) again |= !m.functions[i].Entry() && !of[i].placed && (of[i].placed = Places(m, m.functions[i], m.functions[i].body));
        }
        Count(m);
        for (auto i : m.Entries()) all = max(all, of[i].all);
        if (wrong.empty() && all > MAXSTACKS) wrong = cat("the program needs ", all, " data stacks at once");
    }

private:
    int Stacks(const Module &m, const Block &b) const {
        auto n = 0;
        for (auto &o : b.ops) {
            if (o.kind == OP_TAKE || o.kind == OP_PRINT) n = max(n, o.num + 1);
            for (auto &inner : o.blocks) {
                if (!inner.ops.empty() && inner.ops[0].kind == OP_ASIDE) n = max(n, inner.ops[0].num + max(0, Brings(m, from, o)));
                n = max(n, Stacks(m, inner));
            }
        }
        return n;
    }

    // All of them. In a recursion nothing may be on a stack while the function calls itself, or
    // each round would need one more.
    void Count(const Module &m) {
        auto cycles = Cycles(m);
        auto Look = [&](auto &self, const Block &b, auto what) -> void {
            for (auto &o : b.ops) {
                if (o.kind == OP_CALL) what(o);
                for (auto &inner : o.blocks) self(self, inner, what);
            }
        };
        for (size_t i = 0; i < of.size(); i++) of[i].all = of[i].stacks;
        for (size_t round = 0; round <= of.size(); round++) {
            auto again = false;
            for (size_t i = 0; i < of.size(); i++)
                Look(Look, m.functions[i].body, [&](const Op &o) {
                    auto n = of[o.callee].all;
                    if (!n || n + o.num <= of[i].all) return;
                    of[i].all = n + o.num;
                    again = true;
                });
            if (!again) return;
        }
        for (size_t i = 0; i < of.size(); i++)
            Look(Look, m.functions[i].body, [&](const Op &o) {
                if (cycles[i] && cycles[i] == cycles[o.callee] && o.num) wrong = cat(m.functions[i].name, " has something on a data stack while it calls itself");
            });
    }

    bool Places(const Module &m, const Function &f, const Block &b) const {
        return any_of(b.ops.begin(), b.ops.end(), [&](auto &o) {
            auto inlibrary = o.pos >= 0 && m.files[m.positions[o.pos].file].library;
            if (inlibrary && (CanAbort(m, f, o) || (o.kind == OP_CALL && of[o.callee].placed))) return true;
            return any_of(o.blocks.begin(), o.blocks.end(), [&](auto &inner) { return Places(m, f, inner); });
        });
    }

    // Only the storage that a parameter is made to hold is written where the parameter is, or can be found there.
    static void Keeps(const Module &m, const Function &f, vector<bool> &keeps) {
        keeps.assign(f.params.size(), true);
        if (none_of(f.params.begin(), f.params.end(), [&](int v) { return ByPointer(m, f.values[v].type); })) return;
        InPlace place { m, f, true };
        for (size_t s = 0; s < f.storage.size(); s++)
            if (auto n = place.param[s]; n >= 0) keeps[n] = !place.written[s] && place.Alone((int)s);
    }
};

}  // namespace goose::hir
