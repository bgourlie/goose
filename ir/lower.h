// Goose IR — makes MIR of HIR, function by function. ir/README.md says what MIR has that
// HIR has not: which data stack an array has its place on, from when to when, and which of
// them a call may use. What it does not cover yet stays HIR, and a module can have both.
#pragma once

#include "exits.h"
#include "named.h"

namespace goose::hir {

// Up to this size C has an array of a fixed size in a variable of the function's own.
constexpr int64_t NATIVE_LIMIT = 4096;

struct Lowering {
    Module &m;
    const vector<Returning> &from;      // ReturnsFrom.
    const Function *f = nullptr;        // With its exits written out.
    Function out;
    vector<int> number;                 // The stack of each local that has its place on one.
    vector<int> as;                     // The result that each local is built as, or -1.
    vector<char> own;                   // Which values lead into an array that is on a stack of the function's own.
    set<int> gone;                      // What an exit has given back already, up to its own operation. ~n: the text of sink n.
    optional<Exits> exits;
    set<int> elided;                    // The sinks of results that are there without being built.

    // Those that are a result now, or are not needed for the return that is being made. A
    // return in it goes on with that.
    struct Made { set<int> kept, given; };
    Made made;

    // A block around this, with the operation it is of, its number, what has its place in it,
    // and what of it still needs one. HIR declares a statement's temporaries before all that the
    // statement does. A call before the first use can have the stack for itself.
    // `text`: the stack that the text of a `print` is on, which the block is of, or the last
    // of those with results that are put aside. `last`: only the way out of its block comes after
    // the operation.
    struct Scope { const Op *op; int block, sink, text; bool last; vector<int> on, later; };
    vector<Scope> scopes;

    // Gives it, or says in `why` what is in the way.
    optional<Function> Lower(int index, string &why) {
        auto &fn = m.functions[index];
        try {
            if (fn.declared) throw NotLowered { "it has no body here" };
            exits.emplace(m, from, fn);
            auto &written = exits->out;
            f = &written;
            out = written;
            number.assign(f->storage.size(), -1);
            as = Named(m, *f).as;
            own.assign(f->values.size(), false);
            FindOwn(f->body);
            out.body = Lower(f->body, nullptr);
            out.mir = true;
        } catch (NotLowered &e) {
            why = e.why;
            return {};
        }
        return std::move(out);
    }

private:
    bool Grows(TypeId t) const { return m.types[t].kind == T_GROW; }

    // Whether a local has its place on a data stack. In a recursion one of a fixed size is
    // the function's own: it would hold that stack while the function calls itself.
    bool OnStack(TypeId t) const { return Grows(t) || (m.types[t].kind == T_FIXED && !f->cycle && m.RoomOf(t).size > NATIVE_LIMIT); }

    void Do(Block &b, OpKind kind, int storage, int pos, int num = -1) {
        Op o;
        o.kind = kind;
        o.id = out.nextop++;
        o.pos = pos;
        o.args = { StorageRef { storage } };
        o.num = num;
        b.ops.push_back(std::move(o));
    }

    // Where the storage of a block ends. `complete`: with the function, that has its results.
    void Give(Block &b, int block, int pos, bool complete) {
        auto &s = *find_if(scopes.begin(), scopes.end(), [&](auto &s) { return s.block == block; });
        for (auto j = s.on.size(); j--;) {
            auto id = s.on[j];
            if (!gone.insert(id).second || made.given.count(id)) continue;
            if (complete && made.kept.count(id)) Do(b, OP_KEEP_RESULT, id, pos, as[id]);
            else Do(b, OP_GIVE, id, pos);
        }
    }

    // In the block of a return, before the operation that builds results: an array that has
    // its place there is one of them already, or makes room. Whether nothing is left to do.
    bool Results(Block &to, const Op &ret, const Op &o) {
        auto done = false;
        for (auto &s : scopes)
            for (auto id : s.on) {
                if (as[id] < 0 || Named::At(ret, as[id]) != &o - ret.blocks[0].ops.data() || made.given.count(id)) continue;
                if (Named::Gives(o) == id) {
                    made.kept.insert(id);
                    elided.insert(o.blocks[0].sink);
                    done = true;
                } else {
                    made.kept.erase(id);
                    made.given.insert(id);
                    Do(to, OP_GIVE, id, o.pos);
                }
            }
        return done;
    }

    // Whether an operation has to do with this storage, itself or in its blocks.
    static bool Names(const Op &o, int id) {
        for (auto &a : o.args) {
            if (auto l = get_if<StorageRef>(&a); l && l->id == id) return true;
            if (auto p = get_if<Place>(&a); p && !p->onvalue && p->base == id) return true;
        }
        return false;
    }
    static bool Uses(const Op &o, int id) {
        if (Names(o, id)) return true;
        for (auto &b : o.blocks) for (auto &inner : b.ops) if (Uses(inner, id)) return true;
        return false;
    }

    // Its block is gone through once, so what is only used in there can wait until then. No
    // exit goes from there to where the array still is: a `block` or a loop is none of these.
    static bool Once(const Op &o) { return Info(o.kind).Has('R') || o.kind == OP_RETURN || o.kind == OP_RETURN_FROM; }
    // Unless it is used in both blocks of a `return … from`.
    static bool InBoth(const Op &o, int id) {
        return all_of(o.blocks.begin(), o.blocks.end(), [&](auto &b) { return any_of(b.ops.begin(), b.ops.end(), [&](auto &inner) { return Uses(inner, id); }); });
    }

    // Whether it uses no stack: a mark, a `drop`, or an exit.
    static bool Done(const Op &o) { return ((o.kind == OP_GIVE || o.kind == OP_KEEP_RESULT) && o.args.empty()) || o.kind == OP_DROP || (Info(o.kind).Has('E') && o.blocks.empty()); }

    // The first stack that nothing is on.
    int First() const {
        auto n = 0;
        for (auto &s : scopes) {
            if (s.sink < 0 || !gone.count(~s.sink)) n = max(n, s.text + 1);
            for (auto id : s.on) if (!gone.count(id)) n = max(n, number[id] + 1);
        }
        return n;
    }

    // `aside`: how many results it begins with putting aside.
    Block Lower(const Block &b, const Op *of, int text = -1, bool last = true, int aside = 0) {
        Block to { b.id, b.binders, b.sink, {} };
        if (aside) {
            Op o;
            o.kind = OP_ASIDE;
            o.id = out.nextop++;
            o.pos = of->pos;
            o.num = First();
            text = o.num + aside - 1;
            to.ops.push_back(std::move(o));
        }
        scopes.push_back({ of, b.id, b.sink, text, last, {}, {} });
        auto before = gone;
        for (auto &o : b.ops) {
            if ((o.kind == OP_GIVE || o.kind == OP_KEEP_RESULT) && o.args.empty()) { Give(to, o.num, o.pos, o.kind == OP_KEEP_RESULT); continue; }
            if (of && of->kind == OP_RETURN && Results(to, *of, o)) continue;
            if (o.kind == OP_DROP && elided.count(get<SinkRef>(o.args[0]).id)) continue;
            last = all_of(&o + 1, b.ops.data() + b.ops.size(), [](auto &next) { return Done(next); });
            for (auto &s : scopes) {
                // The text of a line gives its stack back. An array that stayed on the next one
                // would leave a gap there, which no call can use.
                auto waits = Once(o) && (o.kind != OP_PRINT || (last && all_of(&s + 1, scopes.data() + scopes.size(), [](auto &inner) { return inner.last; })));
                erase_if(s.later, [&](int id) {
                    // What a return builds in the place of a result, it has built before that.
                    auto here = !waits || ((o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) && as[id] >= 0) || (o.kind == OP_RETURN_FROM && InBoth(o, id));
                    if (!(here ? Uses(o, id) : Names(o, id))) return false;
                    if (as[id] >= 0) Do(to, OP_TAKE_RESULT, id, o.pos, as[id]);
                    else Do(to, OP_TAKE, id, o.pos, number[id] = First());
                    s.on.push_back(id);
                    return true;
                });
            }
            if (o.kind == OP_DROP) gone.insert(~get<SinkRef>(o.args[0]).id);
            to.ops.push_back(o);
            auto &made = to.ops.back();
            if (o.kind == OP_CALL) made.num = Free(o);
            if (o.kind == OP_MOVE) { made.kind = OP_COPY; made.why = Op::MOVED; }
            auto text = o.kind == OP_PRINT ? made.num = First() : -1;
            auto outer = this->made;
            auto aside = Aside(o);
            for (size_t i = 0; i < o.blocks.size(); i++) {
                auto inner = Lower(o.blocks[i], &o, text, last, i ? 0 : aside);
                // They stay there until the end of its left block.
                if (aside && o.kind == OP_RETURN_FROM && !i) text = inner.ops[0].num + aside - 1;
                to.ops.back().blocks[i] = std::move(inner);
            }
            if (o.kind == OP_RETURN) this->made = std::move(outer);
            if (o.kind == OP_LOCAL)
                if (auto id = get<StorageRef>(o.args[0]).id; OnStack(f->storage[id].type)) scopes.back().later.push_back(id);
        }
        gone = std::move(before);
        scopes.pop_back();
        return to;
    }

    // ---- Results that are put aside ----
    //
    // The results of a `return … from` go to a stack that the function does not know. An array
    // that is not on one of its own stacks may be there, too. If that changes while there is some
    // of a result, or gets longer while they wait, they have to be somewhere else. A global has a
    // stack for itself. If a result goes there, nothing may use the global until it is done.

    bool Own(int storage) const { return f->storage[storage].kind == L_GLOBAL || (f->storage[storage].kind == L_LOCAL && as[storage] < 0); }
    void FindOwn(const Block &b) {
        for (auto &o : b.ops) {
            auto p = o.args.empty() ? nullptr : get_if<Place>(&o.args[0]);
            auto known = p && (p->onvalue ? own[p->base] && p->steps.size() == 1
                                          : Own(p->base) && none_of(p->steps.begin(), p->steps.end(), [](auto &s) { return s.kind == S_DEREF; }));
            for (auto &r : Routes(o)) {
                if (!known || r.arg || r.to != Route::RESULT || (r.from != Route::PLACE && r.from != Route::ELEMENTS)) continue;
                if (!o.results.empty()) own[o.results[0]] = true;
                else if (!o.blocks.empty()) own[o.blocks[0].binders[0]] = true;
            }
            for (auto &inner : o.blocks) FindOwn(inner);
        }
    }

    // Whether what has this type may lead to an array that can grow.
    bool Reaches(TypeId t) const {
        for (; t >= 0; t = m.types[t].sub) if (m.types[t].kind == T_REF && Grows(m.types[t].sub)) return true;
        return false;
    }
    // Whether what is handed over with this may lead to one that is not the function's own.
    bool Foreign(const Operand &a) const {
        if (auto l = get_if<StorageRef>(&a)) {
            auto t = f->storage[l->id].type;
            return Grows(t) ? !Own(l->id) || Reaches(m.types[t].sub) : Reaches(t);
        }
        auto v = get_if<Val>(&a);
        if (!v) return false;
        auto t = v->Immediate() ? v->type : f->values[v->id].type;
        if (v->Immediate() || !own[v->id]) return Reaches(t);
        t = m.types[t].sub;
        return Reaches(Grows(t) ? m.types[t].sub : t);
    }

    // Whether an operation may change the length of an array that is not the function's own.
    // `longer`: only if that gets more.
    bool Changes(const Op &o, bool longer) const {
        if (o.kind == OP_CALL) {
            if (any_of(o.args.begin(), o.args.end(), [&](auto &a) { return Foreign(a); })) return true;
        } else if (!o.args.empty() && DoesTo(o, 0) & (longer ? LONGER : LONGER | SHORTER)) {
            if (auto p = get_if<Place>(&o.args[0])) {
                // What is given nothing only gets shorter.
                auto less = longer && o.kind == OP_BUILD_ASSIGN && o.blocks[0].ops.empty();
                if (!less && (p->onvalue ? p->steps.size() > 1 || !own[p->base] : !p->steps.empty() || !Own(p->base))) return true;
            } else if (auto l = get_if<StorageRef>(&o.args[0]); l && !Own(l->id)) {
                return true;    // A break can bring a result what it begins with.
            }
        }
        for (auto &b : o.blocks) if (Changes(b, longer)) return true;
        return false;
    }
    bool Changes(const Block &b, bool longer, size_t since = 0) const {
        for (auto i = since; i < b.ops.size(); i++) if (Changes(b.ops[i], longer)) return true;
        return false;
    }

    // Whether there is a region in it for a result of the return that it is in.
    static bool Builds(const Op &o) {
        if (o.kind == OP_BUILD_RESULT) return true;
        if (o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) return false;
        for (auto &b : o.blocks) if (any_of(b.ops.begin(), b.ops.end(), [](auto &inner) { return Builds(inner); })) return true;
        return false;
    }

    // Whether there is a change once something of a result can be there.
    bool Disturbs(const Block &b) const {
        auto i = (size_t)(find_if(b.ops.begin(), b.ops.end(), [](auto &o) { return Builds(o); }) - b.ops.begin());
        if (i < b.ops.size() && b.ops[i].kind == OP_SCOPE) return Disturbs(b.ops[i].blocks[0]) || Changes(b, false, i + 1);
        return Changes(b, false, i);
    }

    // How many results an operation has to put aside.
    int Aside(const Op &o) const {
        auto left = LeftBlock(o);
        if (!left) return 0;
        auto much = Changes(*left, true);
        if (o.kind == OP_RETURN_FROM && !much) much = Disturbs(o.blocks[0]);
        if (!much) return 0;
        auto n = Brings(m, from, o);
        if (n < 0) throw NotLowered { "results that would have to be put aside, and nobody knows how many" };
        return n;
    }

    // What a call may use. What it would need once more for each round of a recursion is in the way.
    int Free(const Op &o) {
        auto &callee = m.functions[o.callee];
        auto taken = First();
        if (taken && f->cycle && callee.cycle == f->cycle) throw NotLowered { "an array on a data stack while the function calls itself" };
        return taken;
    }
};

// What functions say of storage in one of them, in terms of its copies: a function that was
// declared in a defer is called from all copies of that, or never.
inline void Renamed(Module &m, int function, const Exits &exits) {
    auto Now = [&](Roots &roots) { if (any_of(roots.begin(), roots.end(), [&](auto &r) { return r.function == function; })) roots = exits.Lead(roots, function); };
    for (auto &f : m.functions) {
        for (auto &v : f.values) Now(v.roots);
        for (auto &s : f.storage) { Now(s.roots); Now(s.given); }
        for (auto &r : f.resultroots) Now(r);
    }
}

// Makes MIR of all functions that it can, and gives why it cannot of the others: "" for those
// that it has lowered. With `some`, chance leaves out about half of them, for tests of how
// both forms call each other.
inline vector<string> Lower(Module &m, uint32_t some = 0) {
    NumberCycles(m);
    auto from = ReturnsFrom(m);
    vector<string> why(m.functions.size());
    for (size_t i = 0; i < why.size(); i++) {
        if (m.functions[i].mir) continue;
        auto mixed = ((uint64_t)some << 32 | i) * 0x9e3779b97f4a7c15u;
        if (some && (mixed ^ mixed >> 32) * 0x9e3779b97f4a7c15u >> 63) { why[i] = "left out"; continue; }
        Lowering lowering { m, from };
        auto made = lowering.Lower((int)i, why[i]);
        if (!made) continue;
        Renamed(m, (int)i, *lowering.exits);
        m.functions[i] = std::move(*made);
    }
    return why;
}

}  // namespace goose::hir
