// Goose IR — writes out what each exit does, for lower.h: which defers run, which regions are
// given up, and that a `return … from` can come through a call. All of it stands in front of
// the exit then, which only goes on somewhere else (ir/README.md, MIR).
//
// Where the storage of a block ends, if it has any, there is a mark: a `give` of nothing, with
// the number of the block. It is a `keep result` where a return is complete. lower.h knows what
// is on the data stacks then, and puts the gives there.
#pragma once

#include "verify.h"

namespace goose::hir {

// Why something is not made into MIR.
struct NotLowered { string why; };

struct Exits {
    Module &m;
    const vector<Returning> &from;      // ReturnsFrom.
    const Function &f;
    Function out;

    // More operations than this is no function that somebody wrote.
    static constexpr int LARGEST = 200000;

    // What each value, storage and so on is called now. The first copy of a defer has the
    // names that are in the defer, and each other one has new ones.
    struct Names { vector<int> now; set<string> taken; map<string, int> last; };
    Names values, storage, sinks, labels;
    set<int> ops, blocks;               // The numbers that are taken.
    int depth = 0;                      // How many blocks are around what is being written.

    // Each time that a defer is written: in which other one that is, and what has been declared
    // by then, at its begin and at its end.
    struct Run { const Op *defer; int outer; size_t begin, end; };
    vector<Run> runs;
    int run = -1;                       // The one that is being written.
    // All storage in the order in which it is declared. `first`: what it is a copy of, or itself.
    struct Declared { int first, id, run; };
    vector<Declared> declared;
    map<int, vector<size_t>> copies;    // Where that is, for each `first`.
    set<int> over;                      // Storage that had ended when a defer runs that is written where it has not.

    // Which results of a return are complete, each with the sink of a region that built it.
    // `unsure`: it depends on the way whether others are.
    struct Results { map<int, int> built; bool unsure = false; };

    // The blocks around this one, with the operation each is of and its number.
    struct Scope {
        const Op *op;
        int block;
        bool stores;                    // It has storage.
        int sink;                       // What it builds, unless that is given up already.
        vector<const Op *> defers;      // Those that it has come past.
        vector<int> storage;            // What it has declared.
        Results results;                // Of a return.
    };
    vector<Scope> scopes;
    map<int, vector<Results>> broken;   // Of each label, what was complete at each break to it.

    Exits(Module &_m, const vector<Returning> &_from, const Function &_f) : m(_m), from(_from), f(_f), out(_f) {
        Begin(values, f.values, [](auto &v) { return v.name; });
        Begin(storage, f.storage, [](auto &s) { return s.name; });
        Begin(sinks, f.sinks, [](auto &s) { return s.name; });
        Begin(labels, f.labels, [](auto &l) { return l; });
        for (auto v : f.params) values.now[v] = v;
        for (auto l : f.with) storage.now[l] = l;
        for (size_t l = 0; l < f.storage.size(); l++) if (f.storage[l].kind == L_GLOBAL) storage.now[l] = (int)l;
        out.body = Walk(f.body, nullptr);
        for (auto &d : declared) out.storage[d.id].roots = Lead(f.storage[d.first].roots, -1, d.run);
        for (auto l : f.with) out.storage[l].roots = Lead(f.storage[l].roots, -1);
    }

    // What roots say of this function's storage, in terms of its copies. `function`: how they name
    // the function. `at`: the run of a defer that they are used in.
    Roots Lead(const Roots &roots, int function, int at = -1) const {
        Roots to;
        for (auto r : roots) {
            // What nothing uses can name anything.
            if (r.function != function || r.cls || !InRange(f.storage, r.storage) || f.storage[r.storage].kind != L_LOCAL) { to.push_back(r); continue; }
            auto all = copies.find(r.storage);
            vector<int> there;
            if (all != copies.end()) {
                // In the innermost defer that both are in, only what this copy of it has declared is meant.
                auto in = Around(at), other = Around(declared[all->second[0]].run);
                size_t both = 0;
                while (both < in.size() && both < other.size() && runs[in[both]].defer == runs[other[both]].defer) both++;
                auto [begin, end] = both ? pair { runs[in[both - 1]].begin, runs[in[both - 1]].end } : pair { (size_t)0, declared.size() };
                for (auto i = lower_bound(all->second.begin(), all->second.end(), begin); i != all->second.end() && *i < end; ++i) there.push_back(declared[*i].id);
            }
            // What lasts longer than all that is in a block can now be shorter than that, or longer than nothing.
            if (r.how == Root::OUTLIVES && (there.empty() || over.count(r.storage))) return {};
            for (auto id : there) {
                r.storage = id;
                to.push_back(r);
            }
        }
        if (to.empty() && !roots.empty()) to.push_back(Root { Root::NOWHERE });
        // It did not say before what the class is.
        if (NamesClass(to) && !NamesClass(roots)) return {};
        return to;
    }

private:
    vector<int> Around(int at) const {
        vector<int> in;
        for (; at >= 0; at = runs[at].outer) in.insert(in.begin(), at);
        return in;
    }

    // ---- Names ----

    template<typename T, typename F> static void Begin(Names &n, const vector<T> &table, F name) {
        n.now.assign(table.size(), -1);
        for (auto &t : table) n.taken.insert(name(t));
    }
    static string &NameIn(string &s) { return s; }
    template<typename T> static string &NameIn(T &t) { return t.name; }

    template<typename T> int Define(Names &n, vector<T> &table, int id) {
        auto &now = n.now[id];
        if (now < 0) return now = id;
        auto copy = table[id];
        auto &name = NameIn(copy);
        auto base = name.substr(0, name.find('#'));
        auto &last = n.last.insert({ base, 1 }).first->second;
        do name = cat(base, "#", ++last); while (!n.taken.insert(name).second);
        table.push_back(std::move(copy));
        return now = (int)table.size() - 1;
    }
    static int Number(set<int> &taken, int id, int &next) { return taken.insert(id).second ? id : next++; }

    Val Now(Val v) const {
        if (!v.Immediate()) v.id = values.now[v.id];
        return v;
    }
    Operand Now(const Operand &a) const {
        if (auto v = get_if<Val>(&a)) return Now(*v);
        if (auto l = get_if<StorageRef>(&a)) return StorageRef { storage.now[l->id] };
        if (auto s = get_if<SinkRef>(&a)) return SinkRef { sinks.now[s->id] };
        if (auto p = get_if<Place>(&a)) {
            auto q = *p;
            q.base = (q.onvalue ? values : storage).now[q.base];
            for (auto &s : q.steps) if (s.kind == S_INDEX) { s.index = Now(s.index); s.limit = Now(s.limit); }
            return q;
        }
        return a;
    }

    Op New(OpKind kind, int pos, int num = -1) {
        if (out.nextop > LARGEST) throw NotLowered { "too many exits" };
        Op o;
        o.kind = kind;
        o.id = out.nextop++;
        o.pos = pos;
        o.num = num;
        return o;
    }

    // ---- What is there ----

    static bool Returns(const Op *o) { return o && (o->kind == OP_RETURN || o->kind == OP_RETURN_FROM); }
    static bool Regional(const Op *o) { return o && Info(o->kind).Has('R'); }
    static bool Ends(const Block &b) { return !b.ops.empty() && Info(b.ops.back().kind).Has('E'); }

    TypeId TypeOf(const Operand &a) const { return Typing { m, f }.Of(a); }

    // Whether what a region has built has to be given up, if it is left. An array of a fixed
    // size has no contents then, which nobody can see.
    bool Open(const Op *o) const {
        return Regional(o) && (o->kind == OP_BUILD_RESULT || o->kind == OP_PRINT || m.types[TypeOf(o->args[0])].kind == T_GROW);
    }

    // The first of the blocks that an exit to the label leaves, or -1: it is further in.
    int Labelled(int label) const {
        for (auto i = scopes.size(); i-- > 0;) if (scopes[i].op && scopes[i].op->label == label && !scopes[i].op->blocks.empty()) return (int)i;
        return -1;
    }

    // Whether something in an operation can leave it for what is in the block with this number.
    bool GoesTo(const Op &o, size_t scope) const {
        if ((o.kind == OP_BREAK || o.kind == OP_CONTINUE) && Labelled(o.label) > (int)scope) return true;
        for (auto &b : o.blocks) for (auto &inner : b.ops) if (GoesTo(inner, scope)) return true;
        return false;
    }

    // The return that a `build result` here belongs to, or in the block with this number.
    Results *OfReturn(size_t scope) {
        for (auto i = scope + 1; i-- > 0;) if (Returns(scopes[i].op)) return &scopes[i].results;
        return nullptr;
    }
    Results *OfReturn() { return OfReturn(scopes.size() - 1); }

    // Whether a region further in has built the result that this block builds, so that there
    // is nothing of this one any more.
    bool Replaced(size_t scope) {
        auto op = scopes[scope].op;
        if (scopes[scope].sink < 0 || op->kind != OP_BUILD_RESULT) return false;
        auto &r = *OfReturn(scope);
        if (r.built.count(op->num)) return true;
        if (r.unsure) throw NotLowered { "a result that may be complete when it is given up" };
        return false;
    }

    // Whether something in an operation writes to a sink.
    static bool Writes(const Op &o, int sink) {
        for (auto &a : o.args) if (auto s = get_if<SinkRef>(&a); s && s->id == sink) return true;
        for (auto &b : o.blocks) for (auto &inner : b.ops) if (Writes(inner, sink)) return true;
        return false;
    }
    static Results Either(const vector<Results> &ways) {
        if (ways.empty()) return {};            // Nothing goes on there.
        auto both = ways[0];
        for (auto &w : ways) {
            both.unsure |= w.unsure;
            for (auto &[n, _] : w.built) both.unsure |= !both.built.count(n);
            erase_if(both.built, [&](auto &b) { return !w.built.count(b.first) && (both.unsure = true); });
        }
        return both;
    }

    // ---- The copy ----

    // Around what is written into another block.
    void Deeper() { if (++depth > MAXDEPTH) throw NotLowered { "blocks nested too deeply, with what the exits do" }; }

    Block Walk(const Block &b, const Op *of) {
        Deeper();
        Block to { Number(blocks, b.id, out.nextblock), {}, -1, {} };
        for (auto v : b.binders) to.binders.push_back(Define(values, out.values, v));
        if (b.sink >= 0) to.sink = Define(sinks, out.sinks, b.sink);
        auto stores = any_of(b.ops.begin(), b.ops.end(), [](auto &o) { return o.kind == OP_LOCAL; });
        scopes.push_back({ of, to.id, stores, Open(of) ? to.sink : -1, {}, {}, {} });
        for (auto &o : b.ops) Do(to, o);
        if (!Ends(b)) End(to, -1);
        scopes.pop_back();
        depth--;
        return to;
    }

    void Do(Block &to, const Op &o) {
        vector<Scope> around;
        if (o.kind == OP_RETURN) around = scopes;
        switch (o.kind) {
            case OP_DEFER: scopes.back().defers.push_back(&o); return;
            case OP_PRODUCE: End(to, o.pos); break;
            case OP_BREAK: case OP_CONTINUE: {
                auto i = (size_t)Labelled(o.label);
                if (o.kind == OP_BREAK)
                    for (auto j = i; j-- > 0;) if (Returns(scopes[j].op)) { broken[scopes[i].op->id].push_back(scopes[j].results); break; }
                Leave(to, i, o.pos);
                break;
            }
            case OP_RETURN: case OP_RETURN_FROM:
                if (o.blocks.empty()) { Leave(to, 0, o.pos); break; }
                for (auto &s : scopes) if (s.sink >= 0 && Writes(o, s.op->blocks[0].sink)) throw NotLowered { "a return that writes to what it leaves" };
                if (o.kind == OP_RETURN) MakeRoom(to, o);
                break;
            case OP_BUILD_INIT: case OP_BUILD_ASSIGN: case OP_BUILD_RESULT: Within(o); break;
            default: break;
        }
        auto copy = o;
        copy.id = Number(ops, o.id, out.nextop);
        if (out.nextop > LARGEST) throw NotLowered { "too many exits" };
        copy.blocks.clear();
        for (auto &a : copy.args) if (o.kind != OP_LOCAL) a = Now(a);
        if (o.kind == OP_LOCAL) {
            auto id = get<StorageRef>(o.args[0]).id, now = Define(storage, out.storage, id);
            copies[id].push_back(declared.size());
            declared.push_back({ id, now, run });
            scopes.back().storage.push_back(id);
            copy.args[0] = StorageRef { now };
        }
        if (o.label >= 0) copy.label = o.blocks.empty() ? labels.now[o.label] : Define(labels, out.labels, o.label);
        Blocks(copy, o);
        auto built = o.kind == OP_RETURN_FROM && !o.blocks.empty();
        if (built || (o.kind == OP_CALL && !from[o.callee].to.empty())) {
            Block left { out.nextblock++, {}, -1, {} };
            Deeper();
            // The return need not come to its end.
            if (!built || !Ends(o.blocks[0]) || o.blocks[0].ops.back().kind == OP_PRODUCE) Leave(left, 0, o.pos);
            depth--;
            left.ops.push_back(New(OP_LEAVE, o.pos));
            copy.blocks.push_back(std::move(left));
        }
        for (auto &v : copy.results) v = Define(values, out.values, v);
        if (o.kind == OP_RETURN) scopes = std::move(around);
        if (o.kind == OP_BUILD_RESULT) OfReturn()->built[o.num] = copy.blocks[0].sink;
        to.ops.push_back(std::move(copy));
    }

    // And which results are complete after it.
    void Blocks(Op &copy, const Op &o) {
        auto results = Returns(&o) ? nullptr : OfReturn();
        if (!results || o.blocks.empty()) {
            for (auto &b : o.blocks) copy.blocks.push_back(Walk(b, &o));
            return;
        }
        auto before = *results;                 // `scopes` may move.
        vector<Results> ways;
        auto loops = o.kind == OP_COUNT || o.kind == OP_FOR || o.kind == OP_FOR_REF;
        for (auto &b : o.blocks) {
            *OfReturn() = before;
            copy.blocks.push_back(Walk(b, &o));
            if (o.kind != OP_LOOP && (!Ends(b) || b.ops.back().kind == OP_PRODUCE)) ways.push_back(*OfReturn());
        }
        if (loops) ways.push_back(before);
        for (auto &w : broken[o.id]) ways.push_back(w);
        broken.erase(o.id);
        *OfReturn() = Either(ways);
    }

    // ---- What is given up ----

    void GiveUp(Block &to, int &sink, int pos) {
        if (sink < 0) return;
        to.ops.push_back(New(OP_DROP, pos));
        to.ops.back().args = { SinkRef { sink } };
        sink = -1;
    }
    // The results that a return has built.
    void GiveUp(Block &to, Results &results, int pos) {
        if (results.unsure) throw NotLowered { "a result that may be complete when its return is left" };
        for (auto &[n, sink] : results.built) GiveUp(to, sink, pos);
        results.built.clear();
    }

    // A region writes over what one around it for the same array has built, which is not needed
    // any more. That is so only if the one around it does not go on when this one is given up.
    void Within(const Op &o) {
        for (auto i = scopes.size(); i-- > 0;) {
            auto other = scopes[i].op;
            if (o.kind == OP_BUILD_RESULT && Returns(other)) return;
            if (!other || other->kind != o.kind || !Same(o, *other)) continue;
            if (GoesTo(o, i)) throw NotLowered { "an array that goes on being built when it is given up further in" };
        }
    }
    // Whether both may build the same array.
    bool Same(const Op &a, const Op &b) const {
        if (a.kind == OP_BUILD_RESULT) return a.num == b.num;
        if (a.kind == OP_BUILD_INIT) return a.args == b.args;
        // What is captured can have two names here.
        auto &p = get<Place>(a.args[0]), &q = get<Place>(b.args[0]);
        auto Own = [&](const Place &p) { return !p.onvalue && p.steps.empty() && f.storage[p.base].kind == L_LOCAL; };
        return Own(p) && Own(q) ? p.base == q.base : TypeOf(p) == TypeOf(q);
    }

    // A return builds its results where one around it, or a region for an array that is a
    // result, has begun to build others. These go first, unless the way can lead back there.
    void MakeRoom(Block &to, const Op &ret) {
        for (auto i = scopes.size(); i-- > 0;) {
            auto back = GoesTo(ret, i);
            auto &s = scopes[i];
            if (Returns(s.op) && (s.results.unsure || !s.results.built.empty())) {
                if (back) throw NotLowered { "a return that can be left for the one around it" };
                GiveUp(to, s.results, ret.pos);
            }
            if (Replaced(i)) s.sink = -1;
            if (s.sink < 0) continue;
            if (!back) GiveUp(to, s.sink, ret.pos);
            else if (s.op->kind == OP_BUILD_RESULT) throw NotLowered { "a return that can be left for the one around it" };
        }
    }

    // ---- Exits ----

    // Before a block's own end. That of a return is the end of all. A `return … from` has a left
    // block for what is around it.
    void End(Block &to, int pos) {
        auto op = scopes.back().op;
        Leave(to, op && op->kind == OP_RETURN ? 0 : scopes.size() - 1, pos, true);
    }

    // Before the way out of the blocks from the innermost to that of `scope`. `ends`: the
    // innermost has done all that it was to do.
    void Leave(Block &to, size_t scope, int pos, bool ends = false) {
        auto around = scopes;
        auto complete = ends && scopes.back().op && scopes.back().op->kind == OP_RETURN;
        for (auto i = around.size(); i-- > scope;) {
            scopes.resize(i + 1);
            auto defers = std::move(scopes[i].defers);
            scopes[i].defers.clear();
            if (!defers.empty()) for (auto j = i + 1; j < around.size(); j++) over.insert(around[j].storage.begin(), around[j].storage.end());
            for (; !defers.empty(); defers.pop_back()) {
                auto &d = *defers.back();
                auto does = New(OP_SCOPE, d.pos);
                runs.push_back({ &d, run, declared.size(), 0 });
                run = (int)runs.size() - 1;
                does.blocks.push_back(Walk(d.blocks[0], &d));
                runs[run].end = declared.size();
                run = runs[run].outer;
                to.ops.push_back(std::move(does));
            }
            if (scopes[i].stores) to.ops.push_back(New(complete ? OP_KEEP_RESULT : OP_GIVE, pos, scopes[i].block));
            if (ends && i + 1 == around.size()) continue;
            if (Replaced(i)) scopes[i].sink = -1;
            GiveUp(to, scopes[i].sink, pos);
            if (Returns(scopes[i].op)) GiveUp(to, scopes[i].results, pos);
        }
        scopes = around;
    }
};

}  // namespace goose::hir
