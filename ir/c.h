// Goose IR — C from HIR, for goose-with-ir (docs/design/ir_stage2.md). It prints the
// body of one function after the other, between those of the compiler's own generator.
//
// What a function has to keep to so that both kinds can call each other comes from that
// generator: signatures, positions, data stacks, and what follows a call that a
// `return … from` can leave. What the operations do is said here, with the names of
// src/runtime/runtime.h.
#pragma once

namespace goose::hir {

struct ToC {
    CodeGen &cg;
    const Translator &t;        // The module, and what in the tree its parts come from.
    const Module &m;
    FnSpec *sp;
    int index;
    const Function &f;

    ToC(CodeGen &_cg, const Translator &_t, FnSpec *_sp, int _index)
        : cg(_cg), t(_t), m(_t.m), sp(_sp), index(_index), f(m.functions[_index]) {}

    // ---- What is not printed yet -------------------------------------------

    // Why the function stays with the other generator, or "". Nothing is written or noted
    // before this has said "", and then nothing can be in the way.
    string Why() {
        if (sp->sf->issimd) return "a simd fn";
        for (auto &v : f.values) if (!Scalar(v.type)) return cat("a value of type ", TypeText(m, v.type));
        for (auto &s : f.storage) if (!Scalar(s.type)) return cat("storage of type ", TypeText(m, s.type));
        for (auto r : f.results) if (!Scalar(r)) return cat("a result of type ", TypeText(m, r));
        auto why = Captured(index);
        return why.empty() ? Why(f.body) : why;
    }

    string Why(const Block &b) {
        for (auto &o : b.ops) {
            switch (o.kind) {
                case OP_LOCAL: case OP_LOAD: case OP_STORE:
                case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
                case OP_AND: case OP_OR: case OP_XOR: case OP_SHL: case OP_SHR:
                case OP_NEG: case OP_INV: case OP_NOT:
                case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
                case OP_CONV: case OP_WRAP: case OP_CHECK_DIVISOR: case OP_CHECK_ASSERT:
                case OP_IF: case OP_SCOPE: case OP_BLOCK: case OP_LOOP: case OP_COUNT:
                case OP_PRODUCE: case OP_BREAK: case OP_CONTINUE: case OP_EXIT: case OP_UNREACHABLE:
                    break;
                case OP_ABORT:
                    if (!holds_alternative<Text>(o.args[0])) return "an abort with a slice";
                    break;
                case OP_RETURN:
                    if (!o.blocks.empty()) return "a return that builds";
                    break;
                case OP_CALL: {
                    auto &callee = m.functions[o.callee];
                    for (auto r : callee.results) if (!Scalar(r)) return cat("a call that gives an ", TypeText(m, r));
                    if (auto why = Captured(o.callee); !why.empty()) return why;
                    break;
                }
                default:
                    return Info(o.kind).name;
            }
            for (auto &inner : o.blocks) if (auto why = Why(inner); !why.empty()) return why;
        }
        return "";
    }

    bool Scalar(TypeId ty) const { return m.types[ty].kind == T_INT || m.types[ty].kind == T_BOOL; }

    // Both have to have found that the function captures the same variables.
    string Captured(int function) {
        auto &with = t.table[function].with;
        set<const VarDef *> here(with.begin(), with.end()), there;
        for (auto vd : cg.sinfo.at(t.table[function].spec).freevars) there.insert(vd);
        return here == there ? "" : cat("the variables that ", m.functions[function].name, " captures");
    }

    // ---- Names --------------------------------------------------------------

    vector<string> values, places;      // Each value, and each storage as what can be assigned to.

    struct Target {
        const Op *op = nullptr;
        string out, again;              // Its labels, if something goes there.
    };
    vector<Target> labels;

    string CType(TypeId ty) const { return m.types[ty].kind == T_BOOL ? "uint8_t" : string(CodeGen::IntCT(StorageOf(ty))); }

    IntStorage StorageOf(TypeId ty) const {
        auto &i = m.types[ty];
        auto n = i.bits == 8 ? 0 : i.bits == 16 ? 1 : i.bits == 32 ? 2 : 3;
        return (IntStorage)((i.sign ? IS_I8 : IS_U8) + n);
    }

    string Of(const Operand &o) const {
        auto &v = get<Val>(o);
        if (!v.Immediate()) return values[v.id];
        if (m.types[v.type].kind == T_INT && StorageOf(v.type) == IS_U64) return cat(v.bits, "ULL");
        return CodeGen::IntStr((int64_t)v.bits);
    }

    TypeId TypeOf(const Operand &o) const {
        auto &v = get<Val>(o);
        return v.Immediate() ? v.type : f.values[v.id].type;
    }

    Line LineOf(int pos) const { return pos < 0 ? sp->sf->line : t.LineOf(m.positions[pos]); }

    // ---- A function -----------------------------------------------------------

    // Its body, in CodeGen::body, without the declarations of its variables, which it gives.
    string Body() {
        auto &with = t.table[index].with;
        values.resize(f.values.size());
        places.resize(f.storage.size());
        labels.resize(f.labels.size());
        for (size_t i = 0; i < f.params.size(); i++) values[f.params[i]] = cg.LocalName(sp->params[i]);
        for (size_t i = 0; i < f.with.size(); i++) places[f.with[i]] = cat("(*", cg.LocalName(with[i]), ")");
        last.resize(f.values.size());
        deep.resize(f.values.size());
        own.resize(f.values.size());
        LastUses(f.body);
        for (size_t i = 0; i < last.size(); i++) if (last[i]) done[last[i]].push_back((int)i);
        Walk(f.body, nullptr);
        return std::move(decls);
    }

    // Not each value has a variable for itself: once it is not needed any more, another one of
    // its type can have it. So can storage, once its block has ended. A C compiler that does not
    // optimize gives each variable a place in the function's frame, and with many of them a
    // recursion does not get as deep.
    string decls;
    map<string, vector<string>> unused;         // Those that nobody has, of each C type. Storage has its own, with its names.
    string rest;                                // What gs_mod_ keeps the remainder in.
    vector<bool> own;                           // Of each value, whether its variable can be had by others.
    vector<const Op *> last;                    // Of each value, the operation of its block that needs it last,
    unordered_map<const Op *, vector<int>> done;    // and the other way round.
    vector<int> deep;                           // How many blocks are around it, of those that it can be used in.
    vector<const Op *> path;                    // The operations around the one that is looked at, and that itself.

    static string Kind(bool stored, const string &ct) { return stored ? "@" + ct : ct; }
    string Variable(const string &name, TypeId ty, bool stored) {
        auto ct = CType(ty);
        if (auto &some = unused[Kind(stored, ct)]; !some.empty()) {
            auto x = some.back();
            some.pop_back();
            return x;
        }
        auto x = cg.Unique2(cg.Sanitize(name.substr(0, name.find('#'))));
        Append(decls, "    ", ct, " ", x, ";\n");
        return x;
    }
    void Define(int v) {
        if (!values[v].empty()) return;
        values[v] = Variable(f.values[v].name, f.values[v].type, false);
        own[v] = true;
    }

    // Gives the values that are defined in the block. They can be used after it, if it is that
    // of a `scope`.
    vector<int> LastUses(const Block &b) {
        auto here = (int)path.size();
        auto defined = b.binders;
        auto Used = [&](const Val &v) { if (!v.Immediate() && last[v.id]) last[v.id] = path[deep[v.id]]; };
        for (auto v : b.binders) { last[v] = path.back(); deep[v] = here; }
        path.push_back(nullptr);
        for (auto &o : b.ops) {
            path[here] = &o;
            for (auto &a : o.args) {
                if (auto v = get_if<Val>(&a)) Used(*v);
                if (auto p = get_if<Place>(&a)) {
                    if (p->onvalue) Used({ p->base });
                    for (auto &s : p->steps) if (s.kind == S_INDEX) Used(s.index);
                }
            }
            for (auto &inner : o.blocks)
                for (auto v : LastUses(inner)) { deep[v] = here; defined.push_back(v); }
            for (auto v : o.results) { last[v] = &o; deep[v] = here; defined.push_back(v); }
            // The loop itself counts with it, after its block as well.
            if (o.kind == OP_COUNT) last[o.blocks[0].binders[0]] = &o;
        }
        path.pop_back();
        return defined;
    }

    // `around`: what a `produce` gives its value to.
    void Walk(const Block &b, const Op *around) {
        // What is only made to be given on, as in a chain of `else if`, is made in its place.
        if (auto n = b.ops.size(); n > 1 && (b.ops[n - 1].kind == OP_PRODUCE || b.ops[n - 1].kind == OP_BREAK) && !b.ops[n - 1].args.empty()) {
            auto &last = b.ops[n - 1];
            auto to = last.kind == OP_PRODUCE ? around : labels[last.label].op;
            auto v = get<Val>(last.args[0]).id;
            auto &made = b.ops[n - 2].results;
            if (!to->results.empty() && !made.empty() && made[0] == v) values[v] = values[to->results[0]];
        }
        for (auto &o : b.ops) {
            if (o.pos >= 0) cg.srcline = LineOf(o.pos);
            // No result has the variable of an operand: both can be in use at once.
            for (auto v : o.results) Define(v);
            Do(o, around);
            if (auto it = done.find(&o); it != done.end())
                for (auto v : it->second) if (own[v]) unused[CType(f.values[v].type)].push_back(values[v]);
        }
        for (auto &o : b.ops)
            if (o.kind == OP_LOCAL) {
                auto id = get<StorageRef>(o.args[0]).id;
                unused[Kind(true, CType(f.storage[id].type))].push_back(places[id]);
            }
    }

    void Inside(const Block &b, const Op *around) {
        cg.ind++;
        Walk(b, around);
        cg.ind--;
    }

    void Label(const string &name) { if (!name.empty()) cg.L(name, ":;"); }
    string Goto(string &name) {
        if (name.empty()) name = cg.Lbl();
        return cat("goto ", name, ";");
    }

    void Do(const Op &o, const Op *around) {
        auto Loc = [&] { return cg.LocArgs(LineOf(o.pos)); };
        auto Gives = [&](const string &x) { cg.L(values[o.results[0]], " = ", x, ";"); };
        auto A = [&](size_t i) { return Of(o.args[i]); };
        // One of the helpers for arithmetic. Of a signed type, it is told where it is.
        auto Helper = [&](const char *name, const string &args) {
            auto s = StorageOf(TypeOf(o.args[0]));
            Gives(cat("gs_", name, "_", CodeGen::IntSfx(s), "(", args, IsUnsigned(s) ? "" : cat(", ", Loc()), ")"));
        };
        auto Compare = [&](const char *with) { Gives(cat("(uint8_t)(", A(0), " ", with, " ", A(1), ")")); };
        auto Bits = [&](const char *with) { Gives(cat("(", CType(TypeOf(o.args[0])), ")(", A(0), " ", with, " ", A(1), ")")); };
        auto Given = [&](const Op &to) { if (!to.results.empty() && values[to.results[0]] != A(0)) cg.L(values[to.results[0]], " = ", A(0), ";"); };
        auto Named = [&] { return o.label < 0 ? nullptr : &labels[o.label]; };

        switch (o.kind) {
            case OP_LOCAL: {
                auto id = get<StorageRef>(o.args[0]).id;
                places[id] = Variable(f.storage[id].name, f.storage[id].type, true);
                break;
            }
            case OP_LOAD: Gives(places[get<Place>(o.args[0]).base]); break;
            case OP_STORE: cg.L(places[get<Place>(o.args[0]).base], " = ", A(1), ";"); break;

            case OP_ADD: Helper("add", cat(A(0), ", ", A(1))); break;
            case OP_SUB: Helper("sub", cat(A(0), ", ", A(1))); break;
            case OP_MUL: Helper("mul", cat(A(0), ", ", A(1))); break;
            case OP_NEG: Helper("neg", A(0)); break;
            case OP_DIV: case OP_MOD: Divide(o, A(0), A(1), Loc()); break;
            case OP_AND: Bits("&"); break;
            case OP_OR: Bits("|"); break;
            case OP_XOR: Bits("^"); break;
            case OP_INV: Gives(cat("(", CType(TypeOf(o.args[0])), ")(~", A(0), ")")); break;
            case OP_SHL: case OP_SHR:
                Gives(cat("gs_", Info(o.kind).name, "_", CodeGen::IntSfx(StorageOf(TypeOf(o.args[0]))), "(", A(0), ", (int64_t)(", A(1), "))"));
                break;
            case OP_NOT: Gives(cat("(uint8_t)(!", A(0), ")")); break;
            case OP_EQ: Compare("=="); break;
            case OP_NE: Compare("!="); break;
            case OP_LT: Compare("<"); break;
            case OP_LE: Compare("<="); break;
            case OP_GT: Compare(">"); break;
            case OP_GE: Compare(">="); break;
            case OP_CONV: Gives(Convert(o, A(0), Loc())); break;
            case OP_WRAP: Gives(cat("(", CType(o.type), ")(", A(0), ")")); break;

            case OP_CHECK_DIVISOR: cg.L("if (", A(0), " == 0) gs_divfail(", Loc(), ");"); break;
            case OP_CHECK_ASSERT: cg.L("if (!", A(0), ") gs_abort(GS_E_ASSERT, ", Loc(), ");"); break;

            case OP_CALL: Call(o); break;

            case OP_IF:
                cg.L("if (", A(0), ") {");
                Inside(o.blocks[0], &o);
                if (!o.blocks[1].ops.empty()) {
                    cg.L("} else {");
                    Inside(o.blocks[1], &o);
                }
                cg.L("}");
                break;
            case OP_SCOPE:
            case OP_BLOCK:
                if (auto to = Named()) *to = { &o, "", "" };
                Walk(o.blocks[0], &o);
                if (auto to = Named()) Label(to->out);
                break;
            case OP_LOOP:
            case OP_COUNT: {
                if (auto to = Named()) *to = { &o, "", "" };
                if (o.kind == OP_LOOP) {
                    cg.L("for (;;) {");
                } else {
                    Define(o.blocks[0].binders[0]);
                    auto &i = values[o.blocks[0].binders[0]];
                    cg.L("for (", i, " = ", A(0), "; ", i, " < ", A(1), "; ", i, "++) {");
                }
                Inside(o.blocks[0], &o);
                if (auto to = Named()) Label(to->again);
                cg.L("}");
                if (auto to = Named()) Label(to->out);
                break;
            }
            case OP_PRODUCE: Given(*around); break;
            case OP_BREAK: Given(*Named()->op); cg.L(Goto(Named()->out)); break;
            case OP_CONTINUE: cg.L(Goto(Named()->again)); break;

            case OP_RETURN: {
                // All of them have been computed, so nothing is read once one is stored.
                auto own = cg.curinfo->cret;
                for (size_t i = 0; i < o.args.size(); i++) if ((int)i != own) cg.L("*gs_r", i, " = ", A(i), ";");
                cg.L("return", own < 0 ? "" : " ", own < 0 ? "" : A(own), ";");
                break;
            }
            case OP_ABORT: {
                auto &s = get<Text>(o.args[0]).s;
                cg.L("gs_abort_msg((const uint8_t *)", CodeGen::CStr(s), ", ", s.size(), ", ", Loc(), ");");
                break;
            }
            case OP_EXIT: cg.L("gs_exit(", A(0), ");"); break;
            case OP_UNREACHABLE: cg.L("GS_UNREACHABLE(", Loc(), ");"); break;

            default: cg.Fail(LineOf(o.pos), cat("internal: C for ", Info(o.kind).name));
        }
    }

    // The divisor is not 0. The helpers look for that once more.
    void Divide(const Op &o, const string &a, const string &b, const string &loc) {
        auto s = StorageOf(TypeOf(o.args[0]));
        auto keeps = o.kind == OP_MOD && !IsUnsigned(s);
        if (keeps && rest.empty()) {
            rest = cg.T();
            Append(decls, "    int64_t ", rest, ";\n");
        }
        auto x = cat("gs_", Info(o.kind).name, "_", CodeGen::IntSfx(s), "(", keeps ? rest + ", " : "", a, ", ", b, ", ", loc, ")");
        cg.L(values[o.results[0]], " = ", cg.DivQ(CodeGen::IntCT(s), x, b), ";");
    }

    string Convert(const Op &o, const string &x, const string &loc) {
        auto from = StorageOf(TypeOf(o.args[0])), to = StorageOf(o.type);
        auto name = cat("\"", IntStorageName(to), "\", ", loc);
        auto [lo, hi] = IntRange(to);
        if (from == IS_U64 && to != IS_U64) return cat("(", CodeGen::IntCT(to), ")GS_RANGE_U(", x, ", ", (uint64_t)hi, "ULL, ", name, ")");
        auto [least, most] = IntRange(from);
        if (from == to || (least >= lo && most <= hi)) return cat("(", CodeGen::IntCT(to), ")(", x, ")");
        return cat("(", CodeGen::IntCT(to), ")GS_RANGE((int64_t)(", x, "), ", CodeGen::IntStr(lo), ", ", CodeGen::IntStr(hi), ", ", name, ")");
    }

    void Call(const Op &o) {
        auto to = t.table[o.callee].spec;
        auto &callee = m.functions[o.callee];
        auto &info = cg.sinfo.at(to);
        auto line = LineOf(o.pos);
        vector<string> args;
        auto n = callee.params.size();
        for (size_t i = 0; i < n; i++) args.push_back(Of(o.args[i]));
        // The captured variables, in the other generator's order.
        for (auto vd : info.freevars) {
            auto &with = t.table[o.callee].with;
            auto &place = places[get<StorageRef>(o.args[n + (find(with.begin(), with.end(), vd) - with.begin())]).id];
            args.push_back(place[0] == '(' ? place.substr(2, place.size() - 3) : cat("&", place));
        }
        string own;
        for (size_t i = 0; i < o.results.size(); i++) {
            auto &x = values[o.results[i]];
            if ((int)i == info.cret) own = x;
            else args.push_back(cat("&", x));
        }
        // With what else the callee takes, and what follows if it was left by a
        // `return … from`: then it has given nothing.
        cg.EmitSpecInvoke(to, info.cname, args, {}, line, own, false);
    }
};

// ---- Which functions ---------------------------------------------------------

// GOOSE_IR says which of the functions that can be printed are: `all` of them, as without
// it, or `none`. For finding a wrong one: `chance:SEED:PERCENT`, `range:FROM:TO` by their
// number in the program, or their names with commas between.
struct Choice {
    string how = "all";
    int seen = 0;

    Choice() { if (auto e = getenv("GOOSE_IR")) how = e; }

    bool Takes(const string &name) {
        auto nth = seen++;
        if (how == "all" || how == "none") return how == "all";
        auto Numbers = [&](size_t at) {
            char *end;
            auto a = strtoull(how.c_str() + at, &end, 10);
            return pair { a, *end == ':' ? strtoull(end + 1, nullptr, 10) : 0 };
        };
        if (how.starts_with("chance:")) {
            auto [seed, percent] = Numbers(7);
            auto h = 14695981039346656037ull ^ seed * 0x9e3779b97f4a7c15ull;
            for (auto c : name) h = (h ^ (uint8_t)c) * 1099511628211ull;
            return (h ^ h >> 32) % 100 < percent;
        }
        if (how.starts_with("range:")) {
            auto [from, to] = Numbers(6);
            return (uint64_t)nth >= from && (uint64_t)nth < to;
        }
        return cat(",", how, ",").find(cat(",", name, ",")) != string::npos;
    }
};

}  // namespace goose::hir
