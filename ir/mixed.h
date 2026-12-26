// Goose IR — what is around a function that ir/c.h prints between those of the compiler's own
// generator (goose-with-ir). Names, types, signatures, positions, data stacks, and what follows
// a call that a `return … from` can leave are that generator's, so that both kinds of functions
// can call each other. Only this file and with_goose.cpp know both sides.
#pragma once
#include "c.h"

namespace goose::hir {

struct Mixed : Around {
    CodeGen &cg;
    const Translator &t;        // The module, and what in the tree its parts come from.
    const Module &m;
    FnSpec *sp;
    int index;

    Mixed(CodeGen &_cg, const Translator &_t, FnSpec *_sp, int _index)
        : Around(_cg.body, _cg.ind, _cg.fdstsaves, true), cg(_cg), t(_t), m(_t.m), sp(_sp), index(_index) {
        elide = !cg.noelide;
    }

    // ---- What is not printed ----

    string Refuses(int stacks) override {
        if (sp->sf->issimd) return "a simd fn";
        // The other generator does without it, unless it is of a T[n]. What that would take here is in docs/design/ir_stage2.md, step 9.
        if (Unasked(m, m.functions[index], m.functions[index].body)) return "a copy that the program does not ask for";
        return stacks && !cg.sinfo.at(sp).needssp ? "a data stack that the signature does not have" : "";
    }
    static bool Unasked(const Module &m, const Function &f, const Block &b) {
        return any_of(b.ops.begin(), b.ops.end(), [&](auto &o) {
            if (o.why == Op::UNASKED && m.types[f.storage[get<Place>(o.args[1]).base].type].kind == T_GROW) return true;
            return any_of(o.blocks.begin(), o.blocks.end(), [&](auto &inner) { return Unasked(m, f, inner); });
        });
    }

    // Both generators have to have found that it captures the same variables.
    string RefusesCall(int function) override {
        auto &callee = m.functions[function];
        auto &[spec, with] = t.table[function];
        set<const VarDef *> here, there;
        for (size_t i = 0; i < with.size(); i++) if (callee.storage[callee.with[i]].kind == L_CAPTURED) here.insert(with[i]);
        for (auto vd : cg.sinfo.at(spec).freevars) {
            if (vd->reusable || cg.PrefVar(vd)) return "a reusable array";
            there.insert(vd);
        }
        for (size_t i = 0; i < spec->params.size(); i++) if (cg.IsPoolParam(spec, i)) return "a reference to a reusable array";
        return here == there ? "" : cat("the variables that ", callee.name, " captures");
    }

    // T[>..] and T[>..<] are one in HIR, and in C as well but for the names of what is made of them.
    string RefusesType(TypeId ty) override { return Named(ty, false) ? "" : "an array of T[>..]& and of T[>..<]&"; }
    // `inside`: ty is an element.
    bool Named(TypeId ty, bool inside) const {
        auto &i = m.types[ty];
        if (i.kind == T_BOOL || i.kind == T_INT) return true;
        if (i.kind == T_GROW && inside && t.grows.count(ty) && t.grows.at(ty).size() > 1) return false;
        return Named(i.sub, inside || i.kind == T_FIXED || i.kind == T_SLICE);
    }

    // ---- Names ----

    string Fresh() override { return cg.T(); }
    string Label() override { return cg.Lbl(); }
    string Local(const string &name) override { return cg.Unique2(cg.Sanitize(name)); }
    string Param(int nth) override { return cg.LocalName(sp->params[InTree(index, nth)]); }
    Handed With(int nth) override {
        auto vd = t.table[index].with[nth];
        return { cg.LocalName(vd), cg.VStkOf(vd) };
    }
    string Stack(int num) override { return cg.SpIdx(num); }

    // ---- What stands outside of functions ----

    string Type(TypeId ty) override { return cg.CT(Tree(ty)); }
    string Bytes(const string &text) override { return cg.StrRaw(text); }
    string Where(int pos) override { return cg.LocArgs(LineOf(pos)); }
    Line LineOf(int pos) const { return pos < 0 ? sp->sf->line : t.LineOf(m.positions[pos]); }

    vector<TypeExpr *> trees;
    // A type of the tree that is this one.
    TypeExpr *Tree(TypeId ty) {
        trees.resize(m.types.size());
        if (trees[ty]) return trees[ty];
        auto &i = m.types[ty];
        auto line = sp->sf->line;
        switch (i.kind) {
            case T_BOOL:  return trees[ty] = cg.ast.booltype;
            case T_INT:   return trees[ty] = cg.ast.inttypes[(i.sign ? IS_I8 : IS_U8) + countr_zero((unsigned)i.bits / 8)];
            case T_REF:   return trees[ty] = cg.ast.RefTo(Tree(i.sub), line);
            case T_SLICE: return trees[ty] = cg.ast.SliceOf(Tree(i.sub), line);
            case T_FIXED: return trees[ty] = cg.ast.ArrayOf(Tree(i.sub), A_FIXED, line, i.count);
            case T_GROW:  break;
        }
        auto it = t.grows.find(ty);
        return trees[ty] = cg.ast.ArrayOf(Tree(i.sub), it == t.grows.end() ? A_GROW : *it->second.begin(), line);
    }

    // ---- Functions ----

    // An array that is passed by value is a parameter in the tree, and storage that is handed over here.
    int WithOf(int function, const VarDef *vd) const {
        auto &with = t.table[function].with;
        auto i = find(with.begin(), with.end(), vd) - with.begin();
        return (size_t)i < with.size() ? (int)i : -1;
    }
    size_t InTree(int function, int param) const {
        auto &params = t.table[function].spec->params;
        size_t i = 0;
        while (WithOf(function, params[i]) >= 0 || param--) i++;
        return i;
    }

    int Own(int function) override { return cg.sinfo.at(t.table[function].spec).cret; }
    bool Lent(int param) override { return cg.ParamUnwritten(sp, InTree(index, param)); }
    // The generator does not know that a `chunk` can be written through (a function with one has no HIR).
    bool Keeps(int function, int param) override {
        auto to = t.table[function].spec;
        auto chunks = false;
        std::function<void(Node *)> look = [&](Node *n) {
            if (auto c = n ? Is<goose::Call>(n) : nullptr) chunks |= c->builtin == B_CHUNK || c->builtin == B_CHUNK_AT;
            if (n && !chunks) RunChildren(n, look);
        };
        if (!cg.ParamUnwritten(to, InTree(function, param))) return false;
        look(to->body);
        return !chunks;
    }

    vector<Takes> Order(int function) override {
        vector<Takes> all;
        auto spec = t.table[function].spec;
        auto nth = 0;
        for (auto p : spec->params) {
            auto with = WithOf(function, p);
            all.push_back({ with >= 0, with >= 0 ? with : nth++ });
        }
        for (auto vd : cg.sinfo.at(spec).freevars) all.push_back({ true, WithOf(function, vd) });
        return all;
    }
    void Push(vector<string> &args, TypeId ty, const string &x) override { cg.PushArg(args, Tree(ty), false, x); }
    void Invoke(int function, vector<string> &args, int free, int pos, string &own, bool check) override {
        auto to = t.table[function].spec;
        cg.stknext = free;
        cg.norfcheck = !check;
        cg.EmitSpecInvoke(to, cg.sinfo.at(to).cname, args, {}, LineOf(pos), own, false);
        cg.norfcheck = false;
    }
    void Check(int function) override { cg.EmitRfCheck(t.table[function].spec); }

    // One of these can be a function that has no HIR.
    map<int, FnSpec *> goals;
    Goal To(FnSpec *spec) {
        auto it = cg.fromids.find(spec);
        Goal to { it == cg.fromids.end() ? -1 : it->second, {} };
        for (auto r : spec->rets) to.grows.push_back(!cg.IsFix(r));
        goals[to.id] = spec;
        return to;
    }
    Goal To(int function) override { return To(t.table[function].spec); }
    vector<Goal> Leaving(int function) override {
        vector<Goal> all;
        for (auto to : t.table[function].spec->needs) all.push_back(To(to));
        sort(all.begin(), all.end(), [](auto &a, auto &b) { return a.id < b.id; });
        return all;
    }
    void Declare(const Goal &to) override { cg.EnsureFromChannels(goals.at(to.id)); }
    void Leave(int id) override { cg.PropagateReturn(cat(id)); }
};

}  // namespace goose::hir
