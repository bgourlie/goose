// Goose IR — makes HIR of a program that the type checker has accepted. This is
// the one part of the IR that knows the syntax tree (src/ast.h), and what it
// makes does not point into it. Which HIR each construct of the language becomes
// is in ir/README.md.
//
// A node's exprtype is the type of the place that its value goes to, which can
// be wider than what the node computes. So every value is asked for with the type
// that it is wanted as, and an operation takes its own type from its operands'.
//
// Either a program is made into HIR as a whole, or given up if it uses anything not
// covered yet, with the first thing that was in the way. Or each of its functions is
// tried by itself, and what the others are is only declared. Then none has to do with a
// global, or with a function in C.
#pragma once

namespace goose::hir {

// Something that HIR, or this, has no form for yet.
struct NotCovered { string what; Line line; };

// What becomes of what an expression gives. NOTHING: it is not used, or there
// is none. VALUE: it is a value of the type. The others are for an array, which
// is built where it stays: in a local without contents, in place of what an
// array holds, behind that, or as a result of the return around it.
struct Want {
    enum Kind { NOTHING, VALUE, INIT, ASSIGN, APPEND, RESULT } kind = NOTHING;
    TypeId type = NOTYPE;
    Place place;
    int num = -1;               // The result's.
    bool late = false;          // It needs no place before the arguments of a call that gives it are there.
    // The type of the value that an operation gives for it.
    TypeId Given() const { return kind == VALUE ? type : NOTYPE; }
};

struct Translator {
    Ast &ast;
    Module m;

    Translator(Ast &_ast, bool debug) : ast(_ast) {
        m.debug = debug;
        Unique(functionnames, "main");      // For the one that the program begins with.
    }

    // The functions that main leads to, with main as the first, and those that the
    // exported ones do. Then what the program does before main, and what only that leads to.
    // What each function has to do with globals that it does not name is not said yet (uses.h).
    void Program() {
        whole = true;
        for (auto g : ast.globals) Global(g);
        for (auto &[vd, g] : globals) m.globals[g].roots = ClaimOf(vd, m.globals[g].type);
        Reach();
        size_t i = 0;
        auto Rest = [&] { for (; i < made.size(); i++) if (made[i]) Define(made[i], (int)i, true); };
        for (auto sp : entries) { Declare(sp, sp->sf->line); Rest(); }
        Before();
        Rest();
        table.resize(made.size());
        Export();
    }

    // For what prints C: the specialization that each function of the module is, and
    // the variables that it is handed as storage, in that order. HIR does not say it.
    struct Source {
        FnSpec *spec = nullptr;
        vector<VarDef *> with;
    };
    vector<Source> table;
    unordered_map<const FnSpec *, int> indices;
    map<TypeId, set<ArrayKind>> grows;      // Which of T[>..] and T[>..<] there are, of each T.
    Line LineOf(const Pos &p) const { return { p.line, sources[p.file] }; }

    // A function that the program can get to, and if it is not covered, what was in the way.
    struct Tried { FnSpec *spec; NotCovered why; };
    vector<Tried> tried;

    // Each function by itself. What a covered one calls or returns to, but is not
    // covered itself, is only declared. A program that is covered as a whole, and has no
    // globals and no functions in C, gets what Program() makes of it, but for what follows from
    // functions that are only called where that is never reached.
    void Functions() {
        tried = Translator { ast, m.debug }.Try();
        Constants();
        Reach();
        unordered_set<const FnSpec *> covered;
        for (auto &t : tried) {
            if (t.why.what.empty()) covered.insert(t.spec);
            else m.lacksfunctions = true;
        }
        auto next = tried.begin();
        for (size_t i = 0;; i++) {
            for (; i == made.size() && next != tried.end(); next++) if (covered.count(next->spec)) Declare(next->spec, next->spec->sf->line);
            if (i == made.size()) break;
            Define(made[i], (int)i, covered.count(made[i]));
        }
        for (auto sp : reached) if (!covered.count(sp)) beyond.insert(beyond.end(), calls[sp].begin(), calls[sp].end());
        Export();
        for (size_t i = 0; i < made.size(); i++) {
            auto &f = m.functions[i];
            if (!f.declared) continue;
            f.returnsfrom = returning.count(made[i]);
            set<int> to;
            for (auto t : made[i]->needs) to.insert(indices.count(t) ? indices[t] : -1);
            f.leaves = { to.begin(), to.end() };
        }
    }

private:
    vector<Tried> Try() {
        Constants();
        Reach();
        for (auto sp : reached) {
            // Of those in C, only main is missed: what calls another is not covered.
            if (!sp->body && sp->sf != ast.MainFunction()) continue;
            tried.push_back({ sp, { "", sp->sf->line } });
            try {
                Define(sp, Declare(sp, sp->sf->line), true);
            } catch (NotCovered &e) {
                tried.back().why = e;
            }
        }
        return std::move(tried);
    }

    // ---- What is there while a function is made -----------------------------

    // Where a variable is: in storage, or, if nothing can change it or refer to
    // it, a value.
    struct Home { int storage = -1; Val value; };

    // An operation that is being made and can be left with a break: a loop, a
    // block, or the block that the arms of an if or match are in, which is no
    // block of the program's.
    struct Target {
        enum Of { LOOP, BLOCK, ARMS } of;
        Want want;                  // What becomes of what a break gives.
        int label = -1;             // None until one is needed.
        bool broken = false;
    };

    // An operand of what is done to each element: an array with its length, one of
    // its elements, or a value that is the same for each.
    struct Part { Place place; Val n; bool same = false; };

    // Thrown where a block has come to its end before the source has: what
    // follows in it never runs. In() catches it.
    struct Ended {};

    FnSpec *spec = nullptr;
    Function fn;
    Block *to = nullptr;            // Where operations go.
    unordered_map<const VarDef *, Home> homes;
    deque<Target> targets;          // One stays where it is while others are put behind it.
    vector<int> temps;              // Storage for the statement that is being made.

    // What was found on a path that is followed again and stays the same: its
    // indices, and what it starts with if that is no variable.
    struct Walk { unordered_map<const Node *, Val> indices; unordered_map<const Node *, Place> starts; };
    Walk *walk = nullptr;
    map<string, int> names[4];      // How often each was given, for values, storage, sinks and labels.

    vector<FnSpec *> entries;       // Where the program begins, with main as the first.
    vector<FnSpec *> reached;       // All that it can get to from there.
    unordered_map<const FnSpec *, vector<FnSpec *>> calls;
    vector<FnSpec *> beyond;        // Those that something calls which is not in the module.
    unordered_set<const FnSpec *> foreign;      // Those that C, or a new thread, can get to.
    unordered_set<const FnSpec *> returning;    // In which, or in what it calls, there is a `return from`.
    vector<FnSpec *> made;          // By index in Module::functions.
    map<string, int> functionnames;
    unordered_map<const FnSpec *, vector<VarDef *>> captured;
    unordered_set<const VarDef *> located;      // That a function captures, or that there is a reference made to.
    unordered_set<const VarDef *> late;         // Each `let` that is declared without a value.
    unordered_map<int, int> files;  // Index in Ast::sources to that in Module::files,
    vector<int> sources;            // and back.
    vector<int> depths;             // How deeply each type is nested.
    bool whole = false;             // It is made into HIR as a whole.
    unordered_map<const VarDef *, Val> constants;
    unordered_map<const VarDef *, int> globals;     // In Module::globals.
    unordered_map<const VarDef *, NotCovered> lacking;      // Globals that the program has, and the module cannot.
    map<string, int> globalnames;
    unordered_map<const VarDef *, Root> owners;     // The storage of each variable that has any, and each class of parameters.

    enum { VALUES, STORAGE, SINKS, LABELS };

    // name, name#2, name#3, and so on. No name in the source has a #.
    static string Unique(map<string, int> &given, string_view name) {
        string s;
        for (auto c : name) s += isalnum((uint8_t)c) || c == '_' || c == '.' ? c : '_';
        auto n = ++given[s];
        return n == 1 ? s : cat(s, "#", n);
    }

    int PosOf(Line l) {
        auto [it, fresh] = files.try_emplace(l.fileidx, (int)m.files.size());
        if (fresh) {
            m.files.push_back({ ForwardSlashes(ast.sources[l.fileidx].first), ast.StdlibFile(l.fileidx) });
            sources.push_back(l.fileidx);
        }
        return m.AddPos({ it->second, l.line });
    }

    // The compiler's own mistake: HIR that the checker should have ruled out.
    [[noreturn]] void Wrong(const string &what, Line l) {
        throw CompileError { cat("internal error in the translation to HIR: ", what, ", at ",
                                 ast.sources[l.fileidx].first, ":", l.line) };
    }

    // ---- Types ----------------------------------------------------------------

    int Depth(TypeId t) {
        while (depths.size() < m.types.size()) {
            auto sub = m.types[depths.size()].sub;
            depths.push_back(sub < 0 ? 0 : depths[sub] + 1);
        }
        return depths[t];
    }
    // The same type, where another is made of it.
    TypeId Within(TypeId t, Line l) {
        if (Depth(t) >= MAXDEPTH) throw NotCovered { "types nested this deeply", l };
        return t;
    }

    TypeId TypeOf(TypeExpr *t, Line l) {
        switch (t->kind) {
            case TY_BOOL:
                return m.Bool();
            case TY_INT:
                if (t->ix) throw NotCovered { "an index type", l };
                if (t->intstorage == IS_VARINT) throw NotCovered { "a varint", l };
                return m.Int(IntBits(t->intstorage), !IsUnsigned(t->intstorage));
            case TY_FLT:     throw NotCovered { "a float", l };
            case TY_STRUCT:  throw NotCovered { "a struct", l };
            case TY_ENUM:
            case TY_VARIANT: throw NotCovered { "an enum", l };
            case TY_ARRAY: {
                // T[>..] and T[>..<] are one: what may shrink, the checker has seen to.
                auto a = t->arr;
                if (a->akind == A_VAR || a->akind == A_LIMITED) throw NotCovered { "an array of another kind", l };
                auto sub = Within(TypeOf(a->sub, l), l);
                if (a->akind == A_FIXED) return m.Fixed(sub, a->size);
                auto grow = m.Grow(sub);
                grows[grow].insert(a->akind);
                return grow;
            }
            case TY_SLICE:
                return m.Slice(Within(TypeOf(t->sub, l), l));
            case TY_REF:
                if (t->ref->lenstorage >= 0) throw NotCovered { "a relative reference", l };
                if (t->ref->optional) throw NotCovered { "an optional", l };
                return m.Ref(Within(TypeOf(t->ref->sub, l), l));
            case TY_FN: case TY_GENERIC: case TY_CONSTARG: case TY_UNRESOLVED: case TY_VOID:
                break;
        }
        Wrong("no type for a value", l);
    }

    // What an expression is wanted as, or NOTYPE if it never gives a value.
    TypeId Slot(const Node *n) {
        return n->exprtype && n->exprtype->kind != TY_VOID ? TypeOf(n->exprtype, n->line) : NOTYPE;
    }

    // What an expression gives by itself. Where it goes, that can be wanted as
    // something else: an element for a reference to one, a slice for an array, an
    // i64[>..] for a call that gives an i64[2].
    TypeId Gives(Node *n) {
        if (auto c = Is<Call>(n); c && c->fvbody) return Slot(c->fvbody);
        if (auto c = Is<Call>(n); c && !c->rettypes.empty()) return TypeOf(c->rettypes[0], n->line);
        if (auto id = Is<Ident>(n); id && id->vdef) return TypeOf(id->vdef->type, n->line);
        if (auto x = Is<goose::Index>(n)) return ElemOf(Behind(Gives(x->obj)));
        if (auto x = Is<SliceExpr>(n)) return m.Slice(ElemOf(Behind(Gives(x->obj))));
        if (auto u = Is<Unary>(n); u && u->op == T_BITAND) {
            auto t = Gives(u->child);
            return IsKind(t, T_REF) ? t : m.Ref(Within(t, n->line));
        }
        if (auto u = Is<Unary>(n); u && Builds(n)) return Behind(Gives(u->child));
        if (auto b = Is<Binary>(n); b && Builds(n)) return Behind(Gives(IsArray(b->left) ? b->left : b->right));
        auto a = Is<ArrayLit>(n);
        if (!a || !IsSlice(n)) return Slot(n);
        auto count = a->fillval ? (size_t)Is<IntLit>(a->fillcount)->val : a->elems.size();
        return m.Fixed(Within(TypeOf(n->exprtype->sub, n->line), n->line), (int64_t)count);
    }

    TypeId TypeOf(const Operand &o) { return Typing { m, fn, {} }.Of(o); }
    TypeId ElemOf(TypeId t) const { return m.types[t].sub; }
    TypeId Behind(TypeId t) const { return IsKind(t, T_REF) ? ElemOf(t) : t; }
    bool IsKind(TypeId t, TypeKind kind) const { return t >= 0 && m.types[t].kind == kind; }
    bool IsArray(TypeId t) const { return IsKind(t, T_FIXED) || IsKind(t, T_GROW); }
    static bool IsArray(const Node *n) { return n->exprtype && n->exprtype->kind == TY_ARRAY; }
    static bool IsSlice(const Node *n) { return n->exprtype && n->exprtype->kind == TY_SLICE; }

    // ---- Operations -----------------------------------------------------------

    Op Start(OpKind kind, vector<Operand> args, Line l) {
        Op o;
        o.kind = kind;
        o.id = fn.nextop++;
        o.pos = PosOf(l);
        o.args = std::move(args);
        return o;
    }

    Val NewValue(string_view name, TypeId t) {
        fn.values.push_back({ Unique(names[VALUES], name), t });
        return { (int)fn.values.size() - 1, NOTYPE, 0 };
    }

    void Do(OpKind kind, vector<Operand> args, Line l, Op::Why why = Op::ASKED) {
        to->ops.push_back(Start(kind, std::move(args), l));
        to->ops.back().why = why;
    }

    // An operation that gives a value.
    Val Give(OpKind kind, vector<Operand> args, Line l, TypeId type = NOTYPE) {
        auto o = Start(kind, std::move(args), l);
        o.type = type;
        Typing ty { m, fn, {} };
        auto t = ty.Result(o, 0);
        if (t < 0) Wrong(ty.err, l);
        auto v = NewValue("v", t);
        o.results = { v.id };
        to->ops.push_back(std::move(o));
        return v;
    }

    // An operation that ends its block.
    [[noreturn]] void End(Op o) {
        to->ops.push_back(std::move(o));
        throw Ended {};
    }
    [[noreturn]] void End(OpKind kind, vector<Operand> args, Line l) { End(Start(kind, std::move(args), l)); }

    // A block of what `fill` does.
    template<typename F> Block In(F fill, vector<int> binders = {}, int sink = -1) {
        Block b;
        b.id = fn.nextblock++;
        b.binders = std::move(binders);
        b.sink = sink;
        auto outer = exchange(to, &b);
        try {
            fill();
        } catch (Ended &) {}
        to = outer;
        return b;
    }

    // Whether the end of a block can be reached, or gives the block's value.
    static bool Goes(const Block &b) {
        return b.ops.empty() || b.ops.back().kind == OP_PRODUCE || !Info(b.ops.back().kind).Has('E');
    }

    // Puts in place an operation with blocks. `goes`: whether anything after it
    // can be reached; if so, it gives a value of the type wanted.
    Val Put(Op o, bool goes, TypeId want, Line l) {
        Val v;
        if (goes && want >= 0) {
            v = NewValue("v", want);
            o.results = { v.id };
        }
        to->ops.push_back(std::move(o));
        if (!goes) End(OP_UNREACHABLE, {}, l);
        return v;
    }

    // What a statement does, in a scope with the temporaries that this needs, if
    // it needs any. Values that it gives can be used after it.
    template<typename F> void InScope(F fill, Line l) {
        auto outer = exchange(temps, {});
        auto b = In(fill);
        auto mine = exchange(temps, std::move(outer));
        auto goes = Goes(b);
        if (mine.empty()) {
            to->ops.insert(to->ops.end(), make_move_iterator(b.ops.begin()), make_move_iterator(b.ops.end()));
            if (!goes) throw Ended {};
            return;
        }
        vector<Op> locals;
        for (auto id : mine) locals.push_back(Start(OP_LOCAL, { StorageRef { id } }, l));
        b.ops.insert(b.ops.begin(), make_move_iterator(locals.begin()), make_move_iterator(locals.end()));
        auto o = Start(OP_SCOPE, {}, l);
        o.blocks.push_back(std::move(b));
        Put(std::move(o), goes, NOTYPE, l);
    }

    // ---- Functions ------------------------------------------------------------

    string NameOf(const SFunction *sf) {
        if (sf->outer) return cat(NameOf(sf->outer), ".", sf->name);
        string s;
        for (size_t i = 0; i < sf->qname.size(); i++) {
            if (sf->qname.substr(i, 2) == "::") { s += '.'; i++; }
            else s += sf->qname[i];
        }
        return s;
    }

    // The function's index, which it has from its first mention on. Its body
    // is made later, so that a function's own can be made in one go.
    int Declare(FnSpec *sp, Line l) {
        if (auto it = indices.find(sp); it != indices.end()) return it->second;
        auto sf = sp->sf;
        auto main = sf == ast.MainFunction();
        if (sf->isextern) return External(sp, l);
        if (sp->coro || sf->iscoro) throw NotCovered { "a coroutine", l };
        // The checker lets a `return … from main` in a function of its own give one.
        if (main && !sp->rets.empty()) throw NotCovered { "a result of main", sf->line };
        if (!sp->body) Wrong(cat(sf->name, " has no body"), l);
        Function f;
        for (auto t : sp->rets) f.results.push_back(TypeOf(t, sf->line));
        for (auto p : sp->params) TypeOf(p->type, p->line);
        for (auto vd : captured[sp]) TypeOf(vd->type, vd->line);
        if (Numbers(sp)) f.symbol = sf->cname;
        f.name = main ? "main" : Unique(functionnames, NameOf(sf));
        f.pos = PosOf(sf->line);
        made.push_back(sp);
        m.functions.push_back(std::move(f));
        return indices[sp] = (int)made.size() - 1;
    }

    // One in C, of which there is nothing else to say.
    int External(FnSpec *sp, Line l) {
        auto sf = sp->sf;
        if (!whole) throw NotCovered { "an extern fn", l };
        if (!sf->dylib.empty()) throw NotCovered { "a function of a shared library", l };
        if (sf->readsalltops || sf->takesloc) throw NotCovered { "a function of the runtime that is more than C", l };
        Function f;
        for (auto t : sp->argtypes) f.values.emplace_back().type = TypeOf(t, sf->line);
        for (auto t : sp->rets) f.results.push_back(TypeOf(t, sf->line));
        for (size_t i = 0; i < f.values.size(); i++) {
            f.values[i].name = cat("p", i);
            f.params.push_back((int)i);
            if (!IsNumber(f.values[i].type)) throw NotCovered { "a C function that is given more than numbers", l };
        }
        if (f.results.size() > 1 || !all_of(f.results.begin(), f.results.end(), [&](auto t) { return IsNumber(t); })) throw NotCovered { "a C function that gives more than a number", l };
        f.resultroots.resize(f.results.size());
        f.name = Unique(functionnames, NameOf(sf));
        f.pos = PosOf(sf->line);
        f.external = f.declared = true;
        f.pure = sf->ispure;
        f.symbol = sf->cname;
        made.push_back(sp);
        m.functions.push_back(std::move(f));
        return indices[sp] = (int)made.size() - 1;
    }
    bool IsNumber(TypeId t) const { return IsKind(t, T_INT) || IsKind(t, T_BOOL); }
    // Whether it is an export that the module has all of: C calls it, and gives it numbers alone.
    bool Numbers(const FnSpec *sp) const {
        if (!whole || !sp->sf->isexport || sp->rets.size() > 1) return false;
        auto Is = [](const TypeExpr *t) { return t->kind == TY_BOOL || t->kind == TY_INT; };
        return all_of(sp->rets.begin(), sp->rets.end(), Is) && all_of(sp->params.begin(), sp->params.end(), [&](auto p) { return Is(p->type); });
    }

    void Begin(FnSpec *sp, int index) {
        spec = sp;
        fn = m.functions[index];
        targets.clear();        // Another may have been given up half way.
        temps.clear();
        homes.clear();
        for (auto &n : names) n.clear();
    }

    // `body`: with its body, and not only declared.
    void Define(FnSpec *sp, int index, bool body) {
        if (m.functions[index].external) return;
        Begin(sp, index);
        Source source { sp, {} };
        vector<pair<VarDef *, Val>> values;
        for (size_t i = 0; i < sp->params.size(); i++) {
            auto p = sp->params[i];
            auto t = TypeOf(p->type, p->line);
            auto [roots, known] = Given(i, t);
            if (IsKind(t, T_GROW)) {
                fn.with.push_back(NewStorage(p->name, t, L_OWNED));
                fn.storage.back().given = roots;
                source.with.push_back(p);
                homes[p] = { fn.with.back(), {} };
            } else {
                values.push_back({ p, NewValue(p->name, t) });
                fn.params.push_back(values.back().second.id);
                fn.values.back().roots = roots;
                fn.values.back().known = known;
            }
        }
        for (auto vd : captured[sp]) {
            fn.with.push_back(NewStorage(vd->name, TypeOf(vd->type, vd->line), L_CAPTURED));
            fn.storage.back().once = late.count(vd);
            source.with.push_back(vd);
            homes[vd] = { fn.with.back(), {} };
        }
        fn.declared = !body;
        fn.checkfree = sp->sf->checkfree;
        if (body) fn.body = In([&] {
            for (auto &[p, v] : values) Bind(p, v, p->line);
            for (auto s : sp->body->stmts) Statement(s);
            // Only one result can come from a tail.
            if (auto tail = sp->body->tail) {
                if (fn.results.size() == 1) InScope([&] { Results({ tail }, sp, sp->sf->line); }, tail->line);
                else Statement(tail);
            }
            if (!fn.results.empty()) Wrong("a function that ends without its results", sp->sf->line);
            End(OP_RETURN, {}, sp->sf->line);
        });
        Finish(index, sp->sf->line);
        table.resize(std::max(table.size(), (size_t)index + 1));
        table[index] = std::move(source);
    }

    void Finish(int index, Line l) {
        if (DepthOf(fn.body) > MAXDEPTH) throw NotCovered { "blocks nested this deeply", l };
        Claims();
        m.functions[index] = std::move(fn);
    }

    // The function that gives each global its contents, unless there is nothing for it to do.
    void Before() {
        if (ast.globals.empty()) return;
        auto index = (int)made.size();
        auto first = ast.globals.front()->line, last = ast.globals.back()->line;
        made.push_back(nullptr);
        m.functions.emplace_back();
        indices[nullptr] = index;
        Begin(nullptr, index);
        fn.pos = PosOf(first);
        fn.starts = true;
        fn.body = In([&] {
            for (auto g : ast.globals) Initialize(g);
            End(OP_RETURN, {}, last);
        });
        if (fn.body.ops[0].kind == OP_RETURN && (int)made.size() == index + 1) {
            made.pop_back();
            m.functions.pop_back();
            indices.erase(nullptr);
            return;
        }
        fn.name = Unique(functionnames, "start");
        Finish(index, first);
    }

    void Initialize(VarDecl *g) {
        auto l = g->line;
        for (size_t i = 0; i < g->defs.size(); i++) {
            auto vd = g->defs[i];
            auto init = i < g->inits.size() ? g->inits[i] : nullptr;
            auto it = globals.find(vd);
            // Of what is known already, what else it does.
            if (constants.count(vd)) { if (!Quiet(init, true)) InScope([&] { Value(init, TypeOf(vd->type, l)); }, l); }
            else if (it != globals.end() && !m.globals[it->second].constant) Variable(vd, init, l);
        }
    }

    // ---- Roots -------------------------------------------------------------------

    // Those of a parameter when the function begins. All that are in one class lead
    // into the same storage. For what holds references, the class can be a bound.
    pair<Roots, hir::Value::Known> Given(size_t i, TypeId t) {
        auto &ra = spec->roots[i];
        if (foreign.count(spec) || ra.unknown || !Leads(t) || (!ra.cls && !ra.exact)) return {};
        if (!ra.cls) return { { Root {} }, hir::Value::NOTHING };
        owners[spec->classroots[ra.cls]] = { Root::IN, -1, ra.cls, indices[spec] };
        if (IsArray(t)) return { { { ra.heldexact ? Root::IN : Root::OUTLIVES, -1, ra.cls } }, hir::Value::NOTHING };
        // The checker settles whether they are distinct only for references to a T[>..].
        auto distinct = ra.concrete && IsKind(t, T_REF) && IsKind(Behind(t), T_GROW);
        return { { { Root::IN, -1, ra.cls } }, !ra.exact ? hir::Value::NOTHING : distinct ? hir::Value::DISTINCT : hir::Value::EXACT };
    }

    // Whether it is or holds references or slices.
    bool Leads(TypeId t) const {
        while (IsArray(t)) t = m.types[t].sub;
        return IsKind(t, T_REF) || IsKind(t, T_SLICE);
    }

    // What the checker knows, or nothing if that includes a place without a name
    // in HIR, such as a temporary. What it took for possible only for want of
    // anything better may be too small to lead to: an i64, for an i64[:].
    Roots RootsOf(const goose::Roots &from, TypeId t) {
        Roots roots;
        // C can give a function anything, which the checker has not seen.
        if (from.unknown || !Leads(t) || foreign.count(spec)) return {};
        // For a reference or slice, these are the places so far, and not all.
        if (from.alts.empty()) return IsArray(t) ? Roots { Root { Root::NOWHERE } } : Roots {};
        auto to = t;
        while (IsArray(to)) to = m.types[to].sub;
        for (auto &a : from.alts) {
            Root r;
            if (!a.root && !a.exact) return {};
            if (a.root) {
                auto h = homes.find(a.root);
                auto o = owners.find(a.root);
                auto g = globals.find(a.root);
                if (g != globals.end()) r = { Root::IN, g->second, 0, Root::GLOBAL };
                else if (h != homes.end() && h->second.storage >= 0) r.storage = h->second.storage;
                else if (o != owners.end()) r = o->second;
                else return {};
                r.how = a.exact ? Root::IN : Root::OUTLIVES;
                if (auto me = indices.find(spec); me != indices.end() && r.function == me->second) r.function = -1;
                auto owner = [&] { return g != globals.end() ? m.globals[r.storage].type : (r.function < 0 ? fn : m.functions[r.function]).storage[r.storage].type; };
                if (r.how == Root::IN && !r.cls && !m.HasRoom(owner(), to)) continue;
            }
            if (find(roots.begin(), roots.end(), r) == roots.end()) roots.push_back(r);
        }
        return roots;
    }

    // Once the function is made, and so are the variables that others lead to.
    void Claims() {
        for (auto &[vd, h] : homes) {
            if (h.storage < 0 || vd->isglobal) continue;
            auto &s = fn.storage[h.storage];
            if (s.kind != L_CAPTURED) owners[vd] = { Root::IN, h.storage, 0, indices[spec] };
            s.roots = ClaimOf(vd, s.type);
        }
        if (!spec) return;
        auto &given = spec->record.retroots;
        for (size_t i = 0; i < fn.results.size(); i++) fn.resultroots.push_back(i < given.size() && given[i].set ? RootsOf(given[i].alts, fn.results[i]) : Roots {});
    }

    Roots ClaimOf(const VarDef *vd, TypeId t) {
        return !IsRefOrSlice(vd->type) ? RootsOf(vd->contents, t) : vd->refrootknown ? RootsOf(vd->ref, t) : Roots {};
    }

    // Finds the functions that the program can get to, and what each captures: the
    // variables of the functions around it that it names, and those that a function
    // which it calls does, but for its own. (FnSpec::outerreads can have more: it is
    // one set for all of a cycle.)
    void Reach() {
        unordered_map<FnSpec *, unordered_set<VarDef *>> found;
        auto To = [&](FnSpec *sp) { if (calls.try_emplace(sp).second) reached.push_back(sp); };
        auto Enter = [&](SFunction *sf) {
            if (sf->specs.empty()) return;
            entries.push_back(sf->specs[0]);
            To(sf->specs[0]);
        };
        if (auto main = ast.MainFunction()) Enter(main);
        for (auto sf : ast.functions) if (sf->isexport || sf->isthread) Enter(sf);
        // Of a builtin that takes a function, that is one of these.
        auto Called = [&](const Node *n, vector<FnSpec *> &to) {
            auto c = Is<Call>(n);
            if (!c) return;
            auto before = to.size();
            if (c->spec && c->builtin < 0) to.push_back(c->spec);
            to.insert(to.end(), c->dispatch.begin(), c->dispatch.end());
            for (auto &[_, d] : c->fmtspecs) to.push_back(d);
            for (auto i = before; i < to.size(); i++) To(to[i]);
        };
        auto Late = [&](const Node *n) {
            auto d = Is<VarDecl>(n);
            if (d && d->inits.empty()) for (auto vd : d->defs) if (!vd->isvar) late.insert(vd);
        };
        auto Referred = [&](const Node *n) {
            auto u = Is<Unary>(n);
            auto id = u && u->op == T_BITAND ? Is<Ident>(u->child) : nullptr;
            if (id && id->vdef->type->kind != TY_REF) located.insert(id->vdef);
        };
        // What makes the value of a global is in no function of the program's.
        vector<FnSpec *> before;
        ast.ForEachRootTree([&](Node *n) { Has(n, [&](const Node *c) { Called(c, before); Late(c); Referred(c); return false; }); });
        if (!whole) beyond = before;
        auto Add = [&](FnSpec *sp, VarDef *vd) {
            if (vd->isglobal || vd->ownerspec == sp || !found[sp].insert(vd).second) return false;
            captured[sp].push_back(vd);
            located.insert(vd);
            return true;
        };
        for (size_t i = 0; i < reached.size(); i++) {
            auto sp = reached[i];
            if (!sp->body) continue;
            // The checker can know of one that it has found not to be reached since.
            if (!sp->needs.empty()) returning.insert(sp);
            Has(sp->body, [&](const Node *n) {
                if (auto id = Is<Ident>(n); id && id->vdef) Add(sp, id->vdef);
                Referred(n);
                Late(n);
                auto r = Is<goose::Return>(n);
                if (r && r->targetspec && r->targetspec != sp) returning.insert(sp);
                Called(n, calls[sp]);
                return false;
            });
        }
        // Those that are called come after most of their callers, so from the back
        // this takes a round or two, unless there is a cycle.
        for (auto more = true; more;) {
            more = false;
            for (auto i = reached.size(); i--;) for (auto callee : calls[reached[i]]) {
                for (auto vd : captured[callee]) more = Add(reached[i], vd) || more;
                if (returning.count(callee)) more = returning.insert(reached[i]).second || more;
            }
        }
        vector<FnSpec *> next;
        for (auto sp : entries) if (sp->sf->isexport || sp->sf->isthread) next.push_back(sp);
        beyond.insert(beyond.end(), next.begin(), next.end());
        erase_if(next, [&](auto sp) { return Numbers(sp); });
        while (!next.empty()) {
            auto sp = next.back();
            next.pop_back();
            if (foreign.insert(sp).second) next.insert(next.end(), calls[sp].begin(), calls[sp].end());
        }
    }

    void Export() {
        for (auto sp : beyond) if (indices.count(sp)) m.functions[indices[sp]].exported = true;
        map<const FnSpec *, int> cycles;
        for (size_t i = 0; i < made.size(); i++) {
            const FnSpec *head = made[i];
            if (!head || !head->incycle) continue;
            while (head->cyclelink) head = head->cyclelink;
            m.functions[i].cycle = cycles.try_emplace(head, (int)cycles.size() + 1).first->second;
        }
    }

    static int DepthOf(const Block &b) {
        auto depth = 0;
        for (auto &o : b.ops) for (auto &inner : o.blocks) depth = max(depth, DepthOf(inner));
        return depth + 1;
    }

    // ---- Variables --------------------------------------------------------------

    int NewStorage(string_view name, TypeId t, StorageKind kind) {
        fn.storage.push_back({ Unique(names[STORAGE], name), t, kind });
        return (int)fn.storage.size() - 1;
    }

    int Local(string_view name, TypeId t, Line l) {
        auto id = NewStorage(name, t, L_LOCAL);
        Do(OP_LOCAL, { StorageRef { id } }, l);
        return id;
    }

    int Declared(VarDef *vd, TypeId t, Line l) {
        if (vd->isglobal) return HomeOf(vd, l).storage;
        if (vd->reusable) throw NotCovered { "a reusable array", l };
        auto id = Local(vd->name, t, l);
        fn.storage[id].once = late.count(vd);
        homes[vd] = { id, {} };
        return id;
    }

    int Temporary(TypeId t) {
        temps.push_back(NewStorage("tmp", t, L_LOCAL));
        return temps.back();
    }

    static Place Spot(int storage) { return { false, storage, {} }; }
    Want Init(int storage) const { return { Want::INIT, fn.storage[storage].type, Spot(storage), -1 }; }

    void Store(VarDef *vd, Val v, Line l) {
        auto id = Declared(vd, TypeOf(v), l);
        Do(vd->isglobal ? OP_STORE_INIT : OP_STORE, { Spot(id), v }, l);
    }

    // A parameter or binder. It is in storage, as every other variable is, only if
    // something can change it or refer to it, or if it has elements.
    void Bind(VarDef *vd, Val v, Line l) {
        if (vd->isvar || located.count(vd) || IsArray(TypeOf(v))) Store(vd, v, l);
        else homes[vd] = { -1, v };
    }

    const Home &HomeOf(const VarDef *vd, Line l) {
        auto it = homes.find(vd);
        if (it != homes.end()) return it->second;
        if (auto g = globals.find(vd); g != globals.end()) {
            fn.storage.push_back(m.StorageOf(g->second));
            return homes[vd] = { (int)fn.storage.size() - 1, {} };
        }
        if (auto why = lacking.find(vd); why != lacking.end()) throw NotCovered { why->second.what, l };
        // A constant that is read as a number has a place once something refers to it.
        if (auto c = constants.find(vd); whole && c != constants.end()) {
            auto of = find_if(ast.globals.begin(), ast.globals.end(), [&](VarDecl *g) { return count(g->defs.begin(), g->defs.end(), vd); });
            hir::Global it;
            it.type = c->second.type;
            it.constant = true;
            it.data = { c->second.bits };
            Add(vd, *of, std::move(it));
            return HomeOf(vd, l);
        }
        if (vd->isglobal) throw NotCovered { "a global variable", l };
        Wrong(cat(vd->name, " is not at hand"), l);
    }

    // Those that there are, whatever else the program has.
    void Constants() {
        for (auto g : ast.globals) try { Global(g); } catch (NotCovered &) { m.lacksstart = true; }
    }

    // A global that is a constant number is read as that. Any other is in the module, but
    // for one that this has no form for, if it is not used and to make it does nothing. If the
    // functions are tried one by one, there are no others, and then all depends on that.
    void Global(VarDecl *g) {
        for (size_t i = 0; i < g->defs.size(); i++) {
            auto vd = g->defs[i];
            auto init = i < g->inits.size() ? g->inits[i] : nullptr;
            // What a constant's value is computed from cannot fail, but it can be
            // the value of a block that does other things first.
            // Nor may a reference change what it is computed from, which the checker kept as `constsrc`.
            auto fixed = !vd->isvar;
            for (const VarDef *from = vd; from; from = from->constsrc) fixed &= !from->refwrite;
            auto known = fixed && vd->constknown && !vd->constflt && vd->type->kind == TY_INT && !vd->type->ix;
            auto quiet = init && Quiet(init, known);
            if (!whole && !quiet) throw NotCovered { "a global variable", g->line };
            if (init && known) constants[vd] = m.Immediate(TypeOf(vd->type, g->line), (uint64_t)vd->constval);
            else if (auto b = init ? Is<BoolLit>(init) : nullptr; fixed && b) constants[vd] = m.Immediate(m.Bool(), b->val);
            else if (whole) try {
                Global(vd, init, g);
            } catch (NotCovered &e) {
                if (!quiet) throw;
                lacking[vd] = e;
            }
        }
    }
    void Global(VarDef *vd, Node *init, VarDecl *g) {
        if (vd->reusable) throw NotCovered { "a reusable array", g->line };
        hir::Global it;
        it.type = TypeOf(vd->type, g->line);
        it.let = !vd->isvar;
        if (it.let && !vd->refwrite && vd->type->cq && IsKind(it.type, T_FIXED)) {
            it.constant = Data(init, it.type, it.data);
            if (it.constant) it.let = false;
            else it.data.clear();
        }
        Add(vd, g, std::move(it));
    }
    void Add(const VarDef *vd, const VarDecl *g, hir::Global it) {
        for (auto c : cat(g->ns, "::", vd->name)) it.name += isalnum((uint8_t)c) || c == '_' || c == ':' ? c : '_';
        if (auto n = ++globalnames[it.name]; n > 1) Append(it.name, "#", n);
        globals[vd] = (int)m.globals.size();
        m.globals.push_back(std::move(it));
    }

    // All integers that an initializer gives, if it only has some. A large one is made as the program starts.
    static constexpr size_t MAXDATA = 1 << 16;
    bool Data(Node *n, TypeId t, vector<uint64_t> &to) {
        if (!n) return false;
        if (!IsKind(t, T_FIXED)) {
            auto id = Is<Ident>(n);
            auto c = id && id->vdef ? constants.find(id->vdef) : constants.end();
            auto u = Is<Unary>(n);
            auto less = u && u->op == T_MINUS ? Is<IntLit>(u->child) : nullptr;
            auto i = less ? less : Is<IntLit>(n);
            auto b = Is<BoolLit>(n);
            if (to.size() == MAXDATA || !IsNumber(t) || (!i && !b && c == constants.end())) return false;
            to.push_back(m.Immediate(t, less ? 0 - (uint64_t)i->val : i ? (uint64_t)i->val : b ? b->val : c->second.bits).bits);
            return true;
        }
        auto count = m.types[t].count;
        auto sub = m.types[t].sub;
        if (auto s = Is<StrLit>(n)) {
            if ((int64_t)s->val.size() != count || s->val.size() > MAXDATA - to.size()) return false;
            for (auto c : s->val) to.push_back(m.Immediate(sub, (uint8_t)c).bits);
            return true;
        }
        auto a = Is<ArrayLit>(n);
        if (!a || a->capexpr || (!a->fillval && (int64_t)a->elems.size() != count)) return false;
        // What fills it is computed once, also for no element.
        vector<uint64_t> each;
        if (a->fillval && !Data(a->fillval, sub, each)) return false;
        for (int64_t i = 0; i < count; i++) {
            if (!a->fillval) { if (!Data(a->elems[i], sub, to)) return false; continue; }
            if (each.size() > MAXDATA - to.size()) return false;
            to.insert(to.end(), each.begin(), each.end());
        }
        return true;
    }

    // Whether an initializer neither does anything nor can fail. `known`: that
    // its value is known, so that what it computes does not fail.
    static bool Quiet(const Node *n, bool known = false) {
        // There may be no room for [..n] or [v; n].
        auto a = Is<ArrayLit>(n);
        auto literal = Is<IntLit>(n) || Is<FltLit>(n) || Is<BoolLit>(n) || Is<StrLit>(n) || (a && !a->capexpr && !a->fillval) || Is<StructLit>(n);
        auto computed = Is<Ident>(n) || Is<Unary>(n) || Is<Binary>(n) || Is<AsCast>(n);
        if (!literal && !(known && computed)) return false;
        auto quiet = true;
        n->Children([&](Node *c) { quiet = quiet && Quiet(c, known); });
        return quiet;
    }

    // ---- Values ------------------------------------------------------------------

    // A block that was passed to this function runs where it is called, as one that
    // is written there.
    static bool IsConstruct(const Node *n) {
        auto c = Is<Call>(n);
        return (c && c->fvbody) || Is<goose::Block>(n) || Is<IfExpr>(n) || Is<MatchExpr>(n) || Is<EarlyBlock>(n) || Is<LoopExpr>(n);
    }

    // The value of an expression, as the type wanted. If that is NOTYPE, there is
    // none: what the expression does ends the block.
    Val Value(Node *n, TypeId want) {
        auto l = n->line;
        Val v;
        auto t = Gives(n);
        if (want < 0) {
            if (IsConstruct(n)) return Construct(n, {});
            Own(n);
            Wrong("a value that nothing wants", l);
        } else if (IsKind(want, T_REF) && t >= 0 && !IsKind(t, T_REF)) {
            v = Give(OP_REF, { At(n) }, l);
        } else if (IsKind(want, T_SLICE) && IsArray(Behind(t))) {
            v = View(At(n), l);
        } else if (IsConstruct(n)) {
            v = Construct(n, { Want::VALUE, want, {}, -1 });
        } else {
            v = Builds(n) ? Give(OP_LOAD, { Spot(Kept(n)) }, l) : Own(n);
        }
        return Fit(v, want, l);
    }

    // The checker's implicit conversions, which lose nothing.
    Val Fit(Val v, TypeId want, Line l) {
        auto have = TypeOf(v);
        if (want < 0 || have == want) return v;
        if (IsKind(want, T_SLICE) && IsKind(have, T_REF) && IsArray(Behind(have))) return View(Through(v), l);
        if (IsKind(have, T_REF)) return Fit(Give(OP_LOAD, { Through(v) }, l), want, l);
        if (!IsKind(have, T_INT) || !IsKind(want, T_INT)) Wrong(cat("a ", TypeText(m, have), " where a ", TypeText(m, want), " is wanted"), l);
        if (v.Immediate()) return m.Immediate(want, v.bits);
        return Give(OP_CONV, { v }, l, want);
    }

    // The value of an expression that is no construct and no array that it builds,
    // as the type that it computes.
    Val Own(Node *n) {
        switch (n->nkind) {
            case NK_IntLit:
                return m.Immediate(TypeOf(n->exprtype, n->line), (uint64_t)Is<IntLit>(n)->val);
            case NK_BoolLit:
                return m.Immediate(m.Bool(), Is<BoolLit>(n)->val);
            case NK_Ident:
                return Read(Is<Ident>(n));
            case NK_Unary:
                return UnaryOf(Is<Unary>(n));
            case NK_Binary:
                return BinaryOf(Is<Binary>(n));
            case NK_AsCast:
                return Cast(Is<AsCast>(n));
            case NK_Call: {
                // Of several results, the first is the value.
                auto vs = CallOf(Is<Call>(n));
                if (vs.empty()) Wrong("a call that gives no value", n->line);
                return vs[0];
            }
            case NK_Index:
                return Give(OP_LOAD, { Itself(n) }, n->line);
            case NK_Dot: {
                auto x = Is<Dot>(n);
                if (x->member != B_LEN) throw NotCovered { x->member >= 0 ? "an array of another kind" : "a struct", n->line };
                return Whole(Array(x->obj), n->line).n;
            }
            case NK_SliceExpr:
                return Cut(Is<SliceExpr>(n));
            case NK_StrLit:
                return Give(OP_TEXT, { Text { Is<StrLit>(n)->val } }, n->line);
            // They can stand for a value only where they never come to an end.
            case NK_Return: case NK_Break: case NK_Continue: case NK_While: case NK_ForLoop:
                Statement(n);
                Wrong("a statement that goes on, where a value is wanted", n->line);
            case NK_FltLit:    throw NotCovered { "a float", n->line };
            case NK_StructLit: throw NotCovered { "a struct", n->line };
            case NK_NullLit:   throw NotCovered { "an optional", n->line };
            case NK_SelfRef:   throw NotCovered { "a relative reference", n->line };
            case NK_Yield:     throw NotCovered { "a coroutine", n->line };
            case NK_RangeExpr: case NK_ConstFor: case NK_ConstIf:
            case NK_ConstQuery: case NK_ConstAssert: case NK_Defer: case NK_FunVal: case NK_VarDecl:
            case NK_Assign: case NK_IncDec: case NK_InlineBlock: case NK_FnDecl: case NK_StructDecl:
            case NK_EnumDecl: case NK_AliasDecl:
            case NK_Block: case NK_IfExpr: case NK_MatchExpr: case NK_EarlyBlock: case NK_LoopExpr:
            case NK_ArrayLit:
                break;
        }
        Wrong("a statement where a value is wanted", n->line);
    }

    Val Read(Ident *id) {
        if (id->genericint) return m.Immediate(TypeOf(id->exprtype, id->line), (uint64_t)*id->genericint);
        if (!id->vdef) throw NotCovered { "a function value", id->line };
        // It can be of another type here than where it is declared, as a literal
        // can, and then has the bits that it has in that type.
        if (auto it = constants.find(id->vdef); it != constants.end()) return Fit(it->second, Slot(id), id->line);
        auto &home = HomeOf(id->vdef, id->line);
        if (home.storage < 0) return home.value;
        return Give(OP_LOAD, { Spot(home.storage) }, id->line);
    }

    Val UnaryOf(Unary *u) {
        // A reference to what is a reference already is that.
        if (u->op == T_BITAND) return Value(u->child, Gives(u));
        auto v = Value(u->child, Slot(u->child));
        switch (u->op) {
            case T_NOT:    return Give(OP_NOT, { v }, u->line);
            case T_BITNOT: return Give(OP_INV, { v }, u->line);
            case T_MINUS:
                break;
            default:
                Wrong("an unknown operator", u->line);
        }
        // The operand of an unsigned type is the constant 2^63, which has the bits
        // of the smallest i64. Other constants are negated here, but for the
        // smallest of a type, where that overflows.
        auto t = TypeOf(v);
        auto &ty = m.types[t];
        if (!ty.sign) return Give(OP_WRAP, { v }, u->line, m.I64());
        if (v.Immediate() && v != m.Immediate(t, 1ull << (ty.bits - 1))) return m.Immediate(t, 0 - v.bits);
        return Give(OP_NEG, { v }, u->line);
    }

    static OpKind OpOf(TType t) {
        switch (t) {
            case T_PLUS:   case T_PLUSEQ:  case T_INC: return OP_ADD;
            case T_MINUS:  case T_MINUSEQ: case T_DEC: return OP_SUB;
            case T_MUL:    case T_MULEQ:   return OP_MUL;
            case T_DIV:    case T_DIVEQ:   return OP_DIV;
            case T_MOD:    case T_MODEQ:   return OP_MOD;
            case T_BITAND: case T_ANDEQ:   return OP_AND;
            case T_BITOR:  case T_OREQ:    return OP_OR;
            case T_XOR:    case T_XOREQ:   return OP_XOR;
            case T_SHL:    case T_SHLEQ:   return OP_SHL;
            case T_SHR:    case T_SHREQ:   return OP_SHR;
            case T_EQ:     return OP_EQ;
            case T_NEQ:    return OP_NE;
            case T_LT:     return OP_LT;
            case T_LTEQ:   return OP_LE;
            case T_GT:     return OP_GT;
            case T_GTEQ:   return OP_GE;
            default:       return OP_COUNT_;
        }
    }

    // The right operand: of the left one's type, but for a shift's count.
    Val Right(OpKind op, Node *n, TypeId left) {
        return Value(n, op == OP_SHL || op == OP_SHR ? Slot(n) : left);
    }

    Val Compute(OpKind op, Val a, Val b, Line l) {
        if (op == OP_DIV || op == OP_MOD) Do(OP_CHECK_DIVISOR, { b }, l);
        return Give(op, { a, b }, l);
    }

    Val BinaryOf(Binary *b) {
        if (b->op == T_ANDAND || b->op == T_OROR) {
            // What an operand needs for itself ends with it, and not with the statement.
            auto Operand = [&](Node *n) {
                Val v;
                InScope([&] { v = Value(n, m.Bool()); }, n->line);
                return v;
            };
            auto left = Operand(b->left);
            auto Right = [&] { return Operand(b->right); };
            return b->op == T_ANDAND ? And(left, Right, b->line) : Or(left, Right, b->line);
        }
        auto op = OpOf(b->op);
        if (b->op == T_DOTEQ || b->op == T_DOTNEQ) {
            auto left = Value(b->left, Gives(b->left)), right = Value(b->right, Gives(b->right));
            return Give(b->op == T_DOTEQ ? OP_EQ : OP_NE, { left, right }, b->line);
        }
        if (IsArray(b->left) || IsSlice(b->left)) {
            auto x = PartOf(b->left, b->right);
            auto same = Equal(x, PartOf(b->right), b->line);
            return op == OP_EQ ? same : Give(OP_NOT, { same }, b->line);
        }
        auto t = Slot(b->left);
        auto left = Value(b->left, t);
        auto right = Right(op, b->right, t);
        return Compute(op, left, right, b->line);
    }

    template<typename F> Val And(Val a, F b, Line l) {
        return Either(a, b, [&] { return m.Immediate(m.Bool(), 0); }, l);
    }
    template<typename F> Val Or(Val a, F b, Line l) {
        return Either(a, [&] { return m.Immediate(m.Bool(), 1); }, b, l);
    }
    template<typename F, typename G> Val Either(Val c, F yes, G no, Line l) {
        auto o = Start(OP_IF, { c }, l);
        auto Side = [&](auto side) {
            o.blocks.push_back(In([&] {
                Val v;
                InScope([&] { v = side(); }, l);
                End(OP_PRODUCE, { v }, l);
            }));
        };
        Side(yes);
        Side(no);
        return Put(std::move(o), true, m.Bool(), l);
    }

    Val Cast(AsCast *c) {
        auto want = TypeOf(c->totype, c->line);
        auto v = Value(c->child, Slot(c->child));
        if (TypeOf(v) == want) return v;
        return Give(c->unchecked ? OP_WRAP : OP_CONV, { v }, c->line, want);
    }

    // ---- Calls --------------------------------------------------------------------

    // Gives the results that are values. Those that are arrays that grow go into
    // the sinks, then to where they are wanted. What is left is not used, and so
    // goes to temporaries. `unused`: so are all the others. `rest`: these are wanted, too,
    // but only once the arguments are there.
    vector<Val> CallOf(Call *c, vector<int> sinks = {}, vector<Want> wants = {}, bool unused = false, vector<Want> rest = {}) {
        if (c->lowered) throw NotCovered { "a coroutine", c->line };
        if (!c->dispatch.empty()) throw NotCovered { "an enum", c->line };
        if (c->builtin >= 0) return Builtin(c, unused);
        if (!c->spec) Wrong("a call of nothing", c->line);
        auto callee = Declare(c->spec, c->line);
        for (auto t : c->spec->needs) Leaves(t, c->line);
        // What never returns can stand for a value of any type. If that is another one, it builds its own.
        if (!c->spec->record.mayreturn) {
            vector<TypeId> wanted, given;
            for (auto s : sinks) wanted.push_back(fn.sinks[s].type);
            for (auto &w : wants) wanted.push_back(ElemOf(w.type));
            for (auto &w : rest) wanted.push_back(ElemOf(w.type));
            for (auto t : m.functions[callee].results) if (IsKind(t, T_GROW)) given.push_back(ElemOf(t));
            if (wanted != given) { sinks.clear(); wants.clear(); rest.clear(); }
        }
        auto n = sinks.size() + wants.size() + rest.size();
        for (auto t : m.functions[callee].results)
            if (IsKind(t, T_GROW) && !(n && n--)) rest.push_back(Init(Temporary(t)));
        vector<Val> vs;
        Regions(wants, 0, sinks, [&] { vs = CallInto(c, callee, sinks, rest); }, c->line);
        return vs;
    }

    // Puts each result of a call where it is wanted. Those that are wanted as
    // values are given.
    vector<Val> Several(Call *c, const vector<Want> &wants, Line l) {
        vector<Want> grow;
        for (size_t i = 0; i < wants.size(); i++) if (IsKind(TypeOf(c->rettypes[i], l), T_GROW)) grow.push_back(wants[i]);
        auto vs = CallOf(c, {}, grow);
        auto v = vs.begin();
        vector<Val> values;
        for (size_t i = 0; i < wants.size(); i++) {
            if (IsKind(TypeOf(c->rettypes[i], l), T_GROW)) continue;
            if (wants[i].kind == Want::VALUE) { values.push_back(Fit(*v++, wants[i].type, l)); continue; }
            // An array of a fixed size or a slice, for one that grows.
            auto from = *v++;
            auto a = IsKind(TypeOf(from), T_FIXED) ? Operand { Spot(Aside(from, l)) } : Operand { Fit(from, m.Slice(ElemOf(wants[i].type)), l) };
            Region(wants[i], [&](int sink) { Do(OP_COPY, { SinkRef { sink }, a }, l); }, l);
        }
        return values;
    }

    // `rest`: where the last ones of its results go. They need no place before the arguments
    // are there.
    vector<Val> CallInto(Call *c, int callee, vector<int> &sinks, const vector<Want> &rest) {
        auto sp = c->spec;
        auto nodes = c->ValueArgNodes();
        if (nodes.size() != sp->params.size()) Wrong("a call with other arguments than the function has", c->line);
        vector<Operand> args, with;
        for (size_t i = 0; i < nodes.size(); i++) {
            auto t = TypeOf(sp->params[i]->type, nodes[i]->line);
            if (IsKind(t, T_GROW)) {
                auto id = Temporary(t);
                Into(nodes[i], Init(id));
                with.push_back(StorageRef { id });
            } else {
                args.push_back(Value(nodes[i], t));
            }
        }
        for (auto vd : captured[sp]) {
            auto id = HomeOf(vd, c->line).storage;
            if (id < 0) Wrong(cat("no place for ", vd->name, ", which is a value"), c->line);
            with.push_back(StorageRef { id });
        }
        args.insert(args.end(), with.begin(), with.end());
        vector<Val> vs;
        Regions(rest, 0, sinks, [&] {
            for (auto s : sinks) args.push_back(SinkRef { s });
            auto o = Start(OP_CALL, std::move(args), c->line);
            o.callee = callee;
            for (auto t : m.functions[callee].results) if (!IsKind(t, T_GROW)) vs.push_back(NewValue("v", t));
            for (auto &v : vs) o.results.push_back(v.id);
            to->ops.push_back(std::move(o));
            if (!sp->record.mayreturn) End(OP_UNREACHABLE, {}, c->line);
        }, c->line);
        return vs;
    }

    vector<Val> Builtin(Call *c, bool unused) {
        auto args = c->ArgNodes();
        auto l = c->line;
        switch (c->builtin) {
            case B_PRINT:
                Print(c, args);
                return {};
            case B_ASSERT:
                Do(OP_CHECK_ASSERT, { Value(args[0], m.Bool()) }, c->line);
                return {};
            case B_ABORT:
                if (auto s = Is<StrLit>(args[0])) End(OP_ABORT, { Text { s->val } }, l);
                End(OP_ABORT, { Value(args[0], m.Slice(m.Int(8, false))) }, l);
            case B_EXIT: {
                // Any integer will do, of which the system takes the lowest bits.
                auto v = Value(args[0], Slot(args[0]));
                if (TypeOf(v) != m.I64()) v = Give(OP_WRAP, { v }, c->line, m.I64());
                End(OP_EXIT, { v }, c->line);
            }
            case B_LINE:
                return { m.Immediate(m.I64(), c->line.line) };
            case B_DEFAULT:
                return { Default(TypeOf(c->rettypes[0], l), l) };
            case B_COPY:
                return { Value(args[0], TypeOf(c->rettypes[0], l)) };
            case B_PUSH: {
                auto p = At(args[0]);
                auto v = Value(args[1], ElemOf(TypeOf(p)));
                if (!unused && !IsKind(TypeOf(v), T_REF)) return { Give(OP_PUSH, { p, v }, l) };
                Do(OP_PUSH, { p, v }, l);
                return unused ? vector<Val> {} : vector<Val> { v };
            }
            case B_POP: {
                auto p = At(args[0]);
                Do(OP_CHECK_POP, { Give(OP_LEN, { p }, l) }, l);
                if (!unused) return { Give(OP_POP, { p }, l) };
                Do(OP_POP, { p }, l);
                return {};
            }
            case B_POP_N: {
                auto p = At(args[0]);
                auto k = IndexOf(args[1]);
                auto n = Give(OP_LEN, { p }, l);
                Do(OP_CHECK_POP_N, { k, n }, l);
                Do(OP_TRUNCATE, { p, Give(OP_SUB, { n, k }, l) }, l);
                return {};
            }
            case B_CLEAR:
                Do(OP_TRUNCATE, { At(args[0]), m.Immediate(m.I64(), 0) }, l);
                return {};
            case B_RESIZE:
                Resize(args, l);
                return {};
            case B_APPEND: {
                auto p = At(args[0]);
                Into(args[1], { Want::APPEND, TypeOf(p), p, -1 });
                return {};
            }
            default:
                throw NotCovered { cat(builtindefs[c->builtin].name, "()"), c->line };
        }
    }

    void Print(Call *c, const vector<Node *> &args) {
        if (!c->fmtspecs.empty()) throw NotCovered { "a format function", c->line };
        auto o = Start(OP_PRINT, {}, c->line);
        fn.sinks.push_back({ Unique(names[SINKS], "l"), NOTYPE });
        auto sink = (int)fn.sinks.size() - 1;
        o.blocks.push_back(In([&] {
            for (auto a : args) {
                Operand what;
                if (auto s = Is<StrLit>(a)) what = Text { s->val };
                else if (IsArray(a)) what = At(a);
                else what = Value(a, Slot(a));
                Do(OP_RENDER, { SinkRef { sink }, what }, a->line);
            }
        }, {}, sink));
        auto goes = Goes(o.blocks[0]);
        Put(std::move(o), goes, NOTYPE, c->line);
    }

    // ---- Where arrays are ------------------------------------------------------------

    static bool IsPath(const Node *n) { return Is<goose::Index>(n) || Is<Ident>(n); }

    // Where what an expression means is: the place that it names, or a temporary
    // with what it gives. A reference that is there is followed.
    Place At(Node *n) {
        if (auto u = Is<Unary>(n); u && u->op == T_BITAND) return At(u->child);
        auto t = Gives(n);
        return IsKind(t, T_REF) ? Through(Value(n, t)) : Itself(n);
    }

    // The same, but if a reference is there, where that is.
    Place Itself(Node *n) {
        if (auto x = Is<goose::Index>(n)) {
            auto a = Whole(Array(x->obj), x->line);
            auto i = walk && walk->indices.count(x) ? walk->indices[x] : IndexOf(x->idx);
            if (walk) walk->indices[x] = i;
            Do(OP_CHECK_BOUNDS, { i, a.n }, x->line);
            return Step(a, i);
        }
        auto id = Is<Ident>(n);
        if (!id) return Spot(Kept(n));
        auto &home = HomeOf(id->vdef, n->line);
        if (home.storage < 0) Wrong(cat("no place for ", id->name, ", which is a value"), n->line);
        return Spot(home.storage);
    }

    // The same, for what has elements. A slice is no place that has any: it is
    // loaded, and the elements are in the value.
    Place Array(Node *n) {
        auto starts = walk && !IsPath(Bare(n));
        if (starts && walk->starts.count(n)) return walk->starts[n];
        auto t = Behind(Gives(n));
        auto p = IsKind(t, T_SLICE) ? Place { true, Value(n, t).id, {} } : At(n);
        if (starts) walk->starts[n] = p;
        return p;
    }

    static Place Through(Val ref) { return { true, ref.id, { { S_DEREF, {}, {} } } }; }

    // An array as an operand, which is a place, or a value if it is a slice.
    static Operand Of(const Place &p) { return p.steps.empty() && p.onvalue ? Operand { Val { p.base, NOTYPE, 0 } } : Operand { p }; }

    // The array at a place, with the length that it has now.
    Part Whole(Place p, Line l) {
        auto &t = m.types[TypeOf(p)];
        auto n = t.kind == T_FIXED ? m.Immediate(m.I64(), (uint64_t)t.count) : Give(OP_LEN, { Of(p) }, l);
        return { std::move(p), n };
    }

    // x[lo..hi], where either can be left out or count from the end.
    Val Cut(SliceExpr *x) {
        auto l = x->line;
        auto a = Whole(Array(x->obj), l);
        auto Bound = [&](Node *n, bool fromend, Val otherwise) {
            if (!n) return otherwise;
            auto v = IndexOf(n);
            if (!fromend) return v;
            auto u64 = m.Int(64, false);
            auto end = Give(OP_WRAP, { a.n }, l, u64), back = Give(OP_WRAP, { v }, l, u64);
            return Give(OP_WRAP, { Give(OP_SUB, { end, back }, l) }, l, m.I64());
        };
        auto lo = Bound(x->lo, x->lo_from_end, m.Immediate(m.I64(), 0));
        auto hi = Bound(x->hi, x->hi_from_end, a.n);
        if (x->lo || x->hi) Do(OP_CHECK_SLICE, { lo, hi, a.n }, l);
        return Give(OP_SLICE, { Of(a.place), lo, hi, a.n }, l);
    }

    // All of an array.
    Val View(Place p, Line l) {
        auto a = Whole(std::move(p), l);
        return Give(OP_SLICE, { a.place, m.Immediate(m.I64(), 0), a.n, a.n }, l);
    }

    static Place Step(const Part &a, Val i) {
        auto p = a.place;
        p.steps.push_back({ S_INDEX, i, a.n });
        return p;
    }

    // An index, bound or count, as the i64 that its check takes. What is too large
    // for that becomes negative.
    Val IndexOf(Node *n) {
        auto v = Value(n, Slot(n));
        if (TypeOf(v) == m.I64()) return v;
        return v.Immediate() ? m.Immediate(m.I64(), v.bits) : Give(OP_WRAP, { v }, n->line, m.I64());
    }

    // What an expression gives, in a temporary.
    int Kept(Node *n) {
        auto t = Gives(n);
        if (IsKind(t, T_GROW) || Builds(n)) {
            auto id = Temporary(t);
            auto want = Init(id);
            want.late = true;
            Into(n, want);
            return id;
        }
        return Aside(Value(n, t), n->line);
    }
    int Aside(Val v, Line l) {
        auto id = Temporary(TypeOf(v));
        Do(OP_STORE, { Spot(id), v }, l);
        return id;
    }

    // ---- Building arrays ---------------------------------------------------------------

    // Whether an expression gives an array that it makes element by element.
    static bool Builds(const Node *n) {
        if (Is<ArrayLit>(n) || (Is<StrLit>(n) && !IsSlice(n))) return true;
        if (auto c = Is<Call>(n)) return c->builtin == B_DEFAULT && c->rettypes[0]->kind == TY_ARRAY;
        if (auto u = Is<Unary>(n)) return u->op == T_MINUS && IsArray(u->child);
        auto b = Is<Binary>(n);
        return b && (IsArray(b) || IsSlice(b)) && (IsArray(b->left) || IsArray(b->right));
    }

    // The operands of an operation on arrays, or nothing if it is not one.
    vector<Part> Operands(Node *n) {
        if (!Builds(n)) return {};
        if (auto u = Is<Unary>(n)) return { PartOf(u->child) };
        auto b = Is<Binary>(n);
        if (!b) return {};
        auto x = PartOf(b->left, b->right);
        return { x, PartOf(b->right) };
    }

    // Builds the array that an expression gives, where it is wanted. A construct
    // hands that on to whatever gives it its value.
    void Into(Node *n, const Want &want) {
        auto l = n->line;
        auto append = want.kind == Want::APPEND;
        if (IsConstruct(n) && !IsArray(Gives(n))) {
            // It gives a view of an array that is there.
            auto a = Array(n);
            Region(want, [&](int sink) { Do(OP_COPY, { SinkRef { sink }, Of(a) }, l); }, l);
        } else if (auto c = Is<Call>(n); want.late && c && c->builtin < 0 && !IsConstruct(n) && IsKind(Gives(n), T_GROW)) {
            CallOf(c, {}, {}, false, { want });
        } else if (!IsConstruct(n)) {
            // What an operation is done on comes first, so that a long sum is not nested.
            auto parts = Operands(n);
            Region(want, [&](int sink) { Elements(n, sink, append, parts); }, l);
        } else if (append || (want.kind == Want::RESULT && Has(n, [](const Node *c) { return Is<goose::Return>(c) && Breaks(c); }))) {
            // What is appended to can change until the construct has been left, in
            // a function that it calls or a defer. And the exit that gives a result
            // can be in a return that has one of its own. (An exit found here may
            // give something else, and then this is a copy more than it takes.)
            // An i64[2] stays one: a T[>..] has a data stack, which no function
            // may hold when it calls itself.
            auto id = Temporary(Gives(n));
            Construct(n, Init(id));
            Region(want, [&](int sink) { Do(OP_COPY, { SinkRef { sink }, Spot(id) }, l, Op::UNASKED); }, l);
        } else {
            Construct(n, want);
        }
    }

    // Whether an expression, or any in it, is such a one.
    template<typename F> static bool Has(const Node *n, F is) {
        auto has = is(n);
        RunChildren(const_cast<Node *>(n), [&](Node *c) { has = has || Has(c, is); });
        return has;
    }
    // Whether there is a break with a value in it.
    static bool Breaks(const Node *n) {
        return Has(n, [](const Node *c) { return Is<Break>(c) && Is<Break>(c)->val; });
    }

    // The operation that builds what is wanted.
    template<typename F> void Region(const Want &want, F fill, Line l) {
        auto result = want.kind == Want::RESULT;
        auto o = Start(result ? OP_BUILD_RESULT : want.kind == Want::INIT ? OP_BUILD_INIT :
                       want.kind == Want::ASSIGN ? OP_BUILD_ASSIGN : OP_BUILD_APPEND, {}, l);
        if (result) o.num = want.num;
        else if (want.kind == Want::INIT) o.args = { StorageRef { want.place.base } };
        else o.args = { want.place };
        fn.sinks.push_back({ Unique(names[SINKS], result ? "r" : want.place.onvalue ? "a" : fn.storage[want.place.base].name), ElemOf(want.type) });
        auto sink = (int)fn.sinks.size() - 1;
        o.blocks.push_back(In([&] { fill(sink); }, {}, sink));
        auto goes = Goes(o.blocks[0]);
        Put(std::move(o), goes, NOTYPE, l);
    }

    // One in the other, from the i-th on.
    template<typename F> void Regions(const vector<Want> &wants, size_t i, vector<int> &sinks, F fill, Line l) {
        if (i == wants.size()) return fill();
        Region(wants[i], [&](int sink) {
            sinks.push_back(sink);
            Regions(wants, i + 1, sinks, fill, l);
        }, l);
    }

    void Write(int sink, Val v, Line l) { Do(OP_WRITE, { SinkRef { sink }, v }, l); }

    // `apart`: the elements of a literal are all evaluated before the first is
    // written, since they can change the array that they are appended to.
    void Elements(Node *n, int sink, bool apart, const vector<Part> &parts) {
        auto l = n->line;
        auto elem = fn.sinks[sink].type;
        auto call = Is<Call>(n);
        if (auto a = Is<ArrayLit>(n)) {
            if (a->capexpr) throw NotCovered { "an array of another kind", l };
            if (a->fillval) return Fill(sink, Value(a->fillval, elem), m.Immediate(m.I64(), 0), IndexOf(a->fillcount), l);
            vector<Val> kept;
            for (auto e : a->elems) {
                auto v = Value(e, elem);
                if (apart) kept.push_back(v);
                else Write(sink, v, e->line);
            }
            for (auto v : kept) Write(sink, v, l);
        } else if (auto s = Is<StrLit>(n)) {
            Do(OP_COPY, { SinkRef { sink }, Give(OP_TEXT, { Text { s->val } }, l) }, l);
        } else if (call && call->builtin == B_COPY) {
            Do(OP_COPY, { SinkRef { sink }, Of(Array(call->ArgNodes()[0])) }, l);
        } else if (call && call->builtin == B_DEFAULT && IsArray(Gives(n))) {
            Defaults(sink, Gives(n), l);
        } else if (call && IsKind(Gives(n), T_GROW)) {
            CallOf(call, { sink });
        } else if (!parts.empty()) {
            Elementwise(sink, parts.size() == 1 ? OP_NEG : OpOf(Is<Binary>(n)->op), parts, l);
        } else if (!IsKind(Gives(n), T_GROW) || IsPath(n)) {
            Do(OP_COPY, { SinkRef { sink }, Of(Array(n)) }, l);
        } else {
            Own(n);
            Wrong("an array that nothing gives", l);
        }
    }

    // Does something for every index from lo up to hi.
    template<typename F> void Count(Val lo, Val hi, F fill, Line l) {
        auto o = Start(OP_COUNT, { lo, hi }, l);
        auto i = NewValue("i", m.I64());
        o.blocks.push_back(In([&] { fill(i); }, { i.id }));
        to->ops.push_back(std::move(o));
    }

    void Fill(int sink, Val v, Val lo, Val hi, Line l) {
        Count(lo, hi, [&](Val) { Write(sink, v, l); }, l);
    }

    // The value that a type has before anything is written to it.
    Val Default(TypeId t, Line l) {
        if (IsKind(t, T_SLICE) || IsKind(t, T_REF)) throw NotCovered { "a default slice", l };
        if (!IsArray(t)) return m.Immediate(t, 0);
        auto id = Temporary(t);
        Region(Init(id), [&](int sink) { Defaults(sink, t, l); }, l);
        return Give(OP_LOAD, { Spot(id) }, l);
    }
    void Defaults(int sink, TypeId t, Line l) {
        Fill(sink, Default(ElemOf(t), l), m.Immediate(m.I64(), 0), m.Immediate(m.I64(), (uint64_t)m.types[t].count), l);
    }

    void Resize(const vector<Node *> &args, Line l) {
        auto p = At(args[0]);
        auto k = IndexOf(args[1]);
        Val v;
        auto grows = args.size() > 2;
        if (grows) v = Value(args[2], ElemOf(TypeOf(p)));
        auto n = Give(OP_LEN, { p }, l);
        Do(OP_CHECK_RESIZE, { k }, l);
        if (!grows) {
            Do(OP_CHECK_SHRINK, { k, n }, l);
            Do(OP_TRUNCATE, { p, k }, l);
            return;
        }
        auto o = Start(OP_IF, { Give(OP_GT, { k, n }, l) }, l);
        o.blocks.push_back(In([&] { Region({ Want::APPEND, TypeOf(p), p, -1 }, [&](int sink) { Fill(sink, v, n, k, l); }, l); }));
        o.blocks.push_back(In([&] { Do(OP_TRUNCATE, { p, k }, l); }));
        Put(std::move(o), true, NOTYPE, l);
    }

    // ---- What is done to each element ---------------------------------------------------

    // Whether anything that an expression does can change what was found before it.
    static bool Acts(const Node *n) {
        return Has(n, [](const Node *c) { return Is<Call>(c) || IsConstruct(c); });
    }

    // An operand, and `after`, which is evaluated next. An array of a fixed size is
    // a value like any other: if it can still change, it is put aside. An array
    // that grows or a slice is only viewed: it has the length that it had when its
    // turn came, but what changes in its elements does count. And so it is for both
    // where the checker compares arrays of two types, for which it takes slices.
    Part PartOf(Node *n, const Node *after = nullptr) {
        if (auto s = Is<SliceExpr>(n); s && s->cmpview) return Whole(Array(s->obj), n->line);
        if (!IsArray(n) && !IsSlice(n)) return { {}, Value(n, Slot(n)), true };
        auto p = Array(n);
        auto stays = IsPath(n) || IsKind(Gives(n), T_REF);
        if (stays && IsKind(TypeOf(p), T_FIXED) && after && Acts(after)) p = Aside(p, n->line);
        return Whole(p, n->line);
    }
    Place Aside(const Place &p, Line l) { return Spot(Aside(Give(OP_LOAD, { p }, l), l)); }

    // What it is for the element at an index.
    Part PartAt(const Part &x, Val i, Line l) {
        if (x.same) return x;
        auto p = Step(x, i);
        if (IsArray(TypeOf(p))) return Whole(p, l);
        return { {}, Give(OP_LOAD, { p }, l), true };
    }

    Val Equal(const Part &x, const Part &y, Line l) {
        auto Each = [&] {
            return Leavable(Target::ARMS, OP_BLOCK, l, { Want::VALUE, m.Bool(), {}, -1 }, [&] {
                Count(m.Immediate(m.I64(), 0), x.n, [&](Val i) {
                    auto a = PartAt(x, i, l), b = PartAt(y, i, l);
                    auto o = Start(OP_IF, { a.same ? Give(OP_EQ, { a.n, b.n }, l) : Equal(a, b, l) }, l);
                    o.blocks.push_back(In([] {}));
                    o.blocks.push_back(In([&] { Leave(targets.back(), m.Immediate(m.Bool(), 0), l); }));
                    Put(std::move(o), true, NOTYPE, l);
                }, l);
                End(OP_PRODUCE, { m.Immediate(m.Bool(), 1) }, l);
            });
        };
        if (x.n.Immediate() && x.n == y.n) return Each();
        return And(Give(OP_EQ, { x.n, y.n }, l), Each, l);
    }

    // Writes what an operation gives for each element of its operands.
    void Elementwise(int sink, OpKind op, const vector<Part> &parts, Line l) {
        auto elem = fn.sinks[sink].type;
        auto &whole = parts[0].same ? parts[1] : parts[0];
        Count(m.Immediate(m.I64(), 0), whole.n, [&](Val i) {
            vector<Part> at;
            for (auto &p : parts) at.push_back(PartAt(p, i, l));
            Val v;
            if (IsArray(elem)) {
                auto id = Local("tmp", elem, l);
                Region(Init(id), [&](int inner) { Elementwise(inner, op, at, l); }, l);
                v = Give(OP_LOAD, { Spot(id) }, l);
            } else {
                v = at.size() == 1 ? Give(op, { at[0].n }, l) : Compute(op, at[0].n, at[1].n, l);
            }
            Write(sink, v, l);
        }, l);
    }

    // ---- Constructs -----------------------------------------------------------------

    // The statements of a block, and its value, if one is wanted.
    Val Contents(goose::Block *b, const Want &want = {}) {
        for (auto s : b->stmts) Statement(s);
        if (b->tail) return Branch(b->tail, want);
        if (want.kind) Wrong("a block without a value", b->line);
        return {};
    }

    // What an arm, a tail or a break gives. A block needs no scope of its own: it
    // ends where the HIR block does that it is in. Its temporaries end here, and
    // not with the statement around it, which may still call this function.
    Val Branch(Node *n, const Want &want) {
        if (auto b = Is<goose::Block>(n)) return Contents(b, want);
        if (!want.kind) {
            Statement(n);
            return {};
        }
        Val v;
        InScope([&] {
            if (want.kind == Want::VALUE) v = Value(n, want.type);
            else Into(n, want);
        }, n->line);
        return v;
    }

    // The same, as the end of a block that it is the value of.
    void Produce(Node *n, const Want &want) {
        auto v = Branch(n, want);
        if (want.kind == Want::VALUE) End(OP_PRODUCE, { v }, n->line);
    }

    // Gives a value if one is wanted. If nothing is, the construct may have been
    // left on every way.
    Val Construct(Node *n, const Want &want) {
        auto b = Is<goose::Block>(n);
        if (auto c = Is<Call>(n); b || c) {
            // The body was checked without the place that its value goes to, and what
            // it computes is in a type of its own: ~4 / 2 is 254 as a u8, and not 125.
            if (auto own = c ? Gives(n) : NOTYPE; want.kind == Want::VALUE && own != want.type && IsKind(own, T_INT) && IsKind(want.type, T_INT)) {
                auto v = Construct(n, { Want::VALUE, own, {}, -1 });
                return Give(OP_WRAP, { v }, n->line, want.type);
            }
            // Its values can be used after it, so it needs no way to give one.
            auto o = Start(OP_SCOPE, {}, n->line);
            Val v;
            o.blocks.push_back(In([&] {
                for (size_t i = 0; c && i < c->fvparams.size(); i++) Argument(c->fvparams[i], c->args[i]);
                v = Contents(b ? b : c->fvbody, want);
            }));
            auto goes = Goes(o.blocks[0]);
            Put(std::move(o), goes, NOTYPE, n->line);
            return v;
        }
        if (auto x = Is<IfExpr>(n)) return If(x, want);
        if (auto x = Is<MatchExpr>(n)) return Match(x, want);
        if (auto x = Is<EarlyBlock>(n))
            return Leavable(Target::BLOCK, OP_BLOCK, x->line, want, [&] { Produce(x->body, want); });
        return Leavable(Target::LOOP, OP_LOOP, n->line, want, [&] { Contents(Is<LoopExpr>(n)->body); });
    }

    // A parameter of a block that was passed to this function.
    void Argument(VarDef *vd, Node *n) {
        auto t = TypeOf(vd->type, vd->line);
        if (IsKind(t, T_GROW)) Into(n, Init(Declared(vd, t, vd->line)));
        else Bind(vd, Value(n, t), vd->line);
    }

    // An operation that can be left with a break.
    template<typename F> Val Leavable(Target::Of of, OpKind kind, Line l, const Want &want, F fill,
                                      vector<Operand> args = {}, vector<int> binders = {}) {
        auto o = Start(kind, std::move(args), l);
        targets.push_back({ of, want });
        o.blocks.push_back(In(fill, std::move(binders)));
        auto t = targets.back();
        targets.pop_back();
        o.label = t.label;
        // A block without a break is only a scope, or a value's.
        auto goes = kind == OP_LOOP ? t.broken : kind != OP_BLOCK || t.broken || Goes(o.blocks[0]);
        return Put(std::move(o), goes, want.Given(), l);
    }

    int LabelOf(Target &t) {
        if (t.label < 0) {
            fn.labels.push_back(Unique(names[LABELS], t.of == Target::LOOP ? "loop" : t.of == Target::BLOCK ? "block" : "arms"));
            t.label = (int)fn.labels.size() - 1;
        }
        return t.label;
    }

    // What a break or continue of the program's leaves.
    Target &Innermost(bool loop) {
        auto i = targets.size() - 1;
        while (targets[i].of == Target::ARMS || (loop && targets[i].of != Target::LOOP)) i--;
        return targets[i];
    }

    [[noreturn]] void Leave(Target &t, Val v, Line l) {
        t.broken = true;
        auto label = LabelOf(t);
        auto o = Start(OP_BREAK, t.want.kind == Want::VALUE ? vector<Operand> { v } : vector<Operand> {}, l);
        o.label = label;
        End(std::move(o));
    }

    // Goes on only if the condition holds. Else `no` is done, which leaves.
    template<typename F> void Guard(Val cond, F no, Line l) {
        auto o = Start(OP_IF, { cond }, l);
        o.blocks.push_back(In([] {}));
        o.blocks.push_back(In(no));
        Put(std::move(o), true, NOTYPE, l);
    }

    Val If(IfExpr *x, const Want &want) {
        // What a guard was written as. The rest of the block is the if's first
        // block, and ends where the if does, so it needs none of its own.
        if (x->flat) {
            Guard(Value(x->cond, m.Bool()), [&] { Produce(x->elseb, {}); }, x->line);
            return Contents(x->thenb, want);
        }
        auto next = Is<IfExpr>(x->elseb);
        if (!next) {
            auto c = Value(x->cond, m.Bool());
            auto o = Start(OP_IF, { c }, x->line);
            o.blocks.push_back(In([&] { Produce(x->thenb, want); }));
            o.blocks.push_back(In([&] { if (x->elseb) Produce(x->elseb, want); }));
            auto goes = Goes(o.blocks[0]) || Goes(o.blocks[1]);
            return Put(std::move(o), goes, want.Given(), x->line);
        }
        // One if in the other would nest as deep as the chain is long.
        return Leavable(Target::ARMS, OP_BLOCK, x->line, want, [&] {
            Node *n = x;
            for (; auto i = Is<IfExpr>(n); n = i->elseb) {
                if (i->flat) break;
                // What a condition needs is not there yet for the ones before it.
                Val c;
                InScope([&] { c = Value(i->cond, m.Bool()); }, i->line);
                Arm(c, i->thenb, i->line);
            }
            if (n) Produce(n, want);
        });
    }

    // One way through the block that is being made: if the condition holds, the
    // arm, and out with its value.
    void Arm(Val cond, Node *body, Line l) {
        auto o = Start(OP_IF, { cond }, l);
        auto want = targets.back().want;
        o.blocks.push_back(In([&] {
            auto v = Branch(body, want);
            Leave(targets.back(), v, body->line);
        }));
        o.blocks.push_back(In([] {}));
        Put(std::move(o), true, NOTYPE, l);
    }

    // Of an integer. The last arm is a _, and only that.
    Val Match(MatchExpr *x, const Want &want) {
        auto t = Slot(x->scrutinee);
        auto v = Value(x->scrutinee, t);
        return Leavable(Target::ARMS, OP_BLOCK, x->line, want, [&] {
            for (auto &a : x->arms) {
                if (a.ranges.empty()) return Produce(a.body, want);
                auto l = a.body->line;
                auto in = InRange(v, t, a.ranges[0], l);
                // From the left, so that no `if` is in that of another.
                for (size_t i = 1; i < a.ranges.size(); i++) in = Or(in, [&] { return InRange(v, t, a.ranges[i], l); }, l);
                Arm(in, a.body, l);
            }
        });
    }

    Val InRange(Val v, TypeId t, const ArmRange &r, Line l) {
        auto lo = m.Immediate(t, (uint64_t)r.lo), hi = m.Immediate(t, (uint64_t)r.hi);
        if (lo == hi) return Give(OP_EQ, { v, lo }, l);
        return And(Give(OP_GE, { v, lo }, l), [&] { return Give(OP_LE, { v, hi }, l); }, l);
    }

    // ---- Statements -------------------------------------------------------------------

    void Statement(Node *n) {
        if (auto x = Is<VarDecl>(n)) return Declaration(x);
        if (auto x = Is<Defer>(n)) {
            if (x->linearguard) throw NotCovered { "a linear value", n->line };
            auto o = Start(OP_DEFER, {}, n->line);
            o.blocks.push_back(In([&] { Contents(x->body); }));
            to->ops.push_back(std::move(o));
            return;
        }
        InScope([&] { Action(n); }, n->line);
    }

    void Action(Node *n) {
        if (auto x = Is<Assign>(n)) return Assignment(x);
        if (auto x = Is<IncDec>(n)) {
            auto one = [&](TypeId t) { return m.Immediate(t, 1); };
            return Update(At(x->lval), OpOf(x->op), one, x->line);
        }
        if (auto x = Is<While>(n)) {
            Leavable(Target::LOOP, OP_LOOP, x->line, {}, [&] {
                // What the condition needs is not there any more in the body.
                Val c;
                InScope([&] { c = Value(x->cond, m.Bool()); }, x->line);
                Guard(c, [&] { Leave(targets.back(), {}, x->line); }, x->line);
                Contents(x->body);
            });
            return;
        }
        if (auto x = Is<ForLoop>(n)) return For(x);
        if (auto x = Is<goose::Return>(n)) {
            if (x->finishes) throw NotCovered { "a coroutine", x->line };
            if (!x->targetspec) Wrong("a return from nowhere", x->line);
            Results(x->vals, x->targetspec, x->line);
        }
        if (auto x = Is<Break>(n)) {
            Val v;
            if (x->val) v = Branch(x->val, Innermost(false).want);
            else if (Innermost(false).want.kind) Wrong("a break without a value, where one is wanted", x->line);
            Leave(Innermost(false), v, x->line);
        }
        if (Is<Continue>(n)) {
            auto o = Start(OP_CONTINUE, {}, n->line);
            o.label = LabelOf(Innermost(true));
            End(std::move(o));
        }
        if (Is<FnDecl>(n)) return;
        if (IsConstruct(n)) { Construct(n, {}); return; }
        if (Quiet(n)) return;
        auto x = Is<Call>(n);
        if (x && x->builtin != B_COPY && x->builtin != B_DEFAULT) CallOf(x, {}, {}, true);
        else if (IsArray(n)) At(n);
        else Own(n);
    }

    void Declaration(VarDecl *x) {
        auto l = x->line;
        if (x->names.size() > 1 && x->inits.size() == 1) {
            auto c = Is<Call>(x->inits[0]);
            if (!c) Wrong("several names for what is no call", l);
            vector<Want> wants;
            for (auto vd : x->defs) {
                auto t = TypeOf(vd->type, l);
                wants.push_back(IsKind(t, T_GROW) ? Init(Declared(vd, t, l)) : Want { Want::VALUE, t, {}, -1 });
            }
            vector<Val> vs;
            InScope([&] { vs = Several(c, wants, l); }, l);
            auto v = vs.begin();
            for (size_t i = 0; i < wants.size(); i++) if (wants[i].kind == Want::VALUE) Store(x->defs[i], *v++, l);
            return;
        }
        for (size_t i = 0; i < x->defs.size(); i++) Variable(x->defs[i], i < x->inits.size() ? x->inits[i] : nullptr, l);
    }

    void Variable(VarDef *vd, Node *init, Line l) {
        auto t = TypeOf(vd->type, l);
        if (!init || IsKind(t, T_GROW) || (IsArray(t) && Builds(init))) {
            auto id = Declared(vd, t, l);
            if (init) InScope([&] { Into(init, Init(id)); }, l);
            return;
        }
        Val v;
        InScope([&] { v = Value(init, t); }, l);
        Store(vd, v, l);
    }

    void Assignment(Assign *x) {
        auto l = x->line;
        // Either what a reference leads to is assigned, or the reference.
        auto p = x->op == T_DOTASSIGN ? Itself(x->lval) : At(x->lval);
        auto t = TypeOf(p);
        if (x->op != T_ASSIGN && x->op != T_DOTASSIGN) {
            auto op = OpOf(x->op);
            if (!IsArray(t)) return Update(p, op, [&](TypeId u) { return Right(op, x->rhs, u); }, l);
            auto old = Whole(Acts(x->rhs) ? Aside(p, l) : p, l), by = PartOf(x->rhs);
            auto id = Temporary(t);
            Region(Init(id), [&](int sink) { Elementwise(sink, op, { old, by }, l); }, l);
            Do(OP_STORE, { p, Give(OP_LOAD, { Spot(id) }, l) }, l);
        } else if (IsKind(t, T_GROW)) {
            // It is empty from here on, also if what comes leaves without a value.
            if (IsConstruct(x->rhs)) Do(OP_TRUNCATE, { p, m.Immediate(m.I64(), 0) }, l);
            Into(x->rhs, { Want::ASSIGN, t, p, -1 });
        } else {
            Do(OP_STORE, { p, Value(x->rhs, t) }, l);
        }
    }

    // The old value is read before what changes it is computed.
    template<typename F> void Update(const Place &p, OpKind op, F with, Line l) {
        auto old = Give(OP_LOAD, { p }, l);
        auto by = with(TypeOf(old));
        Do(OP_STORE, { p, Compute(op, old, by, l) }, l);
    }

    // The checker has to know that this function can be left for that one, since today's
    // generator goes by it.
    void Leaves(FnSpec *to, Line l) {
        if (to != spec && !spec->needs.count(to)) Wrong(cat(spec->sf->name, " may return from ", to->sf->name, ", which the checker does not say"), l);
    }

    // Returns from a function that is running, this one or another, with what the
    // expressions give, or one call that gives all of it.
    [[noreturn]] void Results(const vector<Node *> &from, FnSpec *target, Line l) {
        vector<Want> wants;
        auto grow = false;
        auto callee = Declare(target, l);
        Leaves(target, l);
        for (auto t : m.functions[callee].results) {
            wants.push_back({ IsKind(t, T_GROW) ? Want::RESULT : Want::VALUE, t, {}, (int)wants.size() });
            grow = grow || IsKind(t, T_GROW);
        }
        vector<Operand> args;
        auto Give = [&] {
            if (auto c = Is<Call>(from.empty() ? nullptr : from[0]); c && from.size() == 1 && wants.size() > 1) {
                for (auto &v : Several(c, wants, l)) args.push_back(v);
                return;
            }
            for (size_t i = 0; i < from.size(); i++) {
                auto named = Is<Ident>(from[i]);
                if (i < wants.size() && wants[i].kind == Want::RESULT && named && IsKind(this->Gives(named), T_GROW))
                    // Not a copy that the program asks for: it may be built there from the start.
                    Region(wants[i], [&](int sink) { Do(OP_MOVE, { SinkRef { sink }, Itself(named) }, l); }, l);
                else if (i < wants.size() && wants[i].kind == Want::RESULT) Into(from[i], wants[i]);
                else args.push_back(Value(from[i], i < wants.size() ? wants[i].type : NOTYPE));
            }
        };
        auto o = Start(target == spec ? OP_RETURN : OP_RETURN_FROM, {}, l);
        if (target != spec) o.callee = callee;
        if (!grow) {
            Give();
            o.args = std::move(args);
            End(std::move(o));
        }
        o.blocks.push_back(In([&] {
            Give();
            if (!args.empty()) End(OP_PRODUCE, args, l);
        }));
        End(std::move(o));
    }

    void For(ForLoop *x) {
        if (x->par) throw NotCovered { "a parallel loop", x->line };
        if (x->iterkind != IK_RANGE && x->iterkind != IK_COUNT) return ForArray(x);
        auto r = Is<RangeExpr>(x->iter);
        auto t = Slot(x->iter);
        auto lo = r ? Value(r->lo, t) : m.Immediate(t, 0);
        auto hi = Value(r ? r->hi : x->iter, t);
        auto binds = TypeOf(x->vdef->type, x->line);
        auto Body = [&](Val i, Val k) {
            // `for i: u8 in 0..256` counts in an i64.
            Bind(x->vdef, binds == t ? i : Give(OP_WRAP, { i }, x->line, binds), x->line);
            if (x->idxdef) Bind(x->idxdef, k, x->line);
            Contents(x->body);
        };
        if (!x->idxdef) {
            auto i = NewValue(x->vdef->name, t);
            Leavable(Target::LOOP, OP_COUNT, x->line, {}, [&] { Body(i, {}); }, { lo, hi }, { i.id });
            return;
        }
        // How far apart the ends are may not fit an i64, but does fit a u64.
        auto u64 = m.Int(64, false);
        auto o = Start(OP_IF, { Give(OP_LT, { lo, hi }, x->line) }, x->line);
        o.blocks.push_back(In([&] {
            auto from = Give(OP_WRAP, { lo }, x->line, u64), end = Give(OP_WRAP, { hi }, x->line, u64);
            auto far = Give(OP_SUB, { end, from }, x->line);
            auto u = NewValue("u", u64);
            Leavable(Target::LOOP, OP_COUNT, x->line, {}, [&] {
                auto k = Give(OP_WRAP, { u }, x->line, m.I64());
                auto i = Give(OP_WRAP, { Give(OP_ADD, { from, u }, x->line) }, x->line, t);
                Body(i, k);
            }, { m.Immediate(u64, 0), far }, { u.id });
        }));
        o.blocks.push_back(In([] {}));
        Put(std::move(o), true, NOTYPE, x->line);
    }

    void ForArray(ForLoop *x) {
        auto l = x->line;
        auto Bound = [&](Val e, Val i) {
            Bind(x->vdef, Fit(e, TypeOf(x->vdef->type, l), l), l);
            if (x->idxdef) {
                auto t = TypeOf(x->idxdef->type, l);
                Bind(x->idxdef, t == m.I64() ? i : Give(OP_WRAP, { i }, l, t), l);
            }
            Contents(x->body);
        };
        // An element that is a reference is bound as that, with a & as well.
        auto elem = ElemOf(Behind(Gives(x->iter)));
        auto ref = IsKind(TypeOf(x->vdef->type, l), T_REF) && !IsKind(elem, T_REF);
        if (IsWalk(x->iter)) {
            auto p = Way(x->iter);
            auto e = NewValue(x->vdef->name, ref ? m.Ref(elem) : elem);
            vector<int> binders = { e.id };
            if (x->idxdef) binders.push_back(NewValue(x->idxdef->name, m.I64()).id);
            Leavable(Target::LOOP, ref ? OP_FOR_REF : OP_FOR, l, {}, [&] { Bound(e, { binders.back(), NOTYPE, 0 }); }, { Of(p) }, binders);
            return;
        }
        // The way there reads memory before it comes to an index, which has to be
        // checked again in each iteration. The indices, and what the path starts
        // with if that is no variable, are as they were found before the first.
        Walk mine;
        auto Find = [&] {
            struct Back { Walk *&walk, *outer; ~Back() { walk = outer; } } back { walk, exchange(walk, &mine) };
            return Whole(Array(x->iter), l);
        };
        auto a = Find();
        auto Each = [&](Val i) { Bound(Give(ref ? OP_REF : OP_LOAD, { Step(a, i) }, l), i); };
        if (IsKind(Behind(Gives(x->iter)), T_FIXED)) {
            // How long it is, its type says. So the way is not taken once more after the last iteration.
            auto i = NewValue("i", m.I64());
            Leavable(Target::LOOP, OP_COUNT, l, {}, [&] { a = Find(); Each(i); }, { m.Immediate(m.I64(), 0), a.n }, { i.id });
            return;
        }
        auto at = Aside(m.Immediate(m.I64(), 0), l);
        Leavable(Target::LOOP, OP_LOOP, l, {}, [&] {
            a = Find();
            auto i = Give(OP_LOAD, { Spot(at) }, l);
            auto o = Start(OP_IF, { Give(OP_LT, { i, a.n }, l) }, l);
            o.blocks.push_back(In([] {}));
            o.blocks.push_back(In([&] { Leave(targets.back(), {}, l); }));
            Put(std::move(o), true, NOTYPE, l);
            Do(OP_STORE, { Spot(at), Give(OP_ADD, { i, m.Immediate(m.I64(), 1) }, l) }, l);
            Each(i);
        });
    }

    // What a & makes a reference to is a path as without it. But where there is a
    // reference already, it is that one, which is read once.
    Node *Bare(Node *n) {
        auto u = Is<Unary>(n);
        return u && u->op == T_BITAND && !IsKind(Gives(u->child), T_REF) ? u->child : n;
    }

    // Whether what a path finds first is read from memory: a reference in a
    // variable or element.
    bool Reads(Node *n) {
        n = Bare(n);
        return (Is<goose::Index>(n) || IsStored(n)) && IsKind(Gives(n), T_REF);
    }
    bool IsStored(const Node *n) {
        auto id = Is<Ident>(n);
        return id && HomeOf(id->vdef, n->line).storage >= 0;
    }

    // Whether a `for` can follow the path to an array: no memory is read on the way
    // to an element, unless that is one of an array of a fixed size.
    bool IsWalk(Node *n) {
        auto x = Is<goose::Index>(Bare(n));
        if (!x) return true;
        auto from = Bare(x->obj);
        auto t = Gives(from);
        auto value = IsKind(t, T_SLICE) && !Is<goose::Index>(from) && !IsStored(from);
        return IsWalk(from) && (value || IsKind(Behind(t), T_FIXED) || (IsKind(Behind(t), T_GROW) && !Reads(from)));
    }

    // That path. What it finds is found again before each iteration, but for the
    // indices and what is no variable.
    Place Way(Node *n) {
        n = Bare(n);
        Place p;
        if (auto x = Is<goose::Index>(n)) {
            auto a = Whole(Way(x->obj), x->line);
            auto i = IndexOf(x->idx);
            Do(OP_CHECK_BOUNDS, { i, a.n }, x->line);
            p = Step(a, i);
        } else if (IsStored(n)) {
            p = Itself(n);
        } else if (auto t = Gives(n); IsKind(t, T_REF)) {
            p = { true, Value(n, t).id, {} };
        } else {
            return Array(n);
        }
        if (IsKind(Gives(n), T_REF)) p.steps.push_back({ S_DEREF, {}, {} });
        return p;
    }
};

}  // namespace goose::hir
