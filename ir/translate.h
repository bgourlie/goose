// Goose IR — makes HIR of a program that the type checker has accepted. This is
// the one part of the IR that knows the syntax tree (src/ast.h), and what it
// makes does not point into it. Which HIR each construct of the language becomes
// is in ir/README.md.
//
// A node's exprtype is the type of the place that its value goes to, which can
// be wider than what the node computes. So every value is asked for with the type
// that it is wanted as, and an operation takes its own type from its operands'.
//
// A program that uses anything not covered yet is given up as a whole, with the
// first thing that was in the way.
#pragma once

namespace goose::hir {

// Something that HIR, or this, has no form for yet.
struct NotCovered { string what; Line line; };

struct Translator {
    Ast &ast;
    Module m;

    Translator(Ast &_ast, bool debug) : ast(_ast) { m.debug = debug; }

    // The functions that main leads to, with main as the first.
    void Program() {
        for (auto g : ast.globals) Global(g);
        auto sf = ast.MainFunction();
        Declare(sf->specs[0], sf->line);
        for (size_t i = 0; i < made.size(); i++) Define(made[i], (int)i);
    }

private:
    // ---- What is there while a function is made -----------------------------

    // Where a variable is: in storage, or, if nothing can change it or refer to
    // it, a value.
    struct Home { int storage = -1; Val value; };

    // An operation that is being made and can be left with a break: a loop, a
    // block, or the block that the arms of an if or match are in, which is no
    // block of the program's.
    struct Target {
        enum Of { LOOP, BLOCK, ARMS } of;
        TypeId want;                // What a break gives it, or NOTYPE.
        int label = -1;             // None until one is needed.
        bool broken = false;
    };

    // Thrown where a block has come to its end before the source has: what
    // follows in it never runs. In() catches it.
    struct Ended {};

    FnSpec *spec = nullptr;
    Function fn;
    Block *to = nullptr;            // Where operations go.
    unordered_map<const VarDef *, Home> homes;
    vector<Target> targets;
    map<string, int> names[4];      // How often each was given, for values, storage, sinks and labels.

    vector<FnSpec *> made;          // By index in Module::functions.
    unordered_map<const FnSpec *, int> indices;
    map<string, int> functionnames;
    unordered_map<int, int> files;  // Index in Ast::sources to that in Module::files.
    unordered_map<const VarDef *, Val> constants;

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
        if (fresh) m.files.push_back({ ForwardSlashes(ast.sources[l.fileidx].first), ast.StdlibFile(l.fileidx) });
        return m.AddPos({ it->second, l.line });
    }

    // The compiler's own mistake: HIR that the checker should have ruled out.
    [[noreturn]] void Wrong(const string &what, Line l) {
        throw CompileError { cat("internal error in the translation to HIR: ", what, ", at ",
                                 ast.sources[l.fileidx].first, ":", l.line) };
    }

    // ---- Types ----------------------------------------------------------------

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
            case TY_ARRAY:   throw NotCovered { "an array", l };
            case TY_SLICE:   throw NotCovered { "a slice", l };
            case TY_REF:     throw NotCovered { "a reference", l };
            case TY_FN: case TY_GENERIC: case TY_CONSTARG: case TY_UNRESOLVED: case TY_VOID:
                break;
        }
        Wrong("no type for a value", l);
    }

    // What an expression is wanted as, or NOTYPE if it never gives a value.
    TypeId Slot(const Node *n) {
        return n->exprtype && n->exprtype->kind != TY_VOID ? TypeOf(n->exprtype, n->line) : NOTYPE;
    }

    TypeId TypeOf(const Val &v) { return Typing { m, fn, {} }.Of(v); }
    bool IsInt(TypeId t) const { return m.types[t].kind == T_INT; }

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

    void Do(OpKind kind, vector<Operand> args, Line l) { to->ops.push_back(Start(kind, std::move(args), l)); }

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
        auto [it, fresh] = indices.try_emplace(sp, (int)made.size());
        if (!fresh) return it->second;
        auto sf = sp->sf;
        if (sf->isextern) throw NotCovered { "an extern fn", l };
        if (sp->coro || sf->iscoro) throw NotCovered { "a coroutine", l };
        if (!sp->body) Wrong(cat(sf->name, " has no body"), l);
        made.push_back(sp);
        Function f;
        f.name = Unique(functionnames, NameOf(sf));
        f.pos = PosOf(sf->line);
        for (auto t : sp->rets) f.results.push_back(TypeOf(t, sf->line));
        m.functions.push_back(std::move(f));
        return it->second;
    }

    void Define(FnSpec *sp, int index) {
        spec = sp;
        fn = m.functions[index];
        homes.clear();
        for (auto &n : names) n.clear();
        for (auto p : sp->params) fn.params.push_back(NewValue(p->name, TypeOf(p->type, p->line)).id);
        fn.body = In([&] {
            for (size_t i = 0; i < sp->params.size(); i++) Bind(sp->params[i], { fn.params[i], NOTYPE, 0 }, sp->params[i]->line);
            auto one = fn.results.size() == 1;
            auto v = Contents(sp->body, one ? fn.results[0] : NOTYPE);
            End(OP_RETURN, one ? vector<Operand> { v } : vector<Operand> {}, sp->sf->line);
        });
        if (DepthOf(fn.body) > MAXDEPTH) throw NotCovered { "blocks nested this deeply", sp->sf->line };
        m.functions[index] = std::move(fn);
    }

    static int DepthOf(const Block &b) {
        auto depth = 0;
        for (auto &o : b.ops) for (auto &inner : o.blocks) depth = max(depth, DepthOf(inner));
        return depth + 1;
    }

    // ---- Variables --------------------------------------------------------------

    // Whether a parameter or binder has to be in storage, as every other
    // variable is.
    static bool InStorage(const VarDef *vd) { return vd->isvar || vd->captured || vd->refwrite; }

    int NewStorage(VarDef *vd, TypeId t, Line l) {
        if (vd->reusable) throw NotCovered { "a reusable array", l };
        fn.storage.push_back({ Unique(names[STORAGE], vd->name), t, L_LOCAL });
        auto id = (int)fn.storage.size() - 1;
        Do(OP_LOCAL, { StorageRef { id } }, l);
        homes[vd] = { id, {} };
        return id;
    }

    void Store(VarDef *vd, Val v, Line l) {
        auto id = NewStorage(vd, TypeOf(v), l);
        Do(OP_STORE, { Place { false, id, {} }, v }, l);
    }

    void Bind(VarDef *vd, Val v, Line l) {
        if (InStorage(vd)) Store(vd, v, l);
        else homes[vd] = { -1, v };
    }

    const Home &HomeOf(const VarDef *vd, Line l) {
        auto it = homes.find(vd);
        if (it != homes.end()) return it->second;
        if (vd->isglobal) throw NotCovered { "a global variable", l };
        throw NotCovered { "a captured variable", l };
    }

    // A global that is a constant is read as that. Any other is not covered, and
    // a program that has one can only do without if making it does nothing.
    void Global(VarDecl *g) {
        for (size_t i = 0; i < g->defs.size(); i++) {
            auto vd = g->defs[i];
            auto init = i < g->inits.size() ? g->inits[i] : nullptr;
            // What a constant's value is computed from cannot fail, but it can be
            // the value of a block that does other things first.
            auto fixed = !vd->isvar && !vd->refwrite;
            auto known = fixed && vd->constknown && !vd->constflt && vd->type->kind == TY_INT && !vd->type->ix;
            if (!init || !Quiet(init, known)) throw NotCovered { "a global variable", g->line };
            if (known) constants[vd] = m.Immediate(TypeOf(vd->type, g->line), (uint64_t)vd->constval);
            else if (auto b = Is<BoolLit>(init); fixed && b) constants[vd] = m.Immediate(m.Bool(), b->val);
        }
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

    static bool IsConstruct(const Node *n) {
        return Is<goose::Block>(n) || Is<IfExpr>(n) || Is<MatchExpr>(n) || Is<EarlyBlock>(n) || Is<LoopExpr>(n);
    }

    // The value of an expression, as the type wanted. If that is NOTYPE, there is
    // none: what the expression does ends the block.
    Val Value(Node *n, TypeId want) {
        auto v = IsConstruct(n) ? Construct(n, want) : Fit(Own(n), want, n->line);
        if (want < 0) Wrong("a value that nothing wants", n->line);
        return v;
    }

    // The checker's implicit conversions, which lose nothing.
    Val Fit(Val v, TypeId want, Line l) {
        auto have = TypeOf(v);
        if (want < 0 || have == want) return v;
        if (!IsInt(have) || !IsInt(want)) Wrong(cat("a ", TypeText(m, have), " where a ", TypeText(m, want), " is wanted"), l);
        if (v.Immediate()) return m.Immediate(want, v.bits);
        return Give(OP_CONV, { v }, l, want);
    }

    // The value of an expression, as the type that it computes.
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
            case NK_Block: case NK_IfExpr: case NK_MatchExpr: case NK_EarlyBlock: case NK_LoopExpr:
                return Construct(n, Slot(n));
            // They can stand for a value only where they never come to an end.
            case NK_Return: case NK_Break: case NK_Continue: case NK_While: case NK_ForLoop:
                Statement(n);
                Wrong("a statement that goes on, where a value is wanted", n->line);
            case NK_FltLit:    throw NotCovered { "a float", n->line };
            case NK_StrLit:    throw NotCovered { "a slice", n->line };
            case NK_ArrayLit:  throw NotCovered { "an array", n->line };
            case NK_StructLit: throw NotCovered { "a struct", n->line };
            case NK_Dot:       throw NotCovered { Is<Dot>(n)->member >= 0 ? "an array" : "a struct", n->line };
            case NK_Index:     throw NotCovered { "an array", n->line };
            case NK_SliceExpr: throw NotCovered { "a slice", n->line };
            case NK_NullLit:   throw NotCovered { "an optional", n->line };
            case NK_SelfRef:   throw NotCovered { "a relative reference", n->line };
            case NK_Yield:     throw NotCovered { "a coroutine", n->line };
            case NK_RangeExpr: case NK_ConstFor: case NK_ConstIf:
            case NK_ConstQuery: case NK_ConstAssert: case NK_Defer: case NK_FunVal: case NK_VarDecl:
            case NK_Assign: case NK_IncDec: case NK_InlineBlock: case NK_FnDecl: case NK_StructDecl:
            case NK_EnumDecl: case NK_AliasDecl:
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
        return Give(OP_LOAD, { Place { false, home.storage, {} } }, id->line);
    }

    Val UnaryOf(Unary *u) {
        if (u->op == T_BITAND) throw NotCovered { "a reference", u->line };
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
        return op == OP_SHL || op == OP_SHR ? Own(n) : Value(n, left);
    }

    Val Compute(OpKind op, Val a, Val b, Line l) {
        if (op == OP_DIV || op == OP_MOD) Do(OP_CHECK_DIVISOR, { b }, l);
        return Give(op, { a, b }, l);
    }

    Val BinaryOf(Binary *b) {
        if (b->op == T_ANDAND || b->op == T_OROR) {
            auto left = Value(b->left, m.Bool());
            auto Right = [&] { return Value(b->right, m.Bool()); };
            return b->op == T_ANDAND ? And(left, Right, b->line) : Or(left, Right, b->line);
        }
        auto op = OpOf(b->op);
        if (op == OP_COUNT_) throw NotCovered { "a reference", b->line };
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
        o.blocks.push_back(In([&] { End(OP_PRODUCE, { yes() }, l); }));
        o.blocks.push_back(In([&] { End(OP_PRODUCE, { no() }, l); }));
        return Put(std::move(o), true, m.Bool(), l);
    }

    Val Cast(AsCast *c) {
        auto want = TypeOf(c->totype, c->line);
        auto v = Value(c->child, Slot(c->child));
        if (TypeOf(v) == want) return v;
        return Give(c->unchecked ? OP_WRAP : OP_CONV, { v }, c->line, want);
    }

    // ---- Calls --------------------------------------------------------------------

    vector<Val> CallOf(Call *c) {
        if (c->lowered) throw NotCovered { "a coroutine", c->line };
        if (!c->dispatch.empty()) throw NotCovered { "an enum", c->line };
        if (c->defaultinit) return { Value(c->defaultinit, Slot(c->defaultinit)) };
        if (c->fvbody) throw NotCovered { "a function value", c->line };
        if (c->builtin >= 0) return Builtin(c);
        auto sp = c->spec;
        if (!sp) Wrong("a call of nothing", c->line);
        auto nodes = c->ValueArgNodes();
        if (nodes.size() != sp->params.size()) Wrong("a call with other arguments than the function has", c->line);
        auto callee = Declare(sp, c->line);
        vector<Operand> args;
        for (size_t i = 0; i < nodes.size(); i++)
            args.push_back(Value(nodes[i], TypeOf(sp->params[i]->type, nodes[i]->line)));
        auto o = Start(OP_CALL, std::move(args), c->line);
        o.callee = callee;
        vector<Val> vs;
        for (auto t : m.functions[callee].results) vs.push_back(NewValue("v", t));
        for (auto &v : vs) o.results.push_back(v.id);
        to->ops.push_back(std::move(o));
        if (!sp->record.mayreturn) End(OP_UNREACHABLE, {}, c->line);
        return vs;
    }

    vector<Val> Builtin(Call *c) {
        auto args = c->ArgNodes();
        switch (c->builtin) {
            case B_PRINT:
                Print(c, args);
                return {};
            case B_ASSERT:
                Do(OP_CHECK_ASSERT, { Value(args[0], m.Bool()) }, c->line);
                return {};
            case B_ABORT:
                if (auto s = Is<StrLit>(args[0])) End(OP_ABORT, { Text { s->val } }, c->line);
                throw NotCovered { "a slice", c->line };
            case B_EXIT: {
                // Any integer will do, of which the system takes the lowest bits.
                auto v = Value(args[0], Slot(args[0]));
                if (TypeOf(v) != m.I64()) v = Give(OP_WRAP, { v }, c->line, m.I64());
                End(OP_EXIT, { v }, c->line);
            }
            case B_LINE:
                return { m.Immediate(m.I64(), c->line.line) };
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
                if (auto s = Is<StrLit>(a)) Do(OP_RENDER, { SinkRef { sink }, Text { s->val } }, a->line);
                else Do(OP_RENDER, { SinkRef { sink }, Value(a, Slot(a)) }, a->line);
            }
        }, {}, sink));
        auto goes = Goes(o.blocks[0]);
        Put(std::move(o), goes, NOTYPE, c->line);
    }

    // ---- Constructs -----------------------------------------------------------------

    // The statements of a block, and its value, if one is wanted.
    Val Contents(goose::Block *b, TypeId want) {
        for (auto s : b->stmts) Statement(s);
        if (b->tail) return Branch(b->tail, want);
        if (want >= 0) Wrong("a block without a value", b->line);
        return {};
    }

    // What an arm, a tail or a break gives. A block needs no scope of its own: it
    // ends where the HIR block does that it is in.
    Val Branch(Node *n, TypeId want) {
        if (auto b = Is<goose::Block>(n)) return Contents(b, want);
        if (want >= 0) return Value(n, want);
        Statement(n);
        return {};
    }

    // The same, as the end of a block that it is the value of.
    void Produce(Node *n, TypeId want) {
        auto v = Branch(n, want);
        if (want >= 0) End(OP_PRODUCE, { v }, n->line);
    }

    // The value is one of the type wanted. If that is NOTYPE, there is none, and
    // the construct may have been left on every way.
    Val Construct(Node *n, TypeId want) {
        if (auto b = Is<goose::Block>(n)) {
            // Its values can be used after it, so it needs no way to give one.
            auto o = Start(OP_SCOPE, {}, n->line);
            Val v;
            o.blocks.push_back(In([&] { v = Contents(b, want); }));
            auto goes = Goes(o.blocks[0]);
            Put(std::move(o), goes, NOTYPE, n->line);
            return v;
        }
        if (auto x = Is<IfExpr>(n)) return If(x, want);
        if (auto x = Is<MatchExpr>(n)) return Match(x, want);
        if (auto x = Is<EarlyBlock>(n))
            return Leavable(Target::BLOCK, OP_BLOCK, x, want, [&] { Produce(x->body, want); });
        return Leavable(Target::LOOP, OP_LOOP, n, want, [&] { Contents(Is<LoopExpr>(n)->body, NOTYPE); });
    }

    // An operation that can be left with a break.
    template<typename F> Val Leavable(Target::Of of, OpKind kind, const Node *n, TypeId want, F fill,
                                      vector<Operand> args = {}, vector<int> binders = {}) {
        auto o = Start(kind, std::move(args), n->line);
        targets.push_back({ of, want });
        o.blocks.push_back(In(fill, std::move(binders)));
        auto t = targets.back();
        targets.pop_back();
        o.label = t.label;
        // A block without a break is only a scope, or a value's.
        auto goes = kind == OP_LOOP ? t.broken : kind != OP_BLOCK || t.broken || Goes(o.blocks[0]);
        return Put(std::move(o), goes, want, n->line);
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
        auto o = Start(OP_BREAK, t.want >= 0 ? vector<Operand> { v } : vector<Operand> {}, l);
        o.label = label;
        End(std::move(o));
    }

    // Goes on only if the condition holds. Else `no` is done, which leaves.
    template<typename F> void Guard(Node *cond, F no, Line l) {
        auto o = Start(OP_IF, {}, l);
        o.args = { Value(cond, m.Bool()) };
        o.blocks.push_back(In([] {}));
        o.blocks.push_back(In(no));
        Put(std::move(o), true, NOTYPE, l);
    }

    Val If(IfExpr *x, TypeId want) {
        // What a guard was written as. The rest of the block is the if's first
        // block, and ends where the if does, so it needs none of its own.
        if (x->flat) {
            Guard(x->cond, [&] { Produce(x->elseb, NOTYPE); }, x->line);
            return Contents(x->thenb, want);
        }
        auto next = Is<IfExpr>(x->elseb);
        if (!next) {
            auto c = Value(x->cond, m.Bool());
            auto o = Start(OP_IF, { c }, x->line);
            o.blocks.push_back(In([&] { Produce(x->thenb, want); }));
            o.blocks.push_back(In([&] { if (x->elseb) Produce(x->elseb, want); }));
            auto goes = Goes(o.blocks[0]) || Goes(o.blocks[1]);
            return Put(std::move(o), goes, want, x->line);
        }
        // One if in the other would nest as deep as the chain is long.
        return Leavable(Target::ARMS, OP_BLOCK, x, want, [&] {
            Node *n = x;
            for (; auto i = Is<IfExpr>(n); n = i->elseb) {
                if (i->flat) break;
                Arm(Value(i->cond, m.Bool()), i->thenb, i->line);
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
    Val Match(MatchExpr *x, TypeId want) {
        auto t = Slot(x->scrutinee);
        auto v = Value(x->scrutinee, t);
        return Leavable(Target::ARMS, OP_BLOCK, x, want, [&] {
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
        if (auto x = Is<Assign>(n)) return Assignment(x);
        if (auto x = Is<IncDec>(n)) {
            auto one = [&](TypeId t) { return m.Immediate(t, 1); };
            return Update(x->lval, OpOf(x->op), one, x->line);
        }
        if (auto x = Is<While>(n)) {
            Leavable(Target::LOOP, OP_LOOP, x, NOTYPE, [&] {
                Guard(x->cond, [&] { Leave(targets.back(), {}, x->line); }, x->line);
                Contents(x->body, NOTYPE);
            });
            return;
        }
        if (auto x = Is<ForLoop>(n)) return For(x);
        if (auto x = Is<goose::Return>(n)) Return(x);
        if (auto x = Is<Break>(n)) {
            Val v;
            if (x->val) v = Branch(x->val, Innermost(false).want);
            else if (Innermost(false).want >= 0) Wrong("a break without a value, where one is wanted", x->line);
            Leave(Innermost(false), v, x->line);
        }
        if (Is<Continue>(n)) {
            auto o = Start(OP_CONTINUE, {}, n->line);
            o.label = LabelOf(Innermost(true));
            End(std::move(o));
        }
        if (Is<Defer>(n)) throw NotCovered { "a defer", n->line };
        if (Is<FnDecl>(n)) return;
        if (IsConstruct(n)) { Construct(n, NOTYPE); return; }
        if (Quiet(n)) return;
        if (auto x = Is<Call>(n)) { CallOf(x); return; }
        Own(n);
    }

    void Declaration(VarDecl *x) {
        if (x->names.size() > 1 && x->inits.size() == 1) {
            auto c = Is<Call>(x->inits[0]);
            if (!c) Wrong("several names for what is no call", x->line);
            auto vs = CallOf(c);
            for (size_t i = 0; i < vs.size(); i++)
                Store(x->defs[i], Fit(vs[i], TypeOf(x->defs[i]->type, x->line), x->line), x->line);
            return;
        }
        for (size_t i = 0; i < x->defs.size(); i++) {
            auto t = TypeOf(x->defs[i]->type, x->line);
            if (i < x->inits.size()) Store(x->defs[i], Value(x->inits[i], t), x->line);
            else NewStorage(x->defs[i], t, x->line);
        }
    }

    Place PlaceOf(Node *n) {
        auto id = Is<Ident>(n);
        if (!id) throw NotCovered { Is<Dot>(n) ? "a struct" : "an array", n->line };
        auto &home = HomeOf(id->vdef, n->line);
        if (home.storage < 0) Wrong(cat("an assignment to ", id->name, ", which is a value"), n->line);
        return { false, home.storage, {} };
    }

    void Assignment(Assign *x) {
        if (x->pointee || x->op == T_DOTASSIGN) throw NotCovered { "a reference", x->line };
        if (x->op != T_ASSIGN) {
            auto op = OpOf(x->op);
            return Update(x->lval, op, [&](TypeId t) { return Right(op, x->rhs, t); }, x->line);
        }
        auto p = PlaceOf(x->lval);
        Do(OP_STORE, { p, Value(x->rhs, fn.storage[p.base].type) }, x->line);
    }

    // The old value is read before what changes it is computed.
    template<typename F> void Update(Node *lval, OpKind op, F with, Line l) {
        auto p = PlaceOf(lval);
        auto old = Give(OP_LOAD, { p }, l);
        auto by = with(TypeOf(old));
        Do(OP_STORE, { p, Compute(op, old, by, l) }, l);
    }

    [[noreturn]] void Return(goose::Return *x) {
        if (x->finishes) throw NotCovered { "a coroutine", x->line };
        if (x->targetspec ? x->targetspec != spec : x->target != spec->sf) throw NotCovered { "a return from another function", x->line };
        vector<Operand> args;
        auto c = x->vals.size() == 1 && fn.results.size() > 1 ? Is<Call>(x->vals[0]) : nullptr;
        if (c) {
            auto vs = CallOf(c);
            for (size_t i = 0; i < vs.size(); i++) args.push_back(Fit(vs[i], fn.results[i], x->line));
        } else {
            for (size_t i = 0; i < x->vals.size(); i++)
                args.push_back(Value(x->vals[i], i < fn.results.size() ? fn.results[i] : NOTYPE));
        }
        End(OP_RETURN, std::move(args), x->line);
    }

    void For(ForLoop *x) {
        if (x->par) throw NotCovered { "a parallel loop", x->line };
        if (x->iterkind != IK_RANGE && x->iterkind != IK_COUNT) throw NotCovered { "an array", x->line };
        auto r = Is<RangeExpr>(x->iter);
        auto t = TypeOf(x->iter->exprtype, x->line);
        auto lo = r ? Value(r->lo, t) : m.Immediate(t, 0);
        auto hi = Value(r ? r->hi : x->iter, t);
        auto binds = TypeOf(x->vdef->type, x->line);
        auto Body = [&](Val i, Val k) {
            // `for i: u8 in 0..256` counts in an i64.
            Bind(x->vdef, binds == t ? i : Give(OP_WRAP, { i }, x->line, binds), x->line);
            if (x->idxdef) Bind(x->idxdef, k, x->line);
            Contents(x->body, NOTYPE);
        };
        if (!x->idxdef) {
            auto i = NewValue(x->vdef->name, t);
            Leavable(Target::LOOP, OP_COUNT, x, NOTYPE, [&] { Body(i, {}); }, { lo, hi }, { i.id });
            return;
        }
        // How far apart the ends are may not fit an i64, but does fit a u64.
        auto u64 = m.Int(64, false);
        auto o = Start(OP_IF, { Give(OP_LT, { lo, hi }, x->line) }, x->line);
        o.blocks.push_back(In([&] {
            auto from = Give(OP_WRAP, { lo }, x->line, u64), end = Give(OP_WRAP, { hi }, x->line, u64);
            auto far = Give(OP_SUB, { end, from }, x->line);
            auto u = NewValue("u", u64);
            Leavable(Target::LOOP, OP_COUNT, x, NOTYPE, [&] {
                auto k = Give(OP_WRAP, { u }, x->line, m.I64());
                auto i = Give(OP_WRAP, { Give(OP_ADD, { from, u }, x->line) }, x->line, t);
                Body(i, k);
            }, { m.Immediate(u64, 0), far }, { u.id });
        }));
        o.blocks.push_back(In([] {}));
        Put(std::move(o), true, NOTYPE, x->line);
    }
};

}  // namespace goose::hir
