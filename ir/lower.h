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
    // `text`: the stack that the text of a `print` is on, which the block is of. `last`: only
    // the way out of its block comes after the operation.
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
    static bool Once(const Op &o) { return Info(o.kind).Has('R') || o.kind == OP_RETURN; }

    // Whether it uses no stack: a mark, a `drop`, or an exit.
    static bool Done(const Op &o) { return ((o.kind == OP_GIVE || o.kind == OP_KEEP_RESULT) && o.args.empty()) || o.kind == OP_DROP || (Info(o.kind).Has('E') && o.blocks.empty()); }

    // The first stack that nothing is on.
    int First() const {
        auto n = 0;
        for (auto &s : scopes) {
            if (!gone.count(~s.sink)) n = max(n, s.text + 1);
            for (auto id : s.on) if (!gone.count(id)) n = max(n, number[id] + 1);
        }
        return n;
    }

    Block Lower(const Block &b, const Op *of, int text = -1, bool last = true) {
        Block to { b.id, b.binders, b.sink, {} };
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
                    if (!(waits && (as[id] < 0 || o.kind != OP_RETURN) ? Names(o, id) : Uses(o, id))) return false;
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
            if (o.kind == OP_MOVE) made.kind = OP_COPY;
            auto text = o.kind == OP_PRINT ? made.num = First() : -1;
            auto outer = this->made;
            for (size_t i = 0; i < o.blocks.size(); i++) {
                auto inner = Lower(o.blocks[i], &o, text, last);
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
