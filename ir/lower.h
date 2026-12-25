// Goose IR — makes MIR of HIR, function by function. ir/README.md says what MIR has that
// HIR has not: which data stack an array has its place on, from when to when, and which of
// them a call may use. What it does not cover yet stays HIR, and a module can have both.
#pragma once

#include "named.h"

namespace goose::hir {

// Up to this size C has an array of a fixed size in a variable of the function's own.
constexpr int64_t NATIVE_LIMIT = 4096;

struct Lowering {
    Module &m;
    const vector<Returning> &from;      // ReturnsFrom.
    const Function *f = nullptr;
    Function out;
    vector<int> number;                 // The stack of each local that has its place on one.
    int regions = 0;                    // How many of those around build a T[>..], or are a return with one.
    vector<int> as;                     // The result that each local is built as, or -1.
    set<int> kept, given;               // Those that are one now, or are not needed for the return that is being made.

    struct NotLowered { string why; };

    // A block around this, with the operation it is of, what has its place in it, and what of
    // it still needs one. HIR declares a statement's temporaries before all that the statement
    // does. A call before the first use can have the stack for itself.
    // `text`: the stack that the text of a `print` is on, which the block is of. `last`: nothing
    // comes after the operation in its block.
    struct Scope { const Op *op; int text; bool last; vector<int> on, later; };
    vector<Scope> scopes;

    // Gives it, or says in `why` what is in the way.
    optional<Function> Lower(int index, string &why) {
        f = &m.functions[index];
        out = *f;
        number.assign(f->storage.size(), -1);
        regions = 0;
        scopes.clear();
        kept.clear();
        given.clear();
        as = Named(m, *f).as;
        try {
            if (f->declared) throw NotLowered { "it has no body here" };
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

    // Before an exit out of the blocks from `scope` on.
    void Give(Block &b, size_t scope, int pos) {
        for (auto i = scopes.size(); i-- > scope;)
            for (auto j = scopes[i].on.size(); j--;) {
                auto id = scopes[i].on[j];
                if (kept.count(id)) Do(b, OP_KEEP_RESULT, id, pos, as[id]);
                else if (!given.count(id)) Do(b, OP_GIVE, id, pos);
            }
    }

    // In the block of a return, before the operation that builds results: an array that has
    // its place there is one of them already, or makes room. Whether nothing is left to do.
    bool Results(Block &to, const Op &ret, const Op &o) {
        auto done = false;
        for (auto &s : scopes)
            for (auto id : s.on) {
                if (as[id] < 0 || Named::At(ret, as[id]) != &o - ret.blocks[0].ops.data()) continue;
                if (Named::Gives(o) == id) {
                    kept.insert(id);
                    done = true;
                } else {
                    given.insert(id);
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

    // Its block is gone through once, so what is only used in there can wait until then.
    static bool Once(const Op &o) { return Info(o.kind).Has('R') || o.kind == OP_RETURN; }

    // The first stack that nothing is on.
    int First() const {
        auto n = 0;
        for (auto &s : scopes) {
            n = max(n, s.text + 1);
            for (auto id : s.on) n = max(n, number[id] + 1);
        }
        return n;
    }

    static bool Builds(const Op &o) { return o.kind == OP_BUILD_INIT || o.kind == OP_BUILD_ASSIGN || o.kind == OP_BUILD_APPEND; }

    // Whether what it builds lies on a stack until its end, or is text. A return has blocks
    // only for that, and has what they built until it is done.
    bool Open(const Op *o) {
        if (!o) return false;
        if (o->kind == OP_PRINT || o->kind == OP_BUILD_RESULT || o->kind == OP_RETURN) return true;
        return Builds(*o) && Grows(Typing { m, *f }.Of(o->args[0]));
    }

    // The first of the blocks that an exit leaves.
    size_t Target(const Op &o) const {
        if (o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) return 0;
        if (o.kind == OP_PRODUCE) return Closing();
        auto i = scopes.size();
        while (!scopes[--i].op || scopes[i].op->label != o.label) {}
        return i;
    }

    // The same for the end of the innermost. The block of a return is the last one, which
    // leaves all others: what is built in it can be made of the function's arrays.
    size_t Closing() const { return scopes.back().op && scopes.back().op->kind == OP_RETURN ? 0 : scopes.size() - 1; }

    Block Lower(const Block &b, const Op *of, int text = -1, bool last = true) {
        Block to { b.id, b.binders, b.sink };
        scopes.push_back({ of, text, last, {}, {} });
        for (auto &o : b.ops) {
            if (of && of->kind == OP_RETURN && Results(to, *of, o)) continue;
            last = &o == &b.ops.back();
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
            switch (o.kind) {
                case OP_DEFER: throw NotLowered { "a defer" };
                case OP_RETURN_FROM: throw NotLowered { "a return from" };
                case OP_RETURN: case OP_PRODUCE: case OP_BREAK: case OP_CONTINUE: {
                    auto scope = Target(o);
                    if (o.kind != OP_PRODUCE)
                        for (auto i = scope; i < scopes.size(); i++) if (Open(scopes[i].op)) throw NotLowered { "an array or text that is given up" };
                    if (o.blocks.empty()) Give(to, scope, o.pos);
                    break;
                }
                default: break;
            }
            to.ops.push_back(o);
            auto &made = to.ops.back();
            if (o.kind == OP_CALL) made.num = Free(o);
            if (o.kind == OP_MOVE) made.kind = OP_COPY;
            auto text = o.kind == OP_PRINT ? made.num = First() : -1;
            auto open = Open(&o);
            regions += open;
            for (size_t i = 0; i < o.blocks.size(); i++) {
                auto inner = Lower(o.blocks[i], &o, text, last);
                to.ops.back().blocks[i] = std::move(inner);
            }
            regions -= open;
            if (o.kind == OP_RETURN) { kept.clear(); given.clear(); }
            if (o.kind == OP_LOCAL)
                if (auto id = get<StorageRef>(o.args[0]).id; OnStack(f->storage[id].type)) scopes.back().later.push_back(id);
        }
        if (to.ops.empty() || !Info(to.ops.back().kind).Has('E')) Give(to, Closing(), -1);
        scopes.pop_back();
        return to;
    }

    // What a call may use. What it could leave behind, or would need once more for each round
    // of a recursion, is in the way.
    int Free(const Op &o) {
        auto &callee = m.functions[o.callee];
        auto taken = First();
        auto held = any_of(scopes.begin(), scopes.end(), [](auto &s) { return !s.on.empty(); });
        if (taken && f->cycle && callee.cycle == f->cycle) throw NotLowered { "an array on a data stack while the function calls itself" };
        if ((held || regions) && !from[o.callee].to.empty()) throw NotLowered { "an array on a data stack while a call can be left" };
        return taken;
    }
};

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
        if (auto made = Lowering { m, from }.Lower((int)i, why[i])) m.functions[i] = std::move(*made);
    }
    return why;
}

}  // namespace goose::hir
