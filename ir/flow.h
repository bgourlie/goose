// Goose IR — goes through a function the way it runs, without running it, for what
// has to know what may be so at a point of the program: the verifier's last part
// (verify.h), assigned.h and leads.h. And a problem, as all of them report it.
//
// To this, a loop may run any number of times, and an `if` go either way.
#pragma once
#include "does.h"

namespace goose::hir {

struct Problem {
    string function;
    int op = -1, pos = -1;
    string where, message;      // The operation's text, and what is wrong.
};

// `in main, a.goose:3: load @x: @x has no contents yet`
inline string ProblemText(const Module &m, const Problem &p) {
    string s;
    if (!p.function.empty()) Append(s, "in ", p.function);
    if (p.pos >= 0 && (size_t)p.pos < m.positions.size()) {
        auto &pos = m.positions[p.pos];
        Append(s, ", ", pos.file >= 0 && (size_t)pos.file < m.files.size() ? m.files[pos.file].name : "?", ":", pos.line);
    }
    if (!s.empty()) s += ": ";
    if (!p.where.empty()) Append(s, p.where, ": ");
    return s + p.message;
}

// What the parts share: where they are, and what they found.
struct Checks {
    Module &m;
    vector<Problem> &problems;
    const Function *f = nullptr;
    const Op *op = nullptr;

    Problem Here(const string &message) {
        Problem p { f ? f->name : "" };
        p.message = message;
        if (op) {
            p.op = op->id;
            p.pos = op->pos;
            p.where = OpText(m, *f, *op);
        } else if (f) {
            p.pos = f->pos;
        }
        return p;
    }
    void Bad(const string &message) { problems.push_back(Here(message)); }

    string ValueName(const Val &v) const { Printer p { m, f }; p.Print(v); return std::move(p.s); }
    string StorageName(int id) const { return "@" + f->storage[id].name; }
    string SinkName(int id) const { return "$" + f->sinks[id].name; }
    string An(TypeId t) const {
        auto text = TypeText(m, t);
        return cat(text[0] == 'i' ? "an " : "a ", text);
    }
};

// Goes through a function the way it runs, and through the block of a defer
// wherever the defer runs. `T` is what may be so of one thing at a point. Several
// ways to get there are joined with |=, which may only ever add to it, and not
// without end.
//
// Does() says what an operation does to what is known. For those that only say
// where to go next it has Control().
template<typename T> struct FlowWalk : Checks {
    FlowWalk(Module &_m, vector<Problem> &_problems) : Checks { _m, _problems } {}
    virtual void Does(const Op &o) = 0;
    // An iteration of a loop begins, of which there may be another.
    virtual void Begins(const Op &) {}
    // A block ends, or is left, and its defers have run.
    virtual void Ends(size_t) {}

    // The T of each storage, and behind those what is known only further in. A
    // state further in only has more at its end.
    struct State {
        bool reached = false;
        vector<T> has;
        auto operator<=>(const State &) const = default;
    };

    // Brings in another way to a point where `n` things are known.
    static void Join(State &to, const State &from, size_t n) {
        if (!from.reached) return;
        if (!to.reached) {
            to = { true, { from.has.begin(), from.has.begin() + n } };
            return;
        }
        for (size_t i = 0; i < n; i++) to.has[i] |= from.has[i];
    }

    State at;

    // The regions around this that build an array, for who keeps track of them:
    // where in the state it is what is known of it, how many returns are around it,
    // if it builds a result, and where it is whether it has been given up.
    struct Region { const Op *op; size_t known, ret, dropped; };
    vector<Region> regions;

    // The blocks around this, and the defers they have come past.
    struct Scope { size_t known, regions; vector<const Op *> defers; vector<int> locals; };
    vector<Scope> scopes;

    // Where a break or continue to each label leads: out of which block, and
    // what is known there.
    struct Target { size_t scope; State broken, continued; };
    vector<Target> targets;

    // What is known where an iteration of each loop begins. It is kept while
    // the loops around that one are gone through again, and only ever gets
    // less, so nested loops do not multiply the work.
    map<pair<int, int>, State> heads;

    // A defer runs at each exit, and does the same wherever the same is known.
    // So each has to be gone through once for that, and the loops in it are
    // others each time (`run`, 0 outside of defers). `asis` is for who looks at
    // the block of a defer where it is written as well.
    struct Ran { State after; vector<Problem> problems; };
    map<tuple<int, bool, State>, Ran> ran;
    int run = 0, runs = 0;
    bool asis = false;

    void Run(const Function &fn, vector<T> has) {
        f = &fn;
        op = nullptr;
        targets.assign(fn.labels.size(), {});
        regions.clear();
        scopes.clear();
        heads.clear();
        ran.clear();
        run = runs = 0;
        at = { true, std::move(has) };
        Walk(fn.body);
    }

    // The same mistake can be found more than once: at each exit that runs a
    // defer, or before and after a region.
    void Found(const Problem &p) {
        auto Same = [&](auto &q) { return p.function == q.function && p.op == q.op && p.message == q.message; };
        if (none_of(problems.begin(), problems.end(), Same)) problems.push_back(p);
    }
    void Bad(const string &message) { Found(Here(message)); }

    void Walk(const Block &b) {
        scopes.push_back({ at.has.size(), regions.size(), {}, {} });
        const Op *before = nullptr;
        for (auto &o : b.ops) {
            op = &o;
            // Whether a call returns is not known here.
            if (o.kind == OP_UNREACHABLE && at.reached && !(before && before->kind == OP_CALL)) Bad("it can be reached");
            Does(o);
            if (o.kind == OP_LOCAL) scopes.back().locals.push_back(get<StorageRef>(o.args[0]).id);
            before = &o;
        }
        Defers(scopes.back().defers);
        if (at.reached) Ends(scopes.size() - 1);
        scopes.pop_back();
    }

    void Defers(vector<const Op *> defers) {
        auto cur = op;
        for (; !defers.empty() && at.reached; defers.pop_back()) {
            tuple key { defers.back()->id, asis, at };
            auto known = ran.find(key);
            if (known == ran.end()) {
                vector<Problem> others;
                swap(problems, others);
                auto outer = exchange(run, ++runs);
                Walk(defers.back()->blocks[0]);
                run = outer;
                swap(problems, others);
                known = ran.insert({ key, { at, others } }).first;
            }
            at = known->second.after;
            for (auto &p : known->second.problems) Found(p);
        }
        op = cur;
    }

    // An exit that leaves the blocks from the innermost to that of the scope
    // given. Gives what is known then. Nothing goes on after it here.
    State Leave(size_t scope) {
        auto within = regions;
        auto known = at.has.size();
        for (auto i = scopes.size(); i-- > scope;) {
            regions.resize(scopes[i].regions);
            at.has.resize(scopes[i].known);
            Defers(scopes[i].defers);
            if (at.reached) Ends(i);
        }
        regions = within;
        auto left = at;
        at.has.resize(known);
        at.reached = false;
        return left;
    }

    // The same where the function is left, if the operation says itself what is done then.
    State leaving;
    State Leave(const Op &o) {
        auto left = LeftBlock(o);
        if (!left) return Leave(0);
        // It need not come to its end.
        auto outer = exchange(leaving, State { false, at.has });
        auto cur = op;
        Walk(*left);
        op = cur;
        return exchange(leaving, outer);
    }

    void Control(const Op &o) {
        switch (o.kind) {
            case OP_LEAVE:
                leaving = Leave(0);
                break;
            case OP_PRINT:
            case OP_SCOPE:
                Walk(o.blocks[0]);
                break;
            case OP_IF: {
                auto other = at;
                Walk(o.blocks[0]);
                swap(at, other);
                Walk(o.blocks[1]);
                Join(at, other, other.has.size());
                break;
            }
            case OP_BLOCK:
            case OP_LOOP:
            case OP_FOR:
            case OP_FOR_REF:
            case OP_COUNT:
                Repeated(o);
                break;
            case OP_DEFER:
                scopes.back().defers.push_back(&o);
                break;
            case OP_BREAK:
            case OP_CONTINUE: {
                auto left = Leave(targets[o.label].scope);
                auto &to = targets[o.label];
                Join(o.kind == OP_BREAK ? to.broken : to.continued, left, left.has.size());
                break;
            }
            case OP_ABORT:
            case OP_EXIT:
            case OP_UNREACHABLE:
                at.reached = false;
                break;
            default:
                break;
        }
    }

    void Repeated(const Op &o) {
        auto known = at.has.size(), found = problems.size();
        Target none, &to = o.label >= 0 ? targets[o.label] : none;
        auto Body = [&]() {
            to = { scopes.size(), {}, {} };
            if (o.kind != OP_BLOCK) Begins(o);
            Walk(o.blocks[0]);
            op = &o;
        };
        if (o.kind == OP_BLOCK) {
            Body();
            Join(at, to.broken, known);
            return;
        }
        auto &head = heads[{ run, o.id }];
        Join(head, at, known);
        if (!head.reached) head = at;
        for (;;) {
            at = head;
            Body();
            // Around again, if what comes round is not what went in.
            auto again = head;
            Join(again, at, known);
            Join(again, to.continued, known);
            if (again == head) break;
            head = again;
            problems.resize(found);
        }
        at = head;
        if (o.kind == OP_LOOP) at.reached = false;
        Join(at, to.broken, known);
    }

    // Whether this gives storage contents, and needs none that are there.
    static bool Defines(const Op &o, const Place &p) {
        return !p.onvalue && p.steps.empty() && any_of(o.args.begin(), o.args.end(), [&](auto &a) { return get_if<Place>(&a) == &p && DoesTo(o, &a - o.args.data()) == WRITES; });
    }

    // An array of a fixed size can be filled an element at a time, so its parts
    // are something else than the whole.
    bool InParts(const Op &o, const Place &p) const {
        if (m.types[f->storage[p.base].type].kind != T_FIXED) return false;
        return !p.steps.empty() || o.kind == OP_SLICE;
    }
};

}  // namespace goose::hir
