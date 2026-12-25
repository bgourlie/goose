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
        for (auto &v : f.values) if (auto why = Why(v.type); !why.empty()) return cat("a value of type ", why);
        for (auto &s : f.storage) {
            // Of the caller's, only what is in it matters.
            auto grows = m.types[s.type].kind == T_GROW;
            if (grows && s.kind == L_LOCAL) return "a local array that grows";
            if (auto why = Why(grows ? m.types[s.type].sub : s.type, s.kind == L_LOCAL); !why.empty()) return cat("storage of type ", why);
        }
        for (auto r : f.results) if (auto why = Why(r); !why.empty()) return cat("a result of type ", why);
        auto why = Taken(index);
        return why.empty() ? Why(f.body) : why;
    }

    // What of a type is in the way. `whole`: there are values of it, or local storage.
    string Why(TypeId ty, bool whole = true) {
        auto kind = m.types[ty].kind;
        if (kind == T_GROW) return "an array that grows";
        // In C, a T[0] has room for one element.
        if (whole && kind == T_FIXED && (cg.IsLargeFixed(Tree(ty)) || (!m.types[ty].count && cg.FixedSize(Tree(m.types[ty].sub)) > CodeGen::NATIVE_VALUE_LIMIT)))
            return "a large array";
        return Named(ty, false) ? "" : "an array of T[>..]& and of T[>..<]&";
    }

    // T[>..] and T[>..<] are one here, and in C as well but for the names of what is made
    // of them. `inside`: ty is an element.
    bool Named(TypeId ty, bool inside) const {
        auto &i = m.types[ty];
        if (i.kind == T_BOOL || i.kind == T_INT) return true;
        if (i.kind == T_GROW && inside && t.grows.count(ty) && t.grows.at(ty).size() > 1) return false;
        return Named(i.sub, inside || i.kind == T_FIXED || i.kind == T_SLICE);
    }

    vector<int> building;       // The storage that the regions around build in.

    string Why(const Block &b) {
        for (auto &o : b.ops) {
            switch (o.kind) {
                case OP_LOCAL: case OP_LOAD: case OP_STORE: case OP_REF: case OP_LEN: case OP_SLICE: case OP_TEXT:
                case OP_BUILD_INIT: case OP_WRITE: case OP_COPY: case OP_CHECK_BOUNDS: case OP_CHECK_SLICE:
                case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
                case OP_AND: case OP_OR: case OP_XOR: case OP_SHL: case OP_SHR:
                case OP_NEG: case OP_INV: case OP_NOT:
                case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
                case OP_CONV: case OP_WRAP: case OP_CHECK_DIVISOR: case OP_CHECK_ASSERT:
                case OP_IF: case OP_SCOPE: case OP_BLOCK: case OP_LOOP: case OP_COUNT: case OP_FOR: case OP_FOR_REF:
                case OP_PRODUCE: case OP_BREAK: case OP_CONTINUE: case OP_ABORT: case OP_EXIT: case OP_UNREACHABLE:
                    break;
                case OP_RETURN:
                    if (!o.blocks.empty()) return "a return that builds";
                    break;
                case OP_CALL: {
                    auto &callee = m.functions[o.callee];
                    for (auto r : callee.results) if (m.types[r].kind == T_GROW) return "a call that gives an array that grows";
                    for (auto w : callee.with) if (callee.storage[w].kind == L_OWNED) return "a call that takes an array that grows";
                    if (auto why = Taken(o.callee); !why.empty()) return why;
                    break;
                }
                default:
                    return Info(o.kind).name;
            }
            auto builds = o.kind == OP_BUILD_INIT ? get<StorageRef>(o.args[0]).id : -1;
            // Both would write to it, although the one around may go on.
            if (find(building.begin(), building.end(), builds) != building.end()) return "an array that is built within itself";
            if (builds >= 0) building.push_back(builds);
            for (auto &inner : o.blocks) if (auto why = Why(inner); !why.empty()) return why;
            if (builds >= 0) building.pop_back();
        }
        return "";
    }

    // What of what a function is handed is in the way. Both generators have to have found that it captures the
    // same variables.
    string Taken(int function) {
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

    // ---- Types ----------------------------------------------------------------

    vector<TypeExpr *> trees;

    // A type of the tree that is this one.
    TypeExpr *Tree(TypeId ty) {
        trees.resize(m.types.size());
        if (trees[ty]) return trees[ty];
        auto &i = m.types[ty];
        auto line = sp->sf->line;
        switch (i.kind) {
            case T_BOOL:  return trees[ty] = cg.ast.booltype;
            case T_INT:   return trees[ty] = cg.ast.inttypes[StorageOf(ty)];
            case T_REF:   return trees[ty] = cg.ast.RefTo(Tree(i.sub), line);
            case T_SLICE: return trees[ty] = cg.ast.SliceOf(Tree(i.sub), line);
            case T_FIXED: return trees[ty] = cg.ast.ArrayOf(Tree(i.sub), A_FIXED, line, i.count);
            case T_GROW:  break;
        }
        auto it = t.grows.find(ty);
        return trees[ty] = cg.ast.ArrayOf(Tree(i.sub), it == t.grows.end() ? A_GROW : *it->second.begin(), line);
    }

    string CType(TypeId ty) { return cg.CT(Tree(ty)); }

    IntStorage StorageOf(TypeId ty) const {
        auto &i = m.types[ty];
        auto n = i.bits == 8 ? 0 : i.bits == 16 ? 1 : i.bits == 32 ? 2 : 3;
        return (IntStorage)((i.sign ? IS_I8 : IS_U8) + n);
    }

    // ---- Names --------------------------------------------------------------

    vector<string> values, places;      // Each value, and each storage as what can be assigned to.
    vector<string> stacks;              // Of each storage that grows.

    // What builds a T[n].
    struct Sink { int storage = -1; string at; };
    vector<Sink> sinks;

    struct Target {
        const Op *op = nullptr;
        string out, again;              // Its labels, if something goes there.
    };
    vector<Target> labels;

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

    // What is somewhere, as what can be assigned to in C. A T[>..] is a gs_rhdr there.
    struct Spot { string x; TypeId type; string stack; };

    // `stored`: something is to be put there. Through a pointer of its own then, and not that
    // in the slice. C compiler bug workaround [msvc-slice-header-copy] (test/cc_bugs/README.md).
    Spot At(const Operand &o, bool stored = false) {
        if (holds_alternative<Val>(o)) return { Of(o), TypeOf(o), "" };
        auto &p = get<Place>(o);
        auto spot = p.onvalue ? Spot { values[p.base], f.values[p.base].type, "" } : Spot { places[p.base], f.storage[p.base].type, stacks[p.base] };
        for (auto &s : p.steps) {
            if (stored && s.kind == S_INDEX && m.types[spot.type].kind == T_SLICE) {
                auto start = Temp(CType(m.types[spot.type].sub) + " *");
                cg.L(start, " = ", Start(spot), ";");
                spot = { cat(start, "[", Of(s.index), "]"), m.types[spot.type].sub, "" };
            } else {
                spot = s.kind == S_DEREF ? Behind(spot) : Element(spot, Of(s.index));
            }
        }
        return spot;
    }

    Spot Behind(const Spot &r) const {
        auto to = m.types[r.type].sub;
        if (m.types[to].kind == T_GROW) return { cat("(*", r.x, ".hdr)"), to, cat(r.x, ".stk") };
        return { cat("(*", r.x, ")"), to, "" };
    }

    Spot Element(const Spot &a, const string &i) {
        auto &[x, type, stack] = a;
        auto elem = m.types[type].sub;
        return { cat(Start(a), "[", i, "]"), elem, "" };
    }

    // A pointer to its first element. That of an empty slice can be NULL.
    string Start(const Spot &a) {
        auto &i = m.types[a.type];
        return i.kind == T_GROW ? cat("((", CType(i.sub), " *)", a.x, ".base)") : cat(a.x, i.kind == T_SLICE ? ".data" : ".e");
    }

    string LenOf(const Spot &a) const {
        auto &i = m.types[a.type];
        return i.kind == T_FIXED ? cat(i.count) : cat(a.x, ".len");
    }

    static string Address(const string &x) { return x.starts_with("(*") && x.ends_with(")") && Closes(x) ? x.substr(2, x.size() - 3) : cat("&", x); }

    // Whether what x begins with ends with it, too: `(*p)`, and not `(*p).e[(i)]`.
    static bool Closes(const string &x) {
        auto depth = 0;
        for (size_t i = 0; i < x.size(); i++) {
            depth += x[i] == '(' ? 1 : x[i] == ')' ? -1 : 0;
            if (!depth) return i + 1 == x.size();
        }
        return false;
    }

    // to = a reference to what is there.
    void Refer(const string &to, const Spot &a) {
        if (m.types[a.type].kind == T_GROW) cg.L(to, ".hdr = ", Address(a.x), "; ", to, ".stk = ", a.stack, ";");
        else cg.L(to, " = ", Address(a.x), ";");
    }

    Line LineOf(int pos) const { return pos < 0 ? sp->sf->line : t.LineOf(m.positions[pos]); }

    // ---- A function -----------------------------------------------------------

    // Its body, in CodeGen::body, without the declarations of its variables, which it gives.
    string Body() {
        auto &with = t.table[index].with;
        values.resize(f.values.size());
        places.resize(f.storage.size());
        stacks.resize(f.storage.size());
        labels.resize(f.labels.size());
        sinks.resize(f.sinks.size());
        for (size_t i = 0; i < f.with.size(); i++) {
            auto name = cg.LocalName(with[i]);
            places[f.with[i]] = f.storage[f.with[i]].kind == L_OWNED ? name : cat("(*", name, ")");
            stacks[f.with[i]] = cg.VStkOf(with[i]);
        }
        // An array that is passed by value is not among the parameters here.
        size_t nth = 0;
        for (size_t i = 0; i < sp->params.size(); i++) {
            auto p = sp->params[i];
            if (find(with.begin(), with.end(), p) != with.end()) continue;
            auto name = cg.LocalName(p);
            values[f.params[nth++]] = cg.PtrAbi(sp->argtypes[i]) ? cat("(*", name, ")") : name;
        }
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
    vector<pair<string, string>> temps;         // Those that only the current operation needs, each with its type.
    vector<bool> own;                           // Of each value, whether its variable can be had by others.
    vector<const Op *> last;                    // Of each value, the operation of its block that needs it last,
    unordered_map<const Op *, vector<int>> done;    // and the other way round.
    vector<int> deep;                           // How many blocks are around it, of those that it can be used in.
    vector<const Op *> path;                    // The operations around the one that is looked at, and that itself.

    static string Kind(bool stored, const string &ct) { return stored ? "@" + ct : ct; }
    string Variable(const string &name, const string &ct, bool stored) {
        if (auto &some = unused[Kind(stored, ct)]; !some.empty()) {
            auto x = some.back();
            some.pop_back();
            return x;
        }
        auto x = name.empty() ? cg.T() : cg.Unique2(cg.Sanitize(name.substr(0, name.find('#'))));
        Append(decls, "    ", ct, " ", x, ";\n");
        return x;
    }
    void Define(int v) {
        if (!values[v].empty()) return;
        values[v] = Variable(f.values[v].name, CType(f.values[v].type), false);
        own[v] = true;
    }
    string Temp(const string &ct) { return temps.emplace_back(ct, Variable("", ct, false)).second; }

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
            auto ntemps = temps.size();
            Do(o, around);
            for (; temps.size() > ntemps; temps.pop_back()) unused[temps.back().first].push_back(temps.back().second);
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
                places[id] = Variable(f.storage[id].name, CType(f.storage[id].type), true);
                break;
            }
            case OP_LOAD: Gives(At(o.args[0]).x); break;
            case OP_STORE: {
                auto to = At(o.args[0], true).x;
                cg.L(to, " = ", A(1), ";");
                break;
            }
            case OP_REF: Refer(values[o.results[0]], At(o.args[0])); break;
            case OP_LEN: Gives(LenOf(At(o.args[0]))); break;
            case OP_SLICE: {
                auto &x = values[o.results[0]];
                auto start = Start(At(o.args[0])), from = A(1);
                cg.L(x, ".data = ", from == "0" ? start : cat(from, " ? ", start, " + ", from, " : ", start), "; ", x, ".len = ", A(2), " - ", from, ";");
                break;
            }
            case OP_TEXT: {
                auto &x = values[o.results[0]];
                auto &s = get<Text>(o.args[0]).s;
                cg.L(x, ".data = ", cg.StrRaw(s), "; ", x, ".len = ", s.size(), ";");
                break;
            }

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
            case OP_EQ: Gives(cat("(uint8_t)", cg.EqX(Tree(TypeOf(o.args[0])), A(0), A(1)))); break;
            case OP_NE: Gives(cat("(uint8_t)!", cg.EqX(Tree(TypeOf(o.args[0])), A(0), A(1)))); break;
            case OP_LT: Compare("<"); break;
            case OP_LE: Compare("<="); break;
            case OP_GT: Compare(">"); break;
            case OP_GE: Compare(">="); break;
            case OP_CONV: Gives(Convert(o, A(0), Loc())); break;
            case OP_WRAP: Gives(cat("(", CType(o.type), ")(", A(0), ")")); break;

            case OP_CHECK_BOUNDS: cg.L("if ((uint64_t)", A(0), " >= (uint64_t)", A(1), ") gs_idxfail(", A(0), ", ", A(1), ", ", Loc(), ");"); break;
            case OP_CHECK_SLICE:
                // Of `x[n..]`, the end is the length. A C compiler warns of what is compared with itself.
                cg.L("if (", A(0), " < 0 || ", A(1), " < ", A(0), A(1) == A(2) ? "" : cat(" || ", A(1), " > ", A(2)), ") gs_abort(GS_E_SLICE, ", Loc(), ");");
                break;
            case OP_CHECK_DIVISOR: cg.L("if (", A(0), " == 0) gs_divfail(", Loc(), ");"); break;
            case OP_CHECK_ASSERT: cg.L("if (!", A(0), ") gs_abort(GS_E_ASSERT, ", Loc(), ");"); break;

            // Only of a T[n].
            case OP_BUILD_INIT: {
                auto &to = sinks[o.blocks[0].sink];
                to = { get<StorageRef>(o.args[0]).id, Temp("int64_t") };
                // C gives a T[0] an element, which is copied with it.
                if (auto &x = places[to.storage]; cg.HasUninitSlots(Tree(f.storage[to.storage].type))) cg.L("memset(&", x, ", 0, sizeof ", x, ");");
                cg.L(to.at, " = 0;");
                Walk(o.blocks[0], &o);
                break;
            }
            case OP_WRITE: {
                auto &to = sinks[get<SinkRef>(o.args[0]).id];
                cg.L(places[to.storage], ".e[", to.at, "++] = ", A(1), ";");
                break;
            }
            case OP_COPY: {
                auto &to = sinks[get<SinkRef>(o.args[0]).id];
                auto from = At(o.args[1]);
                auto elem = m.types[from.type].sub;
                cg.L("gs_memcpy(", places[to.storage], ".e + ", to.at, ", ", Start(from), ", (size_t)(", LenOf(from), " * ",
                     cg.FixedSize(Tree(elem)), "));");
                cg.L(to.at, " += ", LenOf(from), ";");
                break;
            }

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
            // The path is followed again in each iteration.
            case OP_FOR:
            case OP_FOR_REF: {
                if (auto to = Named()) *to = { &o, "", "" };
                auto &binders = o.blocks[0].binders;
                for (auto v : binders) Define(v);
                auto i = Temp("int64_t");
                cg.L("for (", i, " = 0; ", i, " < ", LenOf(At(o.args[0])), "; ", i, "++) {");
                cg.ind++;
                auto elem = Element(At(o.args[0]), i);
                if (o.kind == OP_FOR) cg.L(values[binders[0]], " = ", elem.x, ";");
                else Refer(values[binders[0]], elem);
                if (binders.size() > 1) cg.L(values[binders[1]], " = ", i, ";");
                cg.ind--;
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
                if (auto text = get_if<Text>(&o.args[0])) cg.L("gs_abort_msg((const uint8_t *)", CodeGen::CStr(text->s), ", ", text->s.size(), ", ", Loc(), ");");
                else cg.L("gs_abort_msg(", A(0), ".data, ", A(0), ".len, ", Loc(), ");");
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
        // gs_mod_ keeps the remainder in a variable.
        auto x = cat("gs_", Info(o.kind).name, "_", CodeGen::IntSfx(s), "(", o.kind == OP_MOD && !IsUnsigned(s) ? Temp("int64_t") + ", " : "", a, ", ", b, ", ", loc, ")");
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
        for (size_t i = 0; i < n; i++) {
            auto type = to->argtypes[i];
            auto x = Of(o.args[i]);
            if (cg.PtrAbi(type)) {
                // The callee may write to it.
                auto copy = Temp(cg.CT(type));
                cg.L(copy, " = ", x, ";");
                args.push_back(cat("&", copy));
            } else {
                cg.PushArg(args, type, false, x);
            }
        }
        // The captured variables, in the other generator's order.
        for (auto vd : info.freevars) {
            auto &with = t.table[o.callee].with;
            auto id = get<StorageRef>(o.args[n + (find(with.begin(), with.end(), vd) - with.begin())]).id;
            args.push_back(Address(places[id]));
            if (m.types[f.storage[id].type].kind == T_GROW) args.push_back(stacks[id]);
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
        if (how == "all") return true;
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
