// Goose IR — C from MIR: the body of one function after the other, with the names of
// src/runtime/runtime.h. What the operations do is said here. What is around a body comes
// from an Around, of which there are two: a program from its module alone (whole.h), and
// functions between those of the compiler's own generator (mixed.h), which then says how both
// kinds call each other.
#pragma once
#include "plan.h"
#include "fold.h"

namespace goose::hir {

// C has values of up to this many bytes. An array that is larger is only storage.
constexpr int64_t LARGEST_VALUE = 4096;

struct Around {
    string &body;               // The C of the function so far,
    int &ind;                   // and how far in the next line is.
    vector<string> &restores;   // What has to be done wherever the function is left.
    // Whether functions of the other generator are there, too. Then the top of a stack need not be where an
    // array ends, and it is set anew. Otherwise that is wrong, and a build with GS_CHECK_TOPS finds it.
    const bool mixed;
    bool elide = true;          // Whether arrays of a fixed size may be used where they are (inplace.h).

    Around(string &_body, int &_ind, vector<string> &_restores, bool _mixed) : body(_body), ind(_ind), restores(_restores), mixed(_mixed) {}
    virtual ~Around() = default;

    // ---- Names ----
    virtual string Fresh() = 0;                         // A variable's,
    virtual string Label() = 0;                         // a label's,
    virtual string Local(const string &name) = 0;       // and that of a variable which has this name in the module.
    virtual string Param(int nth) = 0;                  // A parameter's. If it comes by a pointer, that one's.
    // Of storage that the function is handed, by its number in Function::with, and of the pointer to its stack.
    struct Handed { string x, stack; };
    virtual Handed With(int nth) = 0;
    virtual Handed Global(int) { return {}; }           // The same of one. Only a whole program has them.
    virtual string Stack(int num) = 0;                  // A pointer to the function's data stack with this number.

    // ---- What stands outside of functions ----
    virtual string Type(TypeId t) = 0;                  // An array that grows is a gs_rhdr, and a reference to one a gs_rref.
    virtual string Bytes(const string &text) = 0;       // A pointer to these bytes.
    virtual string Where(int pos) = 0;                  // Two arguments, the file and the line, for a message.

    // ---- Functions, by their numbers in the module ----
    virtual int Own(int function) = 0;                  // Plan::Of::own.
    virtual bool Lent(int param) = 0;                   // Whether this function may be handed the caller's own array.
    virtual bool Keeps(int function, int param) = 0;    // Whether one leaves an array as it is that it is handed.
    // What a function takes in C, in this order: a parameter, or storage that it is handed.
    struct Takes { bool with; int nth; };
    virtual vector<Takes> Order(int function) = 0;
    virtual void Push(vector<string> &args, TypeId t, const string &x) = 0;     // A parameter by value.
    // The call, with what else the function takes. `free`: the first stack that it may use. `own`: what gets the
    // value that it gives. Then, if `check`, what follows if a `return … from` has left it, which Check prints as well.
    virtual void Invoke(int function, vector<string> &args, int free, int pos, string &own, bool check) = 0;
    virtual void Check(int function) = 0;
    // Where a `return … from` goes to: the number of that function in gs_rf, and of each of its results, whether it
    // is an array that grows. Those that can leave a call are in the order of these numbers.
    struct Goal { int id; vector<bool> grows; };
    virtual Goal To(int function) = 0;
    virtual vector<Goal> Leaving(int function) = 0;
    virtual void Declare(const Goal &to) = 0;           // The variables that its results are in on the way.
    virtual void Leave(int id) = 0;                     // Goes there.

    // ---- What is not printed, and why, or "" ----
    virtual string Refuses(int stacks) = 0;             // This function, which uses so many data stacks,
    virtual string RefusesCall(int function) = 0;       // a call of one, or this function, for what it is handed,
    virtual string RefusesType(TypeId t) = 0;           // and a type.
};

// ---- Text ----

inline string Suffix(const Type &t) { return cat(t.sign ? "i" : "u", (int)t.bits); }
inline string IntType(const Type &t) { return cat(t.bits > 8 ? "gs_" : t.sign ? "int" : "uint", t.bits > 8 ? Suffix(t) : "8_t"); }
// What it holds, as i64. For a u64 that is not all.
inline pair<int64_t, int64_t> RangeOf(const Type &t) {
    if (t.bits == 64) return { t.sign ? INT64_MIN : 0, INT64_MAX };
    return { t.sign ? -(INT64_C(1) << (t.bits - 1)) : 0, (INT64_C(1) << (t.bits - t.sign)) - 1 };
}

// C has no negative constants, and the two smallest have no positive one of their type.
inline string IntText(int64_t v) {
    if (v == INT64_MIN) return "(-9223372036854775807LL - 1)";
    if (v == INT32_MIN) return "(-2147483647 - 1)";
    return cat(v, v > INT32_MAX || v < INT32_MIN ? "LL" : "");
}

// Bytes as a string of C. Always with three digits, so that no digit behind one can belong to it. MSVC has
// at most 16380 bytes in one, so a long one is in pieces, a line or 4000 bytes each.
inline string StringText(const string &v) {
    string s = "\"";
    size_t piece = 0;
    for (size_t i = 0; i < v.size(); i++) {
        auto c = v[i];
        auto u = (uint8_t)c;
        if (c == '"' || c == '\\' || (c == '?' && i && v[i - 1] == '?')) s += '\\';     // ?? can begin a trigraph.
        if (u >= 32 && u < 127) s += c;
        else for (s += '\\'; auto shift : { 6, 3, 0 }) s += (char)('0' + (u >> shift & 7));
        if (v.size() > 4000 && (c == '\n' || ++piece == 4000) && i + 1 < v.size()) {
            s += "\"\n    \"";
            piece = 0;
        }
    }
    return s + '"';
}

// A quotient. clang leaves out a check before one that it finds twice, so it is hidden there unless the
// divisor is a constant (GS_DIVQ in runtime.h).
inline string Quotient(const string &type, const string &q, const string &by) {
    auto constant = by.find_first_not_of("0123456789UL", by.starts_with("-")) == string::npos;
    return constant ? q : cat("GS_DIVQ(", type, ", ", q, ")");
}

// ---- A function --------------------------------------------------------------

struct ToC {
    Around &env;
    const Module &m;
    int index;
    const Function &f;

    ToC(Around &_env, const Module &_m, int _index) : env(_env), m(_m), index(_index), f(_m.functions[_index]) {}

    template<typename... Ts> void L(const Ts &...args) {
        env.body.append((size_t)env.ind * 4, ' ');
        Append(env.body, args..., "\n");
    }

    // ---- What is not printed yet -------------------------------------------

    // Why there is no C for it, or "". Nothing is written or noted before this has said "", and
    // then nothing can be in the way.
    string Why() {
        stack.assign(f.storage.size(), -1);
        FindStacks(f.body);
        if (auto why = env.Refuses(nstacks); !why.empty()) return why;
        for (auto &v : f.values) if (auto why = Why(v.type); !why.empty()) return cat("a value of type ", why);
        for (size_t i = 0; i < f.storage.size(); i++) {
            // Of the caller's, and where it has its place on a data stack, only what is in it matters.
            auto &s = f.storage[i];
            auto grows = Grows(s.type);
            if (auto why = Why(grows ? m.types[s.type].sub : s.type, s.kind == L_LOCAL && stack[i] < 0 && !f.cycle); !why.empty()) return cat("storage of type ", why);
        }
        if (auto why = Results(f); !why.empty()) return why;
        auto why = env.RefusesCall(index);
        return why.empty() ? Why(f.body) : why;
    }
    string Results(const Function &of) {
        for (auto r : of.results) if (auto why = Why(Grows(r) ? m.types[r].sub : r); !why.empty()) return cat("a result of type ", why);
        return "";
    }

    bool Grows(TypeId t) const { return m.types[t].kind == T_GROW; }

    // Of each storage, the number of the data stack that it has its place on, or -1. And how
    // many the function uses.
    vector<int> stack;
    int nstacks = 0;
    void FindStacks(const Block &b) {
        for (auto &o : b.ops) {
            if (o.kind == OP_TAKE) stack[get<StorageRef>(o.args[0]).id] = o.num;
            if (o.kind == OP_TAKE || o.kind == OP_PRINT) nstacks = max(nstacks, o.num + 1);
            auto p = Info(o.kind).Has('R') && !o.args.empty() ? get_if<Place>(&o.args[0]) : nullptr;
            auto l = o.kind == OP_BUILD_INIT ? get<StorageRef>(o.args[0]).id : p && !p->onvalue && p->steps.empty() ? p->base : -1;
            if (o.kind == OP_PRINT || (l >= 0 && stack[l] >= 0)) mine.insert(o.blocks[0].sink);
            for (auto &inner : o.blocks) {
                if (!inner.ops.empty() && inner.ops[0].kind == OP_ASIDE) nstacks = max(nstacks, inner.ops[0].num + (int)Brings(o));
                FindStacks(inner);
            }
        }
    }

    // What of a type is in the way. `whole`: there are values of it, or local storage.
    string Why(TypeId ty, bool whole = true) {
        auto &t = m.types[ty];
        if (t.kind == T_GROW) return "an array that grows";
        // In C, a T[0] has room for one element.
        if (whole && t.kind == T_FIXED && (m.RoomOf(ty).size > LARGEST_VALUE || (!t.count && m.RoomOf(t.sub).size > LARGEST_VALUE))) return "a large array";
        return env.RefusesType(ty);
    }

    set<int> fixed;             // The sinks of an array of a fixed size.

    string Why(const Block &b) {
        for (auto &o : b.ops) {
            switch (o.kind) {
                case OP_LOCAL: case OP_LOAD: case OP_STORE: case OP_STORE_INIT: case OP_REF: case OP_LEN: case OP_SLICE: case OP_TEXT:
                case OP_TAKE: case OP_TAKE_RESULT: case OP_GIVE: case OP_KEEP_RESULT: case OP_PUSH: case OP_POP: case OP_TRUNCATE:
                case OP_BUILD_INIT: case OP_BUILD_ASSIGN: case OP_BUILD_APPEND: case OP_BUILD_RESULT: case OP_WRITE: case OP_COPY:
                case OP_PRINT: case OP_RENDER:
                case OP_CHECK_BOUNDS: case OP_CHECK_SLICE: case OP_CHECK_POP: case OP_CHECK_POP_N: case OP_CHECK_RESIZE: case OP_CHECK_SHRINK:
                case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
                case OP_AND: case OP_OR: case OP_XOR: case OP_SHL: case OP_SHR:
                case OP_NEG: case OP_INV: case OP_NOT:
                case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
                case OP_CONV: case OP_WRAP: case OP_CHECK_DIVISOR: case OP_CHECK_ASSERT:
                case OP_IF: case OP_SCOPE: case OP_BLOCK: case OP_LOOP: case OP_COUNT: case OP_FOR: case OP_FOR_REF:
                case OP_PRODUCE: case OP_BREAK: case OP_CONTINUE: case OP_ABORT: case OP_EXIT: case OP_UNREACHABLE:
                    break;
                case OP_RETURN: case OP_DROP: case OP_ASIDE: case OP_LEAVE:
                    break;
                case OP_RETURN_FROM:
                    if (auto why = Results(m.functions[o.callee]); !why.empty()) return why;
                    break;
                case OP_CALL:
                    if (auto why = env.RefusesCall(o.callee); !why.empty()) return why;
                    for (auto &a : o.args) if (auto to = get_if<SinkRef>(&a); to && fixed.count(to->id)) return "a call into an array of a fixed size";
                    break;
                default:
                    return Info(o.kind).name;
            }
            if (o.kind == OP_BUILD_INIT && m.types[f.storage[get<StorageRef>(o.args[0]).id].type].kind == T_FIXED) fixed.insert(o.blocks[0].sink);
            for (auto &inner : o.blocks) if (auto why = Why(inner); !why.empty()) return why;
        }
        return "";
    }

    // Those that a `return … from` can bring arrays to, out of this operation.
    vector<Around::Goal> Bringing(const Op &o) const {
        if (o.kind == OP_RETURN_FROM) return { env.To(o.callee) };
        auto all = env.Leaving(o.callee);
        erase_if(all, [](auto &to) { return !Arrays(to); });
        return all;
    }
    static size_t Arrays(const Around::Goal &to) { return (size_t)count(to.grows.begin(), to.grows.end(), true); }
    // And how many at once.
    size_t Brings(const Op &o) const {
        size_t n = 0;
        for (auto &to : Bringing(o)) n = max(n, Arrays(to));
        return n;
    }

    // Whether what is done has only to do with stacks of this function's own.
    bool Apart(const Block &b) const {
        return all_of(b.ops.begin(), b.ops.end(), [&](auto &o) {
            if (o.kind == OP_DROP) return mine.count(get<SinkRef>(o.args[0]).id) > 0;
            return o.kind == OP_LEAVE || (o.kind == OP_GIVE && stack[get<StorageRef>(o.args[0]).id] >= 0);
        });
    }
    set<int> mine;              // The sinks of what is on one of these.
    // Whether the function has nothing to do with arrays that grow, but for those that it brings to
    // another one: it has none itself, is handed none, and gives none.
    bool Alone() const {
        auto Within = [&](TypeId ty) { for (; ty >= 0; ty = m.types[ty].sub) if (Grows(ty)) return true; return false; };
        return none_of(f.storage.begin(), f.storage.end(), [&](auto &l) { return Within(l.type); }) &&
               none_of(f.values.begin(), f.values.end(), [&](auto &v) { return Within(v.type); }) && none_of(f.results.begin(), f.results.end(), Within);
    }

    // ---- Names --------------------------------------------------------------

    vector<string> values, places;      // Each value, and each storage as what can be assigned to.
    vector<string> stacks;              // Of each storage that grows, a pointer to its data stack.
    vector<string> vars;                // The variable of each storage.
    vector<string> ours;                // Pointers to the function's own data stacks.

    // What a region builds. In a T[n], where the next element comes. A T[>..] has them at the
    // top of its stack. `result`: which one of this function it is, or -1. `start`: where it
    // begins there, if that is needed. What is appended has a place only once there is
    // something of it, and `begun` is whether that is so here.
    enum Begun { YES, NO, PERHAPS };
    struct Sink { TypeId elem; string x, at, stack; int result = -1; string start = {}; Begun begun = YES; };
    vector<Sink> sinks;
    set<int> dropped;                   // Those that an exit gives up.
    vector<int> begun;                  // Those of which that has changed, in this order.
    vector<const Op *> regions;         // Around this one, and the returns.

    struct Target {
        const Op *op = nullptr;
        string out, again;              // Its labels, if something goes there.
    };
    vector<Target> labels;

    string Of(const Operand &o) const {
        auto &v = get<Val>(o);
        if (!v.Immediate()) return values[v.id];
        auto &t = m.types[v.type];
        return t.kind == T_INT && t.bits == 64 && !t.sign ? cat(v.bits, "ULL") : IntText((int64_t)v.bits);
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
        auto spot = p.onvalue ? Spot { values[p.base], f.values[p.base].type, "" } : Whole(p.base);
        for (auto &s : p.steps) {
            if (stored && s.kind == S_INDEX && m.types[spot.type].kind == T_SLICE) {
                auto start = Temp(env.Type(m.types[spot.type].sub) + " *");
                L(start, " = ", Start(spot), ";");
                spot = { cat(start, "[", Of(s.index), "]"), m.types[spot.type].sub, "" };
            } else {
                spot = s.kind == S_DEREF ? Behind(spot) : Element(spot, Of(s.index));
            }
        }
        return spot;
    }

    Spot Behind(const Spot &r) const {
        auto to = m.types[r.type].sub;
        if (Grows(to)) return { cat("(*", r.x, ".hdr)"), to, cat(r.x, ".stk") };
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
        return i.kind == T_GROW ? cat("((", env.Type(i.sub), " *)", a.x, ".base)") : cat(a.x, i.kind == T_SLICE ? ".data" : ".e");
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
        if (Grows(a.type)) L(to, ".hdr = ", Address(a.x), "; ", to, ".stk = ", a.stack, ";");
        else L(to, " = ", Address(a.x), ";");
    }

    // Its body, in env.body, without the declarations of its variables, which it gives.
    string Body() {
        values.resize(f.values.size());
        places.resize(f.storage.size());
        stacks.resize(f.storage.size());
        vars.resize(f.storage.size());
        ours.resize(nstacks);
        labels.resize(f.labels.size());
        sinks.resize(f.sinks.size());
        for (size_t i = 0; i < f.with.size(); i++) {
            auto [x, stk] = env.With((int)i);
            places[f.with[i]] = f.storage[f.with[i]].kind == L_OWNED ? x : cat("(*", x, ")");
            stacks[f.with[i]] = stk;
        }
        for (size_t i = 0; i < f.storage.size(); i++) {
            if (f.storage[i].kind != L_GLOBAL) continue;
            auto [x, stk] = env.Global(f.storage[i].global);
            places[i] = x;
            stacks[i] = stk;
        }
        for (size_t i = 0; i < f.params.size(); i++) {
            auto name = env.Param((int)i);
            values[f.params[i]] = ByPointer(m, f.values[f.params[i]].type) ? cat("(*", name, ")") : name;
        }
        Find(f.body);
        place = make_unique<InPlace>(m, f, env.elide);
        folds = make_unique<Folds>(m, f, *place);
        last.resize(f.values.size());
        deep.resize(f.values.size());
        own.resize(f.values.size());
        LastUses(f.body);
        for (size_t i = 0; i < last.size(); i++) if (last[i]) done[last[i]].push_back((int)i);
        Receive();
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

    unique_ptr<InPlace> place;
    unique_ptr<Folds> folds;
    vector<int> waiting;                        // Whose variables are in an expression that is not printed yet. So nothing else gets them before.

    // Whether some storage is where the caller has put a parameter. If the function leaves that as it is, it
    // can be the caller's own array, and also what another parameter is. Then it must not be written here
    // either, and nobody may be able to tell.
    bool Handed(int id) const {
        auto n = place->param[id];
        return n >= 0 && ((!place->written[id] && place->Alone(id)) || !env.Lent(n));
    }

    // Where the caller wants this value of a call, if that is all that it is for, or "".
    string Given(int v) const {
        auto it = place->gives.find(v);
        return it == place->gives.end() || it->second == env.Own(index) ? "" : cat("(*gs_r", it->second, ")");
    }

    static string Kind(bool stored, const string &ct) { return stored ? "@" + ct : ct; }
    string Variable(const string &name, const string &ct, bool stored) {
        if (auto &some = unused[Kind(stored, ct)]; !some.empty()) {
            auto x = some.back();
            some.pop_back();
            return x;
        }
        auto x = name.empty() ? env.Fresh() : env.Local(name.substr(0, name.find('#')));
        Append(decls, "    ", ct, " ", x, ";\n");
        return x;
    }
    void Define(int v) {
        if (!values[v].empty()) return;
        values[v] = Variable(f.values[v].name, env.Type(f.values[v].type), false);
        own[v] = true;
    }
    string Temp(const string &ct) { return temps.emplace_back(ct, Variable("", ct, false)).second; }

    // Variables for what an operation gives, where it needs any. What is another name for some storage has none.
    void Results(const Op &o) {
        if (!folds->Has(o)) for (auto v : o.results) if (!place->loads.count(v) && !place->lands.count(v) && Given(v).empty()) Define(v);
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
        auto nbegun = begun.size();
        // A loop comes back here once there is something.
        if (around && Loops(*around)) for (auto r : regions) if (auto s = r->blocks[0].sink; s >= 0 && sinks[s].begun == NO) sinks[s].begun = PERHAPS;
        for (auto &o : b.ops) {
            // No result has the variable of an operand: both can be in use at once.
            auto folded = folds->Has(o);
            Results(o);
            auto ntemps = temps.size();
            Do(o, around);
            for (; temps.size() > ntemps; temps.pop_back()) unused[temps.back().first].push_back(temps.back().second);
            if (auto it = done.find(&o); it != done.end())
                for (auto v : it->second) if (own[v]) waiting.push_back(v);
            if (folded) continue;
            for (auto v : waiting) unused[env.Type(f.values[v].type)].push_back(values[v]);
            waiting.clear();
        }
        // Other blocks than these need not have been gone through.
        if (around && !Info(around->kind).Has('R') && around->kind != OP_SCOPE)
            for (; begun.size() > nbegun; begun.pop_back()) sinks[begun.back()].begun = PERHAPS;
        for (auto &o : b.ops)
            if (o.kind == OP_LOCAL) {
                auto id = get<StorageRef>(o.args[0]).id;
                if (!vars[id].empty()) unused[Kind(true, StoredCType(id))].push_back(vars[id]);
            }
    }

    // That of the variable of some storage. A T[n] on a data stack has a pointer to it.
    string StoredCType(int id) {
        auto ty = f.storage[id].type;
        return Grows(ty) ? "gs_rhdr" : stack[id] >= 0 ? env.Type(ty) + " *" : env.Type(ty);
    }

    void Inside(const Block &b, const Op *around) {
        env.ind++;
        Walk(b, around);
        env.ind--;
    }

    set<const Op *> popped, resized;            // The `truncate`s that `pop_n` and `resize` are made of.
    void Find(const Block &b) {
        for (auto &o : b.ops) {
            auto After = [&](OpKind one, OpKind two) { return &o - b.ops.data() > 1 && (&o)[-2].kind == one && (&o)[-1].kind == two; };
            if (o.kind == OP_DROP) dropped.insert(get<SinkRef>(o.args[0]).id);
            if (o.kind == OP_TRUNCATE && After(OP_CHECK_POP_N, OP_SUB)) popped.insert(&o);
            if (o.kind == OP_TRUNCATE && After(OP_CHECK_RESIZE, OP_CHECK_SHRINK)) resized.insert(&o);
            if (o.kind == OP_IF && After(OP_CHECK_RESIZE, OP_GT)) resized.insert(&o.blocks[1].ops[0]);
            for (auto &inner : o.blocks) Find(inner);
        }
    }

    // Before something is written at the top of its stack.
    Sink &To(const Operand &a) {
        auto &to = sinks[get<SinkRef>(a).id];
        if (to.begun != YES) {
            L(to.begun == NO ? "" : cat("if (!", to.start, ") "), to.start, " = ", to.stack, "->top;");
            to.begun = YES;
            begun.push_back(get<SinkRef>(a).id);
        }
        return to;
    }

    // What a region builds. If one around it builds the same, it takes the place of that, which
    // is not needed any more.
    void Build(const Op &o) {
        regions.push_back(&o);
        Walk(o.blocks[0], &o);
        regions.pop_back();
    }
    bool Within(const Op &o) const {
        for (auto i = regions.size(); i-- > 0;) {
            auto &r = *regions[i];
            if (r.kind == o.kind && (o.kind == OP_BUILD_RESULT ? r.num == o.num : r.args == o.args)) return true;
            if ((r.kind == OP_RETURN || r.kind == OP_RETURN_FROM) && o.kind == OP_BUILD_RESULT) break;
        }
        return false;
    }

    void Label(const string &name) { if (!name.empty()) L(name, ":;"); }
    string Goto(string &name) {
        if (name.empty()) name = env.Label();
        return cat("goto ", name, ";");
    }

    void Do(const Op &o, const Op *around) {
        auto Loc = [&] { return env.Where(o.pos); };
        auto Gives = [&](const string &x) {
            auto v = o.results[0];
            if (folds->names.count(v)) values[v] = x;
            else if (folds->folds.count(v)) values[v] = cat("(", x, ")");
            else L(values[v], " = ", x, ";");
        };
        auto A = [&](size_t i) { return Of(o.args[i]); };
        // One of the helpers for arithmetic. Of a signed type, it is told where it is.
        auto Helper = [&](const char *name, const string &args) {
            auto &t = m.types[TypeOf(o.args[0])];
            Gives(cat("gs_", name, "_", Suffix(t), "(", args, t.sign ? cat(", ", Loc()) : "", ")"));
        };
        auto Compare = [&](const char *with) { Gives(cat("(uint8_t)(", A(0), " ", with, " ", A(1), ")")); };
        auto Bits = [&](const char *with) { Gives(cat("(", env.Type(TypeOf(o.args[0])), ")(", A(0), " ", with, " ", A(1), ")")); };
        auto Given = [&](const Op &to) { if (!to.results.empty() && values[to.results[0]] != A(0)) L(values[to.results[0]], " = ", A(0), ";"); };
        auto Named = [&] { return o.label < 0 ? nullptr : &labels[o.label]; };

        switch (o.kind) {
            case OP_LOCAL: {
                auto id = get<StorageRef>(o.args[0]).id;
                if (!vars[id].empty()) break;           // A call has needed it already.
                if (Handed(id)) { places[id] = values[f.params[place->param[id]]]; break; }
                auto &x = vars[id] = Variable(f.storage[id].name, StoredCType(id), true);
                places[id] = stack[id] >= 0 && !Grows(f.storage[id].type) ? cat("(*", x, ")") : x;
                break;
            }
            case OP_TAKE: {
                auto id = get<StorageRef>(o.args[0]).id;
                auto &s = stacks[id] = Ours(o.num);
                if (Grows(f.storage[id].type)) { L(vars[id], ".base = ", s, "->top;"); break; }
                // It may never be written as a whole. So its last byte is read, too, or nothing would show that the stack is full.
                auto &x = vars[id], size = "sizeof *" + x;
                L(x, " = (", env.Type(f.storage[id].type), " *)", s, "->top;");
                if (SizeOf(f.storage[id].type) > LEAST_GAP) Reach(x, size);
                L(Touch(x, size));
                L(s, "->top += ", size, ";");
                break;
            }
            case OP_TAKE_RESULT: {
                auto id = get<StorageRef>(o.args[0]).id;
                auto &s = stacks[id] = cat("gs_dst", o.num);
                L(vars[id], ".base = ", s, "->top;");
                break;
            }
            // Its elements are there already.
            case OP_KEEP_RESULT: L(counts[o.num], " = ", vars[get<StorageRef>(o.args[0]).id], ".len;"); break;
            case OP_GIVE: {
                auto id = get<StorageRef>(o.args[0]).id;
                L(stacks[id], "->top = ", Grows(f.storage[id].type) ? vars[id] + ".base" : "(uint8_t *)" + vars[id], ";");
                break;
            }
            case OP_LOAD:
                if (place->loads.count(o.results[0])) values[o.results[0]] = At(o.args[0]).x;
                else Gives(At(o.args[0]).x);
                break;
            case OP_STORE: case OP_STORE_INIT: {
                if (place->done.count(&o)) break;
                if (place->holds.count(&o) && Handed(get<Place>(o.args[0]).base)) break;
                auto to = At(o.args[0], true).x;
                L(to, " = ", A(1), ";");
                break;
            }
            case OP_REF: Refer(values[o.results[0]], At(o.args[0])); break;
            case OP_LEN: Gives(LenOf(At(o.args[0]))); break;
            case OP_SLICE: {
                auto &x = values[o.results[0]];
                auto start = Start(At(o.args[0])), from = A(1);
                L(x, ".data = ", from == "0" ? start : cat(from, " ? ", start, " + ", from, " : ", start), "; ", x, ".len = ", A(2), " - ", from, ";");
                break;
            }
            case OP_TEXT: {
                auto &x = values[o.results[0]];
                auto &s = get<Text>(o.args[0]).s;
                L(x, ".data = ", env.Bytes(s), "; ", x, ".len = ", s.size(), ";");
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
            case OP_INV: Gives(cat("(", env.Type(TypeOf(o.args[0])), ")(~", A(0), ")")); break;
            case OP_SHL: case OP_SHR:
                Gives(cat("gs_", Info(o.kind).name, "_", Suffix(m.types[TypeOf(o.args[0])]), "(", A(0), ", (int64_t)(", A(1), "))"));
                break;
            case OP_NOT: Gives(cat("(uint8_t)(!", A(0), ")")); break;
            case OP_EQ: Gives(cat("(uint8_t)", Same(TypeOf(o.args[0]), A(0), A(1)))); break;
            case OP_NE: Gives(cat("(uint8_t)!", Same(TypeOf(o.args[0]), A(0), A(1)))); break;
            case OP_LT: Compare("<"); break;
            case OP_LE: Compare("<="); break;
            case OP_GT: Compare(">"); break;
            case OP_GE: Compare(">="); break;
            case OP_CONV: Gives(Convert(o, A(0), Loc())); break;
            case OP_WRAP: Gives(cat("(", env.Type(o.type), ")(", A(0), ")")); break;

            case OP_CHECK_BOUNDS: L("if ((uint64_t)", A(0), " >= (uint64_t)", A(1), ") gs_idxfail(", A(0), ", ", A(1), ", ", Loc(), ");"); break;
            case OP_CHECK_SLICE:
                // Of `x[n..]`, the end is the length. A C compiler warns of what is compared with itself.
                L("if (", A(0), " < 0 || ", A(1), " < ", A(0), A(1) == A(2) ? "" : cat(" || ", A(1), " > ", A(2)), ") gs_abort(GS_E_SLICE, ", Loc(), ");");
                break;
            case OP_CHECK_DIVISOR: L("if (", A(0), " == 0) gs_divfail(", Loc(), ");"); break;
            case OP_CHECK_ASSERT: L("if (!", A(0), ") gs_abort(GS_E_ASSERT, ", Loc(), ");"); break;
            case OP_CHECK_POP: L("if (", A(0), " <= 0) gs_abort(GS_E_POP, ", Loc(), ");"); break;
            case OP_CHECK_POP_N: L("if ((uint64_t)", A(0), " > (uint64_t)", A(1), ") gs_abort(GS_E_POPN, ", Loc(), ");"); break;
            case OP_CHECK_RESIZE: L("if (", A(0), " < 0) gs_abort(GS_E_RESIZENEG, ", Loc(), ");"); break;
            case OP_CHECK_SHRINK: L("if (", A(0), " > ", A(1), ") gs_abort(GS_E_RESIZEFILL, ", Loc(), ");"); break;

            case OP_PUSH: {
                auto a = At(o.args[0]);
                Raise(a.stack, m.types[a.type].sub, A(1));
                L(a.x, ".len++;");
                // Where it was written: something else can lie behind the array.
                if (!o.results.empty()) Refer(values[o.results[0]], { cat("((", env.Type(m.types[a.type].sub), " *)", a.stack, "->top)[-1]"), m.types[a.type].sub, "" });
                break;
            }
            case OP_POP: {
                auto a = At(o.args[0]);
                auto elem = m.types[a.type].sub;
                L(a.x, ".len--;");
                L(a.stack, "->top -= ", SizeOf(elem), ";");
                if (!o.results.empty()) Gives(cat("*(", env.Type(elem), " *)", a.stack, "->top"));
                break;
            }
            case OP_TRUNCATE: {
                auto a = At(o.args[0]);
                auto size = SizeOf(m.types[a.type].sub);
                // Something else can lie behind the array, also by a mistake of the other generator. What
                // happens to that is the same here as there: `pop_n` takes away as much as it says, and
                // `resize` does nothing if the length is that already.
                if (popped.count(&o)) L(a.stack, "->top -= (", a.x, ".len - ", A(1), ") * ", size, ";");
                else L(resized.count(&o) ? cat("if (", a.x, ".len > ", A(1), ") ") : "", a.stack, "->top = ", a.x, ".base + ", A(1), " * ", size, ";");
                L(a.x, ".len = ", A(1), ";");
                break;
            }

            case OP_BUILD_INIT:
            case OP_BUILD_ASSIGN:
            case OP_BUILD_APPEND: {
                auto a = o.kind == OP_BUILD_INIT ? Whole(get<StorageRef>(o.args[0]).id) : At(o.args[0]);
                auto elem = m.types[a.type].sub;
                auto &to = sinks[o.blocks[0].sink];
                if (Grows(a.type)) {
                    to = { elem, a.x, "", a.stack };
                    if (o.kind == OP_BUILD_APPEND) {
                        to.begun = NO;
                        L(to.start = Temp("uint8_t *"), " = NULL;");
                        Build(o);
                        // Only what was written: something else can lie behind the array, as above.
                        if (to.begun != NO)
                            L(to.begun == YES ? "" : cat("if (", to.start, ") "), a.x, ".len += (", env.Type(elem), " *)", a.stack, "->top - (", env.Type(elem), " *)", to.start, ";");
                        break;
                    }
                    // Nobody looks at it before its end, unless that does not come.
                    if (dropped.count(o.blocks[0].sink)) L(a.x, ".len = 0;");
                    if (o.kind == OP_BUILD_ASSIGN || Within(o)) L(a.stack, "->top = ", a.x, ".base;");
                    Build(o);
                    L(a.x, ".len = (", env.Type(elem), " *)", a.stack, "->top - ", Start(a), ";");
                    break;
                }
                to = { elem, a.x, Temp("int64_t"), "" };
                // C gives a T[0] an element, which is copied with it.
                if (HasEmpty(a.type)) L("memset(&", a.x, ", 0, sizeof ", a.x, ");");
                L(to.at, " = 0;");
                Build(o);
                break;
            }
            case OP_BUILD_RESULT: {
                auto elem = m.types[returned->results[o.num]].sub;
                auto stk = dests[o.num], start = starts[o.num];
                sinks[o.blocks[0].sink] = { elem, "", "", stk, o.num, start };
                if (tail) { Walk(o.blocks[0], &o); break; }
                // One further in takes the place of that around it.
                if (Within(o)) L(stk, "->top = ", start, ";");
                else L(start, " = ", stk, "->top;");
                Build(o);
                L(counts[o.num], " = (", env.Type(elem), " *)", stk, "->top - (", env.Type(elem), " *)", start, ";");
                break;
            }
            case OP_WRITE: {
                auto &to = To(o.args[0]);
                if (to.at.empty()) Raise(to.stack, to.elem, A(1));
                else L(to.x, ".e[", to.at, "++] = ", A(1), ";");
                break;
            }
            case OP_COPY: {
                auto &to = To(o.args[0]);
                auto from = At(o.args[1]);
                // That of a T[n] can be more than an int has.
                auto fixed = m.types[from.type].kind == T_FIXED;
                auto size = fixed ? cat(m.types[from.type].count * SizeOf(to.elem)) : cat(LenOf(from), " * ", SizeOf(to.elem));
                if (to.at.empty() && (!fixed || SizeOf(from.type) > LEAST_GAP)) Reach(to.stack + "->top", cat("(uint64_t)(", size, ")"));
                L("gs_memcpy(", to.at.empty() ? to.stack + "->top" : cat(to.x, ".e + ", to.at), ", ", Start(from), ", (size_t)(", size, "));");
                if (to.at.empty()) L(to.stack, "->top += ", size, ";");
                else L(to.at, " += ", LenOf(from), ";");
                break;
            }

            // The text of one line, and nothing else, is on its stack.
            case OP_PRINT: {
                auto s = Ours(o.num), start = Temp("uint8_t *");
                sinks[o.blocks[0].sink] = { NOTYPE, "", "", s, -1, start };
                L(start, " = ", s, "->top;");
                Walk(o.blocks[0], &o);
                Written(s, "\n");
                L("gs_out_bytes(", start, ", ", s, "->top - ", start, ");");
                L(s, "->top = ", start, ";");
                break;
            }
            case OP_RENDER: {
                auto &s = sinks[get<SinkRef>(o.args[0]).id].stack;
                if (auto text = get_if<Text>(&o.args[1])) Written(s, text->s);
                else Render(s, At(o.args[1]), false);
                break;
            }

            // The array has what it had at first, or nothing if that was to go.
            case OP_DROP: {
                auto &from = sinks[get<SinkRef>(o.args[0]).id];
                if (from.begun == NO) break;
                if (from.begun == PERHAPS) L("if (", from.start, ") ", from.stack, "->top = ", from.start, ";");
                else if (!from.start.empty()) L(from.stack, "->top = ", from.start, ";");
                else L(from.stack, "->top = ", from.x, ".base + ", from.x, ".len * ", SizeOf(from.elem), ";");
                break;
            }

            case OP_CALL: Call(o); break;
            case OP_ASIDE: case OP_LEAVE: break;

            case OP_IF:
                L("if (", A(0), ") {");
                Inside(o.blocks[0], &o);
                if (!o.blocks[1].ops.empty()) {
                    L("} else {");
                    Inside(o.blocks[1], &o);
                }
                L("}");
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
                    L("for (;;) {");
                } else {
                    Define(o.blocks[0].binders[0]);
                    auto &i = values[o.blocks[0].binders[0]];
                    if (Fills(o)) break;
                    L("for (", i, " = ", A(0), "; ", i, " < ", A(1), "; ", i, "++) {");
                }
                Inside(o.blocks[0], &o);
                if (auto to = Named()) Label(to->again);
                L("}");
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
                L("for (", i, " = 0; ", i, " < ", LenOf(At(o.args[0])), "; ", i, "++) {");
                env.ind++;
                auto elem = Element(At(o.args[0]), i);
                if (o.kind == OP_FOR) L(values[binders[0]], " = ", elem.x, ";");
                else Refer(values[binders[0]], elem);
                if (binders.size() > 1) L(values[binders[1]], " = ", i, ";");
                env.ind--;
                Inside(o.blocks[0], &o);
                if (auto to = Named()) Label(to->again);
                L("}");
                if (auto to = Named()) Label(to->out);
                break;
            }
            case OP_PRODUCE:
                if (around->kind == OP_RETURN) Return(o);
                else if (around->kind == OP_RETURN_FROM) Bring(*around, o);
                else Given(*around);
                break;
            case OP_BREAK: Given(*Named()->op); L(Goto(Named()->out)); break;
            case OP_CONTINUE: L(Goto(Named()->again)); break;

            case OP_RETURN: {
                if (o.blocks.empty()) { Return(o); break; }
                auto outer = Begin(o);
                Build(o);
                if (!Ends(o.blocks[0])) Return({});
                tie(returned, dests, starts, counts, tail) = std::move(outer);
                break;
            }
            case OP_RETURN_FROM: ReturnFrom(o); break;
            case OP_ABORT: {
                if (auto text = get_if<Text>(&o.args[0])) L("gs_abort_msg((const uint8_t *)", StringText(text->s), ", ", text->s.size(), ", ", Loc(), ");");
                else L("gs_abort_msg(", A(0), ".data, ", A(0), ".len, ", Loc(), ");");
                break;
            }
            case OP_EXIT: L("gs_exit(", A(0), ");"); break;
            case OP_UNREACHABLE: L("GS_UNREACHABLE(", Loc(), ");"); break;

            default: throw logic_error(cat("no C for ", Info(o.kind).name));       // Why has not refused it.
        }
    }

    // The return whose results are being built: the function that they are of, and of each that
    // grows the stack that it goes to, where it begins there, unless it is an array of that
    // place, and how many elements it has.
    const Function *returned = nullptr;
    vector<string> dests, starts, counts;
    tuple<const Function *, vector<string>, vector<string>, vector<string>, const Op *> Begin(const Op &o) {
        tuple outer { returned, std::move(dests), std::move(starts), std::move(counts), tail };
        returned = o.kind == OP_RETURN ? &f : &m.functions[o.callee];
        tail = o.kind == OP_RETURN ? Tail(o) : nullptr;
        auto n = returned->results.size();
        dests.assign(n, "");
        starts = counts = dests;
        for (size_t i = 0; i < n; i++) {
            if (!Grows(returned->results[i])) continue;
            dests[i] = cat("gs_dst", i);
            if (tail) continue;
            counts[i] = Temp("int64_t");
            if (Builds(o.blocks[0], (int)i)) starts[i] = Temp("uint8_t *");
        }
        return outer;
    }

    // `o` has the results that are values. If there are several, the caller has new variables for them,
    // so what an array is read from here is still the same after one is stored.
    void Return(const Op &o) {
        string own;
        size_t next = 0;
        for (size_t i = 0; i < f.results.size(); i++) {
            auto grows = Grows(f.results[i]);
            auto x = grows ? counts[i] : Of(o.args[next++]);
            if (auto v = grows ? nullptr : get_if<Val>(&o.args[next - 1]); v && !v->Immediate() && !Given(v->id).empty()) continue;
            if ((int)i == env.Own(index)) own = " " + x;
            else if (!tail) L(grows ? "*gs_rl" : "*gs_r", i, " = ", x, ";");
        }
        for (auto &s : env.restores) L(s);
        L("return", own, ";");
    }

    // ---- A `return … from` ----
    //
    // Its results are in variables of the thread, for the function that it goes to. An array is on
    // the stack gs_fdst_, from gs_fval_ to the top, and gs_lret_ is how many elements it has.
    // What is done when a function is left cannot get to these variables (spec §6.6).

    // The function that arrays can be brought to says where they go.
    void Receive() {
        auto to = env.To(index);
        if (to.id < 0 || !Arrays(to)) return;
        env.Declare(to);
        for (size_t i = 0; i < f.results.size(); i++) {
            if (!Grows(f.results[i])) continue;
            auto goes = cat("gs_fdst_", to.id, "_", i), before = Variable("", "gs_stack *", false);
            L(before, " = ", goes, "; ", goes, " = gs_dst", i, ";");
            env.restores.push_back(cat(goes, " = ", before, ";"));
        }
    }

    // The values.
    void Bring(const Op &ret, const Op &o) {
        auto to = env.To(ret.callee);
        size_t next = 0;
        for (size_t i = 0; i < to.grows.size(); i++) if (!to.grows[i]) L("gs_lret_", to.id, "_", i, " = ", Of(o.args[next++]), ";");
    }

    void ReturnFrom(const Op &o) {
        auto &to = m.functions[o.callee];
        auto goal = env.To(o.callee);
        auto id = goal.id;
        env.Declare(goal);
        if (o.blocks.empty()) {
            Bring(o, o);
            env.Leave(id);
            return;
        }
        auto outer = Begin(o);
        auto aside = o.blocks[0].ops.empty() || o.blocks[0].ops[0].kind != OP_ASIDE ? -1 : o.blocks[0].ops[0].num;
        auto stays = aside < 0 && Apart(o.blocks[1]);
        vector<Waiting> waiting;
        for (size_t i = 0; i < to.results.size(); i++) {
            if (!Grows(to.results[i])) continue;
            auto own = aside < 0 ? "" : Ours(aside + (int)waiting.size());
            if (own.empty()) L(dests[i] = Temp("gs_stack *"), " = gs_fdst_", id, "_", i, ";");
            else dests[i] = own;
            waiting.push_back({ starts[i], stays ? "" : Temp("int64_t"), own });
        }
        Build(o);
        if (!Ends(o.blocks[0]) || o.blocks[0].ops.back().kind == OP_PRODUCE) {
            size_t next = 0;
            for (size_t i = 0; i < to.results.size(); i++) {
                if (!Grows(to.results[i])) continue;
                auto &w = waiting[next++];
                L("gs_lret_", id, "_", i, " = ", counts[i], ";");
                if (stays) { L("gs_fval_", id, "_", i, " = ", w.start, ";"); continue; }
                L(w.size, " = ", counts[i], " * ", SizeOf(m.types[to.results[i]].sub), ";");
                // Until it goes on, it is not there.
                if (w.own.empty()) L(dests[i], "->top = ", w.start, ";");
            }
            Walk(o.blocks[1], &o);
            if (!stays) Land(goal, waiting);
            env.Leave(id);
        }
        tie(returned, dests, starts, counts, tail) = std::move(outer);
    }

    // An array on its way, while there is something to do: where it begins, how many bytes it has,
    // and which stack of the function's own it is on. "": it is still where it was.
    struct Waiting { string start, size, own; };

    // Those of a `return … from` that has come out of a call.
    void TakeOff(const Around::Goal &to, const vector<Waiting> &waiting) {
        auto next = waiting.begin();
        for (size_t i = 0; i < to.grows.size(); i++) {
            if (!to.grows[i]) continue;
            auto &w = *next++;
            auto stk = cat("gs_fdst_", to.id, "_", i), at = cat("gs_fval_", to.id, "_", i);
            L(w.size, " = ", stk, "->top - ", at, ";");
            if (w.own.empty()) {
                L(w.start, " = ", at, ";");
            } else {
                L(w.start, " = ", w.own, "->top;");
                Reach(w.start, "(uint64_t)" + w.size);
                L("memcpy(", w.start, ", ", at, ", (size_t)", w.size, ");");
                L(w.own, "->top += ", w.size, ";");
            }
            L(stk, "->top = ", at, ";");
        }
    }
    // They go on from where the stacks end now.
    void Land(const Around::Goal &to, const vector<Waiting> &waiting) {
        auto next = waiting.begin();
        for (size_t i = 0; i < to.grows.size(); i++) {
            if (!to.grows[i]) continue;
            auto &w = *next++;
            auto stk = cat("gs_fdst_", to.id, "_", i), at = cat("gs_fval_", to.id, "_", i);
            L(at, " = ", stk, "->top;");
            Reach(at, "(uint64_t)" + w.size);
            L(w.own.empty() ? "memmove(" : "memcpy(", at, ", ", w.start, ", (size_t)", w.size, ");");
            L(stk, "->top += ", w.size, ";");
            if (!w.own.empty()) L(w.own, "->top = ", w.start, ";");
        }
    }

    // After a call: the block is what is done if it was left.
    void Left(const Op &o) {
        auto to = Bringing(o);
        auto aside = o.blocks[0].ops[0].kind == OP_ASIDE ? o.blocks[0].ops[0].num : -1;
        if (aside < 0 && Apart(o.blocks[0])) to.clear();
        vector<Waiting> waiting(Brings(o));
        if (to.empty()) waiting.clear();
        for (size_t i = 0; i < waiting.size(); i++) waiting[i] = { Temp("uint8_t *"), Temp("int64_t"), aside < 0 ? "" : Ours(aside + (int)i) };
        auto alone = env.Leaving(o.callee).size() == 1;     // With those that no array is brought to.
        auto Each = [&](auto what) {
            for (auto &goal : to) {
                if (alone) { what(goal); continue; }
                L("if (gs_rf == ", goal.id, ") {");
                env.ind++;
                what(goal);
                env.ind--;
                L("}");
            }
        };
        Each([&](auto &goal) { env.Declare(goal); TakeOff(goal, waiting); });
        Walk(o.blocks[0], &o);
        Each([&](auto &goal) { Land(goal, waiting); });
    }

    static bool Ends(const Block &b) { return !b.ops.empty() && Info(b.ops.back().kind).Has('E'); }

    // Whether a region in here, and not in a return of its own, builds this result.
    static bool Builds(const Block &b, int result) {
        for (auto &o : b.ops) {
            if (o.kind == OP_BUILD_RESULT && o.num == result) return true;
            if (o.kind != OP_RETURN && o.kind != OP_RETURN_FROM) for (auto &inner : o.blocks) if (Builds(inner, result)) return true;
        }
        return false;
    }

    // The call in this return, if the return gives just what that does and has nothing to do
    // after it. The call has the places of this function's results then, and C compilers can
    // make a jump of it.
    const Op *tail = nullptr;
    const Op *Tail(const Op &ret) const {
        set<int> into;
        auto b = &ret.blocks[0];
        auto n = b->ops.size();
        auto gives = n && b->ops.back().kind == OP_PRODUCE ? &b->ops.back() : nullptr;
        if (gives) n--;
        for (; n && b->ops[n - 1].kind == OP_BUILD_RESULT; n = b->ops.size()) {
            b = &b->ops[n - 1].blocks[0];
            into.insert(b->sink);
        }
        if (!n || b->ops[n - 1].kind != OP_CALL) return nullptr;
        auto &call = b->ops[n - 1];
        // What follows if it was left comes after it.
        if (!call.blocks.empty() || !env.restores.empty()) return nullptr;
        // All that grow have to be this function's results, each once.
        size_t grow = 0;
        for (auto t : f.results) grow += Grows(t);
        set<int> given;
        for (auto &a : call.args) if (auto s = get_if<SinkRef>(&a)) if (!given.insert(s->id).second) return nullptr;
        // An earlier region for one of them may have been left. What that built goes back to where it began.
        if (grow != into.size() || given != into || Fills(ret.blocks[0], into, call) || BuildsIn(ret.blocks[0]) != into.size()) return nullptr;
        vector<Operand> values;
        for (auto v : call.results) values.push_back(Val { v });
        if (values != (gives ? gives->args : vector<Operand> {})) return nullptr;
        // C's own result is the same one for both.
        auto Own = [&](const Function &g, int cret) {
            auto nth = -1;
            for (auto i = 0; i <= cret; i++) nth += !Grows(g.results[i]);
            return nth;
        };
        auto &callee = m.functions[call.callee];
        return Own(f, env.Own(index)) == Own(callee, env.Own(call.callee)) ? &call : nullptr;
    }

    // How many regions there are for the results of the return that this block is in.
    static size_t BuildsIn(const Block &b) {
        size_t n = 0;
        for (auto &o : b.ops) {
            n += o.kind == OP_BUILD_RESULT;
            if (o.kind != OP_RETURN && o.kind != OP_RETURN_FROM) for (auto &inner : o.blocks) n += BuildsIn(inner);
        }
        return n;
    }

    // Whether something else than the call writes to one of the sinks.
    static bool Fills(const Block &b, const set<int> &into, const Op &call) {
        for (auto &o : b.ops) {
            if (&o != &call) for (auto &a : o.args) if (auto s = get_if<SinkRef>(&a); s && into.count(s->id)) return true;
            for (auto &inner : o.blocks) if (Fills(inner, into, call)) return true;
        }
        return false;
    }

    Spot Whole(int storage) const { return { places[storage], f.storage[storage].type, stacks[storage] }; }
    int64_t SizeOf(TypeId ty) const { return m.RoomOf(ty).size; }

    // Behind each data stack lies a gap that ends the program when it is touched, and behind that can be another
    // stack. What is written from front to back always touches it, but memcpy and memset need not begin at the front,
    // and what a C compiler makes of a loop need not either. So before as many bytes are written at the top at once as
    // the gap has, one is read in each piece of that length. The rest is shorter, and does not reach beyond the gap.
    // Into a variable, since TinyCC leaves out what is read for nothing. And it is not written: the system may
    // give much more memory for that than what comes there needs in the end.
    void Reach(const string &top, const string &size) {
        auto i = Temp("uint64_t");
        // Someone may want no gap.
        L("for (", i, " = GS_STACK_GAP; ", i, " && ", i, " < ", size, "; ", i, " += GS_STACK_GAP) { ", Touch(top, i), " }");
    }
    string Touch(const string &x, const string &nth) {
        auto b = Temp("uint8_t");
        return cat(b, " = ((volatile uint8_t *)", x, ")[", nth, " - 1]; (void)", b, ";");
    }
    static constexpr int64_t LEAST_GAP = 4096;      // Only whole pages can be kept from being touched.

    // An element at the top of a data stack.
    void Raise(const string &stack, TypeId elem, const string &x) {
        L("*(", env.Type(elem), " *)", stack, "->top = ", x, ";");
        L(stack, "->top += ", SizeOf(elem), ";");
    }

    // C compilers make one memset of a loop that does nothing but fill an array. So before it, it is
    // looked at whether there is room, and before that whether there can be: the size could overflow. If the
    // loop is printed here as a whole, this gives true.
    bool Fills(const Op &loop) {
        vector<const Op *> before;
        const Op *fills = nullptr;
        if (!Fills(loop.blocks[0], before, fills) || !fills) return false;
        for (auto o : before) Results(*o);
        auto into = fills->kind == OP_PUSH ? &get<Place>(fills->args[0]) : nullptr;
        auto elem = into ? m.types[At(*into).type].sub : sinks[get<SinkRef>(fills->args[0]).id].elem;
        auto &i = values[loop.blocks[0].binders[0]];
        auto lo = Of(loop.args[0]), hi = Of(loop.args[1]);
        auto n = cat("(uint64_t)", hi, lo == "0" ? "" : cat(" - (uint64_t)", lo));      // An i32 could overflow.
        // `find`: what it takes to know the stack.
        auto Much = [&](auto stack, auto find) {
            L("if (", hi, " > ", lo, " && ", n, " > GS_STACK_GAP / ", SizeOf(elem), ") {");
            env.ind++;
            find();
            auto top = stack() + "->top";
            L("if (", n, " > GS_STACK_RESERVE / ", SizeOf(elem), ") gs_stack_overflow(", top, ");");
            Reach(top, cat("(", n, ") * ", SizeOf(elem)));
            env.ind--;
            L("}");
        };
        auto whole = before.empty();
        // In a loop, a C compiler would store the top for each byte, since a byte could be a part of it.
        auto Fill = [&](const string &stack) {
            auto &e = m.types[elem];
            auto &x = fills->args[1];
            auto v = get_if<Val>(&x);
            auto same = !v || v->Immediate() || v->id != loop.blocks[0].binders[0];
            if (same && (e.kind == T_BOOL || (e.kind == T_INT && e.bits == 8))) {
                L("memset(", stack, "->top, ", Of(x), ", (size_t)(", n, "));");
                L(stack, "->top += ", n, ";");
                return;
            }
            auto to = Temp(cat(env.Type(elem), " *"));
            L(to, " = (", env.Type(elem), " *)", stack, "->top;");
            L("for (", i, " = ", lo, "; ", i, " < ", hi, "; ", i, "++) *", to, "++ = ", Of(x), ";");
            L(stack, "->top = (uint8_t *)", to, ";");
        };
        if (!into) {
            auto &to = sinks[get<SinkRef>(fills->args[0]).id];
            if (!to.at.empty()) return false;
            Much([&] { return to.stack; }, [] {});
            if (!whole) return false;
            L("if (", hi, " > ", lo, ") {");
            env.ind++;
            auto was = to.begun;
            To(fills->args[0]);
            Fill(to.stack);
            if (was != YES) to.begun = PERHAPS;
            env.ind--;
            L("}");
            return true;
        }
        // If the loop loads nothing, this leads to the same array each time.
        if ((!into->onvalue && into->steps.empty()) || (whole && none_of(into->steps.begin(), into->steps.end(), [](auto &s) { return s.kind == S_INDEX; }))) {
            auto a = At(*into);
            Much([&] { return a.stack; }, [] {});
            if (!whole) return false;
            L("if (", hi, " > ", lo, ") {");
            env.ind++;
            Fill(a.stack);
            L(LenOf(a), " += (int64_t)(", n, ");");
            env.ind--;
            L("}");
            return true;
        }
        // It may be the loop itself that finds the array. If where it is comes from the loop's own number, it can be
        // another one each time, and no memset is made of that.
        set<int> varies { loop.blocks[0].binders[0] };
        auto Varies = [&](const Operand &a) {
            auto v = get_if<Val>(&a);
            auto p = get_if<Place>(&a);
            return v ? !v->Immediate() && varies.count(v->id) : p && ((p->onvalue && varies.count(p->base)) ||
                   any_of(p->steps.begin(), p->steps.end(), [&](auto &s) { return s.kind == S_INDEX && !s.index.Immediate() && varies.count(s.index.id); }));
        };
        for (auto o : before) if (any_of(o->args.begin(), o->args.end(), Varies)) varies.insert(o->results.begin(), o->results.end());
        if (Varies(*into)) return false;
        Much([&] { return At(*into).stack; }, [&] {
            L(i, " = ", lo, ";");
            for (auto o : before) Do(*o, nullptr);
        });
        return false;
    }
    // Whether all it does is one push or write. `before`: what it reads for that. None of it can fail.
    bool Fills(const Block &b, vector<const Op *> &before, const Op *&fills) {
        for (auto &o : b.ops) {
            if (o.kind == OP_SCOPE) { if (!Fills(o.blocks[0], before, fills)) return false; continue; }
            if (fills) return false;
            if (o.kind == OP_PUSH || o.kind == OP_WRITE) fills = &o;
            else if (o.kind == OP_LOAD || o.kind == OP_REF || o.kind == OP_WRAP || (o.kind == OP_CONV && HasAllOf(m.types[o.type], m.types[TypeOf(o.args[0])]))) before.push_back(&o);
            else return false;
        }
        return true;
    }

    // The function's own data stack with this number.
    string Ours(int num) {
        auto &s = ours[num];
        if (s.empty()) s = Variable("", "gs_stack *", false);
        L(s, " = ", env.Stack(num), ";");
        return s;
    }

    // Text at the top of a stack: what is written so in the program,
    void Written(const string &stack, const string &text) {
        if (text.empty()) return;
        if (text.size() > LEAST_GAP) Reach(stack + "->top", cat(text.size()));
        L("GS_MEMCPY(", stack, "->top, ", env.Bytes(text), ", ", text.size(), ");");
        L(stack, "->top += ", text.size(), ";");
    }
    // and that of what is somewhere (spec §3.7). `inside`: it is an element.
    void Render(const string &stack, const Spot &a, bool inside) {
        auto top = stack + "->top";
        auto Put = [&](const char *how, const string &x) { L(top, " += gs_fmt_", how, "(", top, ", ", x, ");"); };
        auto &t = m.types[a.type];
        if (t.kind == T_BOOL) { Put("bool", a.x); return; }
        if (t.kind == T_INT) { Put(t.bits == 64 && !t.sign ? "u64" : "i64", a.x); return; }
        if (t.kind == T_REF) { Render(stack, Behind(a), inside); return; }
        auto elem = env.Type(t.sub);
        auto at = Temp(elem + " *"), n = Temp("int64_t");
        L(at, " = ", Start(a), "; ", n, " = ", LenOf(a), ";");
        if (auto &e = m.types[t.sub]; e.kind == T_INT && e.bits == 8 && !e.sign) {
            if (inside) { Put("quoted", cat(at, ", ", n)); return; }
            Reach(top, "(uint64_t)" + n);
            L("gs_memcpy(", top, ", ", at, ", (size_t)", n, "); ", top, " += ", n, ";");
            return;
        }
        Written(stack, "[");
        auto i = Temp("int64_t");
        L("for (", i, " = 0; ", i, " < ", n, "; ", i, "++) {");
        env.ind++;
        L("if (", i, ") {");
        env.ind++;
        Written(stack, ", ");
        env.ind--;
        L("}");
        Render(stack, { cat(at, "[", i, "]"), t.sub, "" }, true);
        env.ind--;
        L("}");
        Written(stack, "]");
    }

    string Same(TypeId t, const string &a, const string &b) const {
        auto &i = m.types[t];
        if (i.kind == T_REF && Grows(i.sub)) return cat("(", a, ".hdr == ", b, ".hdr)");
        if (i.kind == T_SLICE) return cat("(", a, ".data == ", b, ".data && ", a, ".len == ", b, ".len)");
        return cat("(", a, " == ", b, ")");
    }
    // Whether there is a T[0] in it.
    bool HasEmpty(TypeId t) const {
        for (; m.types[t].kind == T_FIXED; t = m.types[t].sub) if (!m.types[t].count) return true;
        return false;
    }

    // The divisor is not 0. The helpers look for that once more.
    void Divide(const Op &o, const string &a, const string &b, const string &loc) {
        auto &t = m.types[TypeOf(o.args[0])];
        // gs_mod_ keeps the remainder in a variable.
        auto x = cat("gs_", Info(o.kind).name, "_", Suffix(t), "(", o.kind == OP_MOD && t.sign ? Temp("int64_t") + ", " : "", a, ", ", b, ", ", loc, ")");
        L(values[o.results[0]], " = ", Quotient(IntType(t), x, b), ";");
    }

    string Convert(const Op &o, const string &x, const string &loc) {
        auto &from = m.types[TypeOf(o.args[0])], &to = m.types[o.type];
        auto name = cat("\"", Suffix(to), "\", ", loc);
        if (HasAllOf(to, from)) return cat("(", IntType(to), ")(", x, ")");
        auto [lo, hi] = RangeOf(to);
        if (from.bits == 64 && !from.sign) return cat("(", IntType(to), ")GS_RANGE_U(", x, ", ", (uint64_t)hi, "ULL, ", name, ")");
        return cat("(", IntType(to), ")GS_RANGE((int64_t)(", x, "), ", IntText(lo), ", ", IntText(hi), ", ", name, ")");
    }

    void Call(const Op &o) {
        auto &callee = m.functions[o.callee];
        auto n = callee.params.size();
        vector<string> args;
        set<int> lent;
        if (auto it = place->early.find(&o); it != place->early.end()) for (auto local : it->second) Do(*local, nullptr);
        for (auto v : o.results) {
            if (auto it = place->lands.find(v); it != place->lands.end()) values[v] = places[it->second];
            if (auto x = Given(v); !x.empty()) values[v] = x;
        }
        for (auto [with, nth] : env.Order(o.callee)) {
            if (with) {
                auto id = get<StorageRef>(o.args[n + nth]).id;
                auto owned = callee.storage[callee.with[nth]].kind == L_OWNED;
                args.push_back(owned ? places[id] : Address(places[id]));
                if (Grows(f.storage[id].type)) args.push_back(stacks[id]);
                continue;
            }
            auto type = callee.values[callee.params[nth]].type;
            auto x = Of(o.args[nth]);
            if (!ByPointer(m, type)) { env.Push(args, type, x); continue; }
            // The callee may write to it, unless it is known that it does not. Then nothing may change it meanwhile.
            auto v = get<Val>(o.args[nth]).id;
            auto from = place->loads.count(v) ? place->from.at(v) : -1;
            // Two parameters are never in the same place: `.==` could tell, and more.
            if (from >= 0 ? place->Alone(from) && env.Keeps(o.callee, nth) && lent.insert(from).second : place->dying.count(v) > 0) { args.push_back(Address(x)); continue; }
            auto copy = Temp(env.Type(type));
            L(copy, " = ", x, ";");
            args.push_back(cat("&", copy));
        }
        string own;
        auto into = n + callee.with.size();
        size_t next = 0;
        // Where those of this function's results go that are values, if it gives what the call does.
        vector<string> direct;
        for (size_t i = 0; &o == tail && i < f.results.size(); i++) if (!Grows(f.results[i])) direct.push_back(cat("gs_r", i));
        struct Built { const Sink *to; string start, count; };
        vector<Built> built;
        for (size_t i = 0; i < callee.results.size(); i++) {
            if (Grows(callee.results[i])) {
                auto &to = To(o.args[into++]);
                args.push_back(to.stack);
                if (&o == tail) { args.push_back(cat("gs_rl", to.result)); continue; }
                built.push_back({ &to, Temp("uint8_t *"), Temp("gs_i64") });
                args.push_back(cat("&", built.back().count));
                L(built.back().start, " = ", to.stack, "->top;");
                continue;
            }
            auto &x = values[o.results[next++]];
            if ((int)i == env.Own(o.callee)) own = x;
            else args.push_back(&o == tail ? direct[next - 1] : Address(x));
        }
        // If it was left by a `return … from`, it has given nothing. Before it goes on from there, there can be
        // something to do.
        auto first = !o.blocks.empty() && o.blocks[0].ops[0].kind != OP_LEAVE;
        env.Invoke(o.callee, args, o.num, o.pos, own, !first);
        if (first) {
            L("if (gs_rf) {");
            env.ind++;
            Left(o);
            env.Check(o.callee);
            env.ind--;
            L("}");
        }
        for (auto &b : built) {
            auto end = cat(b.start, " + ", b.count, " * ", SizeOf(b.to->elem));
            // The top of a stack need not be where its count ends when a function of the other generator returns.
            if (env.mixed) L(b.to->stack, "->top = ", end, ";");
            else L("GS_TOP_AT(", b.to->stack, ", ", end, ");");
        }
    }
};

}  // namespace goose::hir
