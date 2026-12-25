#pragma once
// Which arrays of a fixed size need no variable of their own in C.
//
// HIR has them as values: `%v = load @a`, `%r = call f(%v)`. Written as that, each of the two would be
// a copy. The C of the other generator hands on pointers: the caller of a function copies an array of
// more than 256 bytes only if the function may write to it, and says where such a result goes. Here is
// where that can be done without a difference that anyone could see.
#include "flow.h"

namespace goose::hir {

struct InPlace {
    const Module &m;
    const Function &f;

    vector<int> uses;                   // Of each value, how often it is named.
    vector<bool> hidden;                // Of each storage, whether something that does not name it can change it.
    vector<bool> written;               // And whether something that names it does, once it holds a parameter. ParamUnwritten should know.
    vector<int> param;                  // Of each storage, the parameter that it is made to hold, or -1.
    set<const Op *> holds;              // The `store`s that do that.
    set<int> loads;                     // The values that are used once, while what they were loaded from is the same.
    map<int, int> from;                 // And what that is, if it is a whole variable.
    set<int> dying;                     // Those that only a call needs, which is in the block that they are made in, as all are so far.
    map<int, int> lands;                // Results of calls, and the storage that each is only stored in, just then.
    map<int, int> gives;                // Results of calls that are only given, just then, and which result of this function each is.
    set<const Op *> done;               // The `store`s that are not needed with all this.
    map<const Op *, vector<const Op *>> early;  // Of a call, the `local`s after it of which it needs the storage.

    InPlace(const Module &_m, const Function &_f, bool look) : m(_m), f(_f) {
        uses.resize(f.values.size());
        hidden.resize(f.storage.size());
        written.resize(f.storage.size());
        param.assign(f.storage.size(), -1);
        for (size_t i = 0; i < f.storage.size(); i++) hidden[i] = f.storage[i].kind != L_LOCAL;
        look = look && any_of(f.values.begin(), f.values.end(), [&](auto &v) { return m.types[v.type].kind == T_FIXED; });
        if (look) Params();
        Count(f.body);
        if (!look) return;
        for (size_t i = 0; i < param.size(); i++) if (param[i] >= 0 && uses[f.params[param[i]]] > 1) param[i] = -1;
        set<int> made;
        Find(f.body, made);
    }

    bool Array(int v) const { return m.types[f.values[v].type].kind == T_FIXED; }

    // What a value is loaded from, or -1.
    static int Loaded(const Op &o) {
        auto p = o.kind == OP_LOAD ? get_if<Place>(&o.args[0]) : nullptr;
        return p && !p->onvalue && p->steps.empty() ? p->base : -1;
    }

    // Nobody but what names it can change it.
    bool Alone(int storage) const { return !hidden[storage]; }

    void Count(const Block &b) {
        for (auto &o : b.ops) {
            for (size_t i = 0; i < o.args.size(); i++) {
                if (auto v = get_if<Val>(&o.args[i]); v && !v->Immediate()) uses[v->id]++;
                if (auto s = get_if<StorageRef>(&o.args[i])) {
                    if (o.kind == OP_CALL) hidden[s->id] = true;        // A function in this one has it, too.
                    if (o.kind == OP_BUILD_INIT) written[s->id] = true;
                }
                auto p = get_if<Place>(&o.args[i]);
                if (!p) continue;
                if (p->onvalue) uses[p->base]++;
                for (auto &s : p->steps) if (s.kind == S_INDEX && !s.index.Immediate()) uses[s.index.id]++;
                if (p->onvalue) continue;
                if (o.kind == OP_REF || o.kind == OP_SLICE || o.kind == OP_FOR_REF) hidden[p->base] = true;
                if (o.kind == OP_STORE) written[p->base] = written[p->base] || !holds.count(&o);
            }
            for (auto &inner : o.blocks) Count(inner);
        }
    }

    // Storage that is declared for a parameter, which is stored there at once.
    void Params() {
        auto &ops = f.body.ops;
        for (size_t i = 1; i < ops.size(); i++) {
            auto v = ops[i].kind == OP_STORE ? get_if<Val>(&ops[i].args[1]) : nullptr;
            if (!v || v->Immediate() || !Array(v->id) || ops[i - 1].kind != OP_LOCAL) continue;
            auto &p = get<Place>(ops[i].args[0]);
            auto n = find(f.params.begin(), f.params.end(), v->id) - f.params.begin();
            if (n == (ptrdiff_t)f.params.size() || p.onvalue || !p.steps.empty() || get<StorageRef>(ops[i - 1].args[0]).id != p.base) continue;
            param[p.base] = (int)n;
            holds.insert(&ops[i]);
        }
    }

    // Whether nothing can change while this is done. (Not all of these are found between a load and its use so far.)
    static bool Quiet(const Op &o) {
        switch (o.kind) {
            case OP_LOCAL: case OP_LOAD: case OP_REF: case OP_LEN: case OP_SLICE: case OP_TEXT:
            case OP_CHECK_BOUNDS: case OP_CHECK_SLICE: case OP_CHECK_POP: case OP_CHECK_POP_N: case OP_CHECK_RESIZE: case OP_CHECK_SHRINK:
            case OP_CHECK_DIVISOR: case OP_CHECK_ASSERT:
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD: case OP_AND: case OP_OR: case OP_XOR: case OP_SHL: case OP_SHR:
            case OP_NEG: case OP_INV: case OP_NOT: case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE: case OP_CONV: case OP_WRAP:
                return true;
            default: return false;
        }
    }

    static bool Uses(const Op &o, int v) { return any_of(o.args.begin(), o.args.end(), [&](auto &a) { auto x = get_if<Val>(&a); return x && !x->Immediate() && x->id == v; }); }

    // `made` are the values from here, and from the scopes in here or around this one.
    void Find(const Block &b, set<int> &made) {
        for (size_t i = 0; i < b.ops.size(); i++) {
            auto &o = b.ops[i];
            if (o.kind == OP_CALL)
                for (auto &a : o.args) if (auto v = get_if<Val>(&a); v && !v->Immediate() && uses[v->id] == 1 && made.count(v->id) && Array(v->id)) dying.insert(v->id);
            made.insert(o.results.begin(), o.results.end());
            if (o.kind == OP_LOAD && Array(o.results[0]) && uses[o.results[0]] == 1) {
                auto j = i + 1;
                // What leads to a part of something is not kept for later. A call can need it to the end.
                auto whole = Loaded(o) >= 0;
                while (whole && j < b.ops.size() && Quiet(b.ops[j])) j++;
                if (j < b.ops.size() && Uses(b.ops[j], o.results[0]) &&
                    (b.ops[j].kind == OP_STORE || b.ops[j].kind == OP_WRITE || (b.ops[j].kind == OP_CALL && whole) || b.ops[j].kind == OP_RETURN)) {
                    loads.insert(o.results[0]);
                    if (whole) from[o.results[0]] = Loaded(o);
                }
            }
            // A function that is left gives zeros if C returns the array, and something may be done with what was there.
            if (o.kind == OP_CALL && o.blocks.empty()) Land(b, i);
            for (auto &inner : o.blocks) {
                set<int> own;
                Find(inner, o.kind == OP_SCOPE ? made : own);
            }
        }
    }
    void Land(const Block &b, size_t call) {
        auto &o = b.ops[call];
        if (auto &next = b.ops[min(call + 1, b.ops.size() - 1)]; next.kind == OP_RETURN && next.blocks.empty())
            for (size_t i = 0, nth = 0; i < f.results.size(); i++) {
                if (m.types[f.results[i]].kind == T_GROW) continue;     // It is no operand.
                auto v = get_if<Val>(&next.args[nth++]);
                if (v && !v->Immediate() && Array(v->id) && uses[v->id] == 1 && find(o.results.begin(), o.results.end(), v->id) != o.results.end()) gives[v->id] = (int)i;
            }
        set<int> taken;         // What the call reads, or gives already.
        for (auto &a : o.args) if (auto v = get_if<Val>(&a); v && !v->Immediate() && from.count(v->id)) taken.insert(from[v->id]);
        map<int, const Op *> locals;
        for (auto i = call + 1; i < b.ops.size(); i++) {
            auto &next = b.ops[i];
            if (next.kind == OP_LOCAL) { locals[get<StorageRef>(next.args[0]).id] = &next; continue; }
            auto v = next.kind == OP_STORE ? get_if<Val>(&next.args[1]) : nullptr;
            if (!v || v->Immediate() || find(o.results.begin(), o.results.end(), v->id) == o.results.end()) break;
            auto &p = get<Place>(next.args[0]);
            if (p.onvalue || !p.steps.empty()) break;
            // What is declared after the call is not known to anyone while it runs.
            if (!taken.insert(p.base).second || !Array(v->id) || uses[v->id] != 1 || (!Alone(p.base) && !locals.count(p.base))) continue;
            lands[v->id] = p.base;
            done.insert(&next);
            if (locals.count(p.base)) early[&o].push_back(locals[p.base]);
        }
    }
};

}
