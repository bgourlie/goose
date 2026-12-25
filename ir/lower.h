// Goose IR — makes MIR of HIR, function by function. ir/README.md says what MIR has that
// HIR has not: which data stack an array has its place on, from when to when, and which of
// them a call may use. What it does not cover yet stays HIR, and a module can have both.
#pragma once

namespace goose::hir {

// Up to this size C has an array of a fixed size in a variable of the function's own.
constexpr int64_t NATIVE_LIMIT = 4096;

struct Lowering {
    Module &m;
    const vector<Returning> &from;      // ReturnsFrom.
    const Function *f = nullptr;
    Function out;
    int taken = 0;                      // How many arrays have a place here, and so the first stack that is free.
    int regions = 0;                    // How many of those around build a T[>..].

    struct NotLowered { string why; };

    // A block around this, with the operation it is of, what has its place in it, and what of
    // it still needs one. HIR declares a statement's temporaries before all that the statement
    // does. A call before the first use can have the stack for itself.
    struct Scope { const Op *op; vector<int> on; vector<int> later; };
    vector<Scope> scopes;

    // Gives it, or says in `why` what is in the way.
    optional<Function> Lower(int index, string &why) {
        f = &m.functions[index];
        out = *f;
        taken = regions = 0;
        scopes.clear();
        try {
            if (f->declared) throw NotLowered { "it has no body here" };
            for (auto t : f->results) if (Grows(t)) throw NotLowered { "a result that grows" };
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
            for (auto j = scopes[i].on.size(); j--;) Do(b, OP_GIVE, scopes[i].on[j], pos);
    }

    // Whether an operation has to do with this storage, itself or in its blocks.
    static bool Uses(const Op &o, int id) {
        for (auto &a : o.args) {
            if (auto l = get_if<StorageRef>(&a); l && l->id == id) return true;
            if (auto p = get_if<Place>(&a); p && !p->onvalue && p->base == id) return true;
        }
        for (auto &b : o.blocks) for (auto &inner : b.ops) if (Uses(inner, id)) return true;
        return false;
    }

    static bool Builds(const Op &o) { return o.kind == OP_BUILD_INIT || o.kind == OP_BUILD_ASSIGN || o.kind == OP_BUILD_APPEND; }

    // Whether what it builds lies on a stack until its end, or is text.
    bool Open(const Op *o) {
        if (!o) return false;
        if (o->kind == OP_PRINT) return true;
        return Builds(*o) && Grows(Typing { m, *f }.Of(o->args[0]));
    }

    // The first of the blocks that an exit leaves.
    size_t Target(const Op &o) const {
        if (o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) return 0;
        if (o.kind == OP_PRODUCE) return scopes.size() - 1;
        auto i = scopes.size();
        while (!scopes[--i].op || scopes[i].op->label != o.label) {}
        return i;
    }

    Block Lower(const Block &b, const Op *of) {
        Block to { b.id, b.binders, b.sink };
        scopes.push_back({ of, {}, {} });
        for (auto &o : b.ops) {
            erase_if(scopes.back().later, [&](int id) {
                if (!Uses(o, id)) return false;
                Do(to, OP_TAKE, id, o.pos, taken++);
                scopes.back().on.push_back(id);
                return true;
            });
            switch (o.kind) {
                case OP_DEFER: throw NotLowered { "a defer" };
                case OP_RETURN_FROM: throw NotLowered { "a return from" };
                case OP_BUILD_RESULT: case OP_MOVE: throw NotLowered { "a result that grows" };
                case OP_RETURN: case OP_PRODUCE: case OP_BREAK: case OP_CONTINUE: {
                    auto scope = Target(o);
                    for (auto i = scope; i < scopes.size(); i++) if (Open(scopes[i].op)) throw NotLowered { "an array or text that is given up" };
                    Give(to, scope, o.pos);
                    break;
                }
                default: break;
            }
            to.ops.push_back(o);
            auto &made = to.ops.back();
            if (o.kind == OP_CALL) made.num = Free(o);
            auto open = Open(&o) && o.kind != OP_PRINT;
            regions += open;
            for (size_t i = 0; i < o.blocks.size(); i++) {
                auto inner = Lower(o.blocks[i], &o);
                to.ops.back().blocks[i] = std::move(inner);
            }
            regions -= open;
            if (o.kind == OP_LOCAL)
                if (auto id = get<StorageRef>(o.args[0]).id; OnStack(f->storage[id].type)) scopes.back().later.push_back(id);
        }
        if (to.ops.empty() || !Info(to.ops.back().kind).Has('E')) Give(to, scopes.size() - 1, -1);
        taken -= (int)scopes.back().on.size();
        scopes.pop_back();
        return to;
    }

    // What a call may use. What it could leave behind, or would need once more for each round
    // of a recursion, is in the way.
    int Free(const Op &o) {
        auto &callee = m.functions[o.callee];
        for (auto t : callee.results) if (Grows(t)) throw NotLowered { "a call that gives an array that grows" };
        for (auto l : callee.with) if (callee.storage[l].kind == L_OWNED) throw NotLowered { "a call that takes an array that grows" };
        if (taken && f->cycle && callee.cycle == f->cycle) throw NotLowered { "an array on a data stack while the function calls itself" };
        if ((taken || regions) && !from[o.callee].to.empty()) throw NotLowered { "an array on a data stack while a call can be left" };
        return taken;
    }
};

// Makes MIR of all functions that it can, and gives why it cannot of the others: "" for those
// that it has lowered.
inline vector<string> Lower(Module &m) {
    NumberCycles(m);
    auto from = ReturnsFrom(m);
    vector<string> why(m.functions.size());
    for (size_t i = 0; i < why.size(); i++) {
        if (m.functions[i].mir) continue;
        if (auto made = Lowering { m, from }.Lower((int)i, why[i])) m.functions[i] = std::move(*made);
    }
    return why;
}

}  // namespace goose::hir
