// Goose IR — where references and slices may lead (docs/design/ir.md §4.6, §10):
// of each value, the storage that it may lead into, and of each access, the storage
// that it may be to. This does not look at the roots that the checker gave.
//
// A function is gone through once for all its calls. So what it is given has names
// of its own: *%p is the storage that %p led into when the function began, **%p what
// the references in that led into then, and *@s the same for storage that it was
// handed. A call says what these are in terms of the caller. Two of them may be the
// same storage, which follows from the calls as well.
//
// An array is one thing here: which element a reference is in, or leads to, is not
// told apart.
//
// Watcher runs a program, and compares.
#pragma once

namespace goose::hir {

// Some of a function's names for storage, in order.
struct Places {
    vector<int> all;
    auto operator<=>(const Places &) const = default;
    bool Has(int name) const { return binary_search(all.begin(), all.end(), name); }
    bool Empty() const { return all.empty(); }
    void operator|=(const Places &more) {
        if (more.Empty()) return;
        vector<int> both;
        set_union(all.begin(), all.end(), more.all.begin(), more.all.end(), back_inserter(both));
        all = std::move(both);
    }
    auto begin() const { return all.begin(); }
    auto end() const { return all.end(); }
};

struct LeadsTo : FlowWalk<Places> {
    static constexpr int TEXT = 0;      // All text is taken for one storage.

    // Storage of the function, or with a level, what is reached in so many steps
    // from what is in it, or from a parameter, when the function begins.
    struct Name {
        int storage = -1, param = -1, level = 0;
        int next = -1;                  // What is in it leads into this when the function begins.
        // Where in the state it is what is in it, and what was written to it. -1 if it holds
        // no references.
        int in = -1, written = -1;
    };

    struct Known {
        vector<Name> names;             // By number. That of storage is its own and 1.
        vector<int> handed;             // Those of storage that the caller has.
        vector<int> slots;              // Of each value, where in the state it is, or -1 if it is no reference.
        vector<int> holding;            // The names of what holds references.
        size_t size = 0;                // Of the state, outside of any region.
        set<pair<int, int>> same;       // Which of what is handed may be the same storage. Both ways.
        // By the function that an exit leads to, what is so there: what is in the storage
        // that it is handed, what was written to each name in `handed`, and the results.
        map<int, State> exits;
        set<int> callers;
        bool called = false;

        // The answers, whichever way the function goes.
        vector<Places> values;          // Of each value, where it may lead.
        vector<Places> reached;         // Of each operation with a place, where that may be.
        vector<Places> over;            // Of each loop over a slice in storage, where the elements may be.
        vector<vector<Places>> holds;   // Of each that writes references: after it, what is in all of `holding`. If `keeps`.
    };
    vector<Known> known;                // Of each function.
    bool keeps = false;                 // Whether to fill `holds`. It is large, and only for Watcher.

    int fn = -1;
    Known *k = nullptr;                 // Of this one.
    set<int> todo;
    vector<size_t> sinks;               // Where in the state it is what was written to each.
    vector<const Op *> labelled;
    struct Around { const Op *op; size_t results; };
    vector<Around> around;              // What a `produce` may give its values to.
    vector<size_t> returns;             // Where in the state the results of the returns around this are.

    using FlowWalk::FlowWalk;

    // How many references there are one behind the other. A value that a pass has left
    // behind may have any type.
    int Depth(TypeId t) const {
        auto n = 0;
        for (; InRange(m.types, t); t = m.types[t].sub) n += m.types[t].kind == T_REF || m.types[t].kind == T_SLICE;
        return n;
    }

    void Find() {
        known.resize(m.functions.size());
        for (size_t i = 0; i < known.size(); i++) {
            auto &g = m.functions[i];
            auto &of = known[i];
            of.names.push_back({});
            for (size_t l = 0; l < g.storage.size(); l++) of.names.push_back({ (int)l });
            for (auto l : g.with) if (g.storage[l].kind != L_OWNED) of.handed.push_back(l + 1);
            auto Levels = [&](Name name, TypeId t) {
                for (auto n = Depth(t); name.level < n;) {
                    name.level++;
                    if (name.level > 1) of.names.back().next = (int)of.names.size();
                    of.handed.push_back((int)of.names.size());
                    of.names.push_back(name);
                }
            };
            for (size_t p = 0; p < g.params.size(); p++) Levels({ -1, (int)p }, g.values[g.params[p]].type);
            for (auto l : g.with) {
                if (Depth(g.storage[l].type)) of.names[l + 1].next = (int)of.names.size();
                Levels({ l }, g.storage[l].type);
            }
            for (size_t n = 1; n < of.names.size(); n++) {
                auto &name = of.names[n];
                if (name.level ? name.next < 0 : !Depth(g.storage[name.storage].type)) continue;
                name.in = (int)of.size++;
                name.written = (int)of.size++;
                of.holding.push_back((int)n);
            }
            for (auto &v : g.values) of.slots.push_back(Depth(v.type) ? (int)of.size++ : -1);
            of.values.resize(g.values.size());
            of.reached.resize(g.nextop);
            of.over.resize(g.nextop);
            of.holds.resize(g.nextop);
        }
        if (auto main = m.FindFunction("main"); main >= 0) todo.insert(main);
        while (!todo.empty()) {
            // A function that is called comes after most of its callers.
            fn = *todo.rbegin();
            todo.erase(fn);
            Function();
        }
    }

    void Function() {
        auto &g = m.functions[fn];
        k = &known[fn];
        k->called = true;
        sinks.assign(g.sinks.size(), 0);
        labelled.assign(g.labels.size(), nullptr);
        vector<Places> has(k->size);
        for (size_t n = 0; n < k->names.size(); n++) {
            auto &name = k->names[n];
            if (name.next >= 0) has[name.in] = { { name.next } };
            if (name.level != 1 || name.param < 0) continue;
            auto p = g.params[name.param];
            has[k->slots[p]] = k->values[p] = { { (int)n } };
        }
        Run(g, std::move(has));
    }

    // ---- What is so at a point ----

    Places Of(const Operand &o) const {
        auto &v = get<Val>(o);
        return v.Immediate() || k->slots[v.id] < 0 ? Places {} : at.has[k->slots[v.id]];
    }

    // What is in some storage.
    Places In(const Places &where) const {
        Places all;
        for (auto n : where) if (auto i = k->names[n].in; i >= 0) all |= at.has[i];
        return all;
    }

    // The storage that a place is in, and its type.
    pair<Places, TypeId> Where(const Place &p) const {
        auto t = p.onvalue ? f->values[p.base].type : f->storage[p.base].type;
        Places in { { p.base + 1 } };
        for (size_t i = 0; i < p.steps.size(); i++) {
            // A value has led there already.
            if (!i && p.onvalue) in = at.has[k->slots[p.base]];
            else if (m.types[t].kind == T_REF || m.types[t].kind == T_SLICE) in = In(in);
            t = m.types[t].sub;
        }
        return { in, t };
    }

    // The storage that the elements of an array or slice are in.
    Places Elements(const Operand &o) const {
        auto p = get_if<Place>(&o);
        if (!p) return Of(o);
        auto [in, t] = Where(*p);
        return m.types[t].kind == T_SLICE ? In(in) : in;
    }

    bool Refers(const Operand &o) const { auto &v = get<Val>(o); return !v.Immediate() && k->slots[v.id] >= 0; }

    void Gives(int value, const Places &p) {
        if (k->slots[value] < 0) return;
        at.has[k->slots[value]] = p;
        k->values[value] |= p;
    }

    void Holds(const Op &o) {
        if (!keeps) return;
        auto &all = k->holds[o.id];
        all.resize(k->holding.size());
        for (size_t i = 0; i < all.size(); i++) all[i] |= at.has[k->names[k->holding[i]].in];
    }

    void Empty(int name) { if (auto i = k->names[name].in; i >= 0) at.has[i] = {}; }

    // Brings `what` into some of `where`. So it may also be in what may be the same.
    template<typename F> void Put(const Places &where, const Places &what, F &&skip) {
        if (what.Empty()) return;
        for (auto n : where) {
            at.has[k->names[n].written] |= what;
            if (!skip(n)) at.has[k->names[n].in] |= what;
            for (auto i = k->same.lower_bound({ n, 0 }); i != k->same.end() && i->first == n; i++)
                if (!skip(i->second)) at.has[k->names[i->second].in] |= what;
        }
    }
    void Put(const Places &where, const Places &what) { Put(where, what, [](int) { return false; }); }

    // ---- Operations ----

    void Does(const Op &o) override {
        if (!at.reached) return;
        const Place *place = nullptr;       // None has two.
        for (auto &a : o.args) if (auto p = get_if<Place>(&a)) place = p;
        auto whole = place && !place->onvalue && place->steps.empty();
        Places where;
        if (place) k->reached[o.id] |= where = Where(*place).first;
        switch (o.kind) {
            case OP_LOCAL:
                Empty(get<StorageRef>(o.args[0]).id + 1);
                break;
            case OP_LOAD:
            case OP_POP:
                if (!o.results.empty()) Gives(o.results[0], In(where));
                break;
            case OP_STORE:
                if (whole) Empty(place->base + 1);
                Put(where, Of(o.args[1]));
                if (Refers(o.args[1])) Holds(o);
                break;
            case OP_PUSH:
                Put(where, Of(o.args[1]));
                if (Refers(o.args[1])) Holds(o);
                if (!o.results.empty()) Gives(o.results[0], where);
                break;
            case OP_TRUNCATE:
                if (auto &n = get<Val>(o.args[1]); whole && n.Immediate() && !n.bits) Empty(place->base + 1);
                break;
            case OP_REF:
                Gives(o.results[0], where);
                break;
            case OP_SLICE:
                Gives(o.results[0], Elements(o.args[0]));
                break;
            case OP_TEXT:
                Gives(o.results[0], { { TEXT } });
                break;
            case OP_WRITE:
                at.has[sinks[get<SinkRef>(o.args[0]).id]] |= Of(o.args[1]);
                break;
            case OP_COPY:
            case OP_MOVE:
                at.has[sinks[get<SinkRef>(o.args[0]).id]] |= In(Elements(o.args[1]));
                break;
            case OP_BUILD_INIT:
            case OP_BUILD_ASSIGN:
            case OP_BUILD_APPEND:
            case OP_BUILD_RESULT: {
                // It is emptied before anything is built.
                if (o.kind == OP_BUILD_ASSIGN && whole) Empty(place->base + 1);
                auto size = at.has.size();
                sinks[o.blocks[0].sink] = size;
                at.has.push_back({});
                Walk(o.blocks[0]);
                auto built = std::move(at.has[size]);
                at.has.resize(size);
                if (!at.reached) break;
                if (o.kind == OP_BUILD_RESULT) {
                    at.has[returns.back() + o.num] = built;
                    break;
                }
                if (auto l = get_if<StorageRef>(&o.args[0])) where = { { l->id + 1 } };
                if (o.kind == OP_BUILD_INIT) Empty(where.all[0]);       // It may have been stored in parts.
                Put(where, built);
                if (Depth(f->sinks[o.blocks[0].sink].type)) Holds(o);
                break;
            }
            case OP_KEEP_RESULT:
                at.has[returns.back() + o.num] = In({ { get<StorageRef>(o.args[0]).id + 1 } });
                break;
            case OP_CALL:
                Call(o);
                break;
            case OP_RETURN:
            case OP_RETURN_FROM: {
                auto to = o.kind == OP_RETURN ? fn : o.callee;
                auto size = at.has.size();
                at.has.resize(size + m.functions[to].results.size());
                if (o.blocks.empty()) {
                    Results(to, size, o.args);
                } else {
                    around.push_back({ &o, size });
                    returns.push_back(size);
                    Walk(o.blocks[0]);
                    returns.pop_back();
                    around.pop_back();
                }
                // They are complete before any defer runs.
                vector<Places> results { at.has.begin() + size, at.has.end() };
                at.has.resize(size);
                if (at.reached) Exit(o, to, results);
                break;
            }
            case OP_PRODUCE: {
                auto &to = around.back();
                if (to.op->kind == OP_RETURN || to.op->kind == OP_RETURN_FROM) Results(to.op->kind == OP_RETURN ? fn : to.op->callee, to.results, o.args);
                else for (size_t i = 0; i < o.args.size(); i++) Gives(to.op->results[i], Of(o.args[i]));
                break;
            }
            case OP_BREAK:
                for (size_t i = 0; i < o.args.size(); i++) Gives(labelled[o.label]->results[i], Of(o.args[i]));
                Control(o);
                break;
            case OP_IF:
            case OP_BLOCK:
            case OP_LOOP:
            case OP_FOR:
            case OP_FOR_REF:
            case OP_COUNT:
                if (o.label >= 0) labelled[o.label] = &o;
                around.push_back({ &o, 0 });
                Control(o);
                around.pop_back();
                break;
            default:
                Control(o);
        }
    }

    // Those results of `to` that are not built.
    void Results(int to, size_t first, const vector<Operand> &values) {
        auto &results = m.functions[to].results;
        size_t next = 0;
        for (size_t i = 0; i < results.size(); i++) if (m.types[results[i]].kind != T_GROW) at.has[first + i] = Of(values[next++]);
    }

    // The path is followed again for each element.
    void Begins(const Op &o) override {
        if (!at.reached || (o.kind != OP_FOR && o.kind != OP_FOR_REF)) return;
        auto in = Elements(o.args[0]);
        if (auto p = get_if<Place>(&o.args[0])) {
            auto [where, t] = Where(*p);
            k->reached[o.id] |= where;
            if (m.types[t].kind == T_SLICE) k->over[o.id] |= in;
        }
        Gives(o.blocks[0].binders[0], o.kind == OP_FOR ? In(in) : in);
    }

    // Leaves this function, to where a call of `to` was made.
    void Exit(const Op &o, int to, const vector<Places> &results) {
        auto left = o.kind == OP_CALL ? Leave(o) : Leave(0);
        State there { left.reached, {} };
        auto Add = [&](int i) { there.has.push_back(i < 0 ? Places {} : left.has[i]); };
        for (auto l : f->with) Add(k->names[l + 1].in);
        for (auto n : k->handed) Add(k->names[n].written);
        there.has.insert(there.has.end(), results.begin(), results.end());
        auto &exit = k->exits[to];
        auto before = exit;
        Join(exit, there, there.has.size());
        if (exit != before) todo.insert(k->callers.begin(), k->callers.end());
    }

    // Whether something in the one may be the same storage as something in the other.
    // Text never changes, so that does not matter.
    bool Common(const Places &a, const Places &b) const {
        for (auto x : a) for (auto y : b) if (x != TEXT && y != TEXT && (x == y || k->same.count({ x, y }))) return true;
        return false;
    }

    void Call(const Op &o) {
        auto &callee = m.functions[o.callee];
        auto &g = known[o.callee];
        // What the callee's names are here.
        vector<Places> is(g.names.size());
        is[TEXT] = { { TEXT } };
        auto storage = o.args.begin() + callee.params.size(), into = storage + callee.with.size();
        Places given;
        for (size_t i = 0; i < callee.with.size(); i++) {
            is[callee.with[i] + 1] = { { get<StorageRef>(storage[i]).id + 1 } };
            given |= is[callee.with[i] + 1];
        }
        for (size_t n = 0; n < is.size(); n++) {
            auto &name = g.names[n];
            if (name.level == 1 && name.param >= 0) is[n] = Of(o.args[name.param]);
            if (name.next >= 0) is[name.next] = In(is[n]);
        }
        auto news = !g.called;
        g.callers.insert(fn);
        for (auto a : g.handed) for (auto b : g.handed)
            if (a != b && Common(is[a], is[b])) news |= g.same.insert({ a, b }).second;
        if (news) todo.insert(o.callee);
        // The callee's own storage has ended.
        auto Here = [&](const Places &there) {
            Places all;
            for (auto n : there) all |= is[n];
            return all;
        };
        // It has only the ways out that were found so far. If there is none, what follows
        // is not reached yet.
        auto before = at, after = at;
        after.reached = false;
        for (auto &[to, left] : map<int, State>(g.exits)) {
            if (!left.reached) continue;
            at = before;
            // What is in storage that it was handed is known, and otherwise only what came in
            // addition.
            auto next = left.has.begin();
            for (auto n : given) Empty(n);
            for (auto l : callee.with) {
                auto in = k->names[is[l + 1].all[0]].in;
                if (in >= 0 && callee.storage[l].kind != L_OWNED) at.has[in] |= Here(*next);
                next++;
            }
            for (auto n : g.handed) Put(is[n], Here(*next++), [&](int name) { return given.Has(name); });
            vector<Places> results;
            while (next != left.has.end()) results.push_back(Here(*next++));
            // The call that it goes back to is this one, or one of a function further out.
            if (to != o.callee) {
                Exit(o, to, results);
                continue;
            }
            auto value = o.results.begin();
            auto sink = into;
            for (size_t i = 0; i < results.size(); i++) {
                if (m.types[callee.results[i]].kind == T_GROW) at.has[sinks[get<SinkRef>(*sink++).id]] |= results[i];
                else Gives(*value++, results[i]);
            }
            Holds(o);
            after = at;
        }
        at = after;
    }

    // ---- What was found ----

    string NameText(const hir::Function &g, const Known &of, int n) const {
        if (n == TEXT) return "text";
        auto &name = of.names[n];
        return string(name.level, '*') + (name.param >= 0 ? "%" + g.values[g.params[name.param]].name : "@" + g.storage[name.storage].name);
    }
    string Text(const Places &p) const {
        string s;
        for (auto n : p) Append(s, s.empty() ? "" : ", ", NameText(*f, *k, n));
        return s.empty() ? "nowhere" : s;
    }

    // A line for each two names that may be the same storage, for each value and for
    // each place that is not in storage named there.
    vector<Problem> List() {
        vector<Problem> all;
        for (size_t i = 0; i < known.size(); i++) {
            f = &m.functions[i];
            k = &known[i];
            op = nullptr;
            if (!k->called) continue;
            for (auto [a, b] : k->same) if (a < b) all.push_back(Here(cat(NameText(*f, *k, a), " may be ", NameText(*f, *k, b))));
            List(f->body, all);
        }
        return all;
    }
    void List(const Block &b, vector<Problem> &all) {
        for (auto &o : b.ops) {
            op = &o;
            for (auto &a : o.args)
                if (auto p = get_if<Place>(&a); p && (p->onvalue || Through(*p))) all.push_back(Here(cat("in ", Text(k->reached[o.id]))));
            if (!o.args.empty() && !k->over[o.id].Empty()) all.push_back(Here(cat("over ", Text(k->over[o.id]))));
            for (auto v : o.results) if (k->slots[v] >= 0) all.push_back(Here(cat(ValueName({ v }), " leads into ", Text(k->values[v]))));
            for (auto &in : o.blocks) {
                op = &o;
                for (auto v : in.binders) if (k->slots[v] >= 0) all.push_back(Here(cat(ValueName({ v }), " leads into ", Text(k->values[v]))));
                List(in, all);
            }
        }
    }
    // Whether a place in storage goes on from there.
    bool Through(const Place &p) const {
        auto t = f->storage[p.base].type;
        for (size_t i = 0; i < p.steps.size(); i++, t = m.types[t].sub) if (m.types[t].kind == T_REF || m.types[t].kind == T_SLICE) return true;
        return false;
    }
};

// Runs a program. Wherever a value leads, whatever is in storage after a reference
// was written, and each place that is found has to be among the answers for that. This is
// instead of comparing it with the roots.
struct Watcher : Interpreter {
    const LeadsTo &leads;

    // Storage, and when it began, since an object is used again.
    using Owner = pair<const Object *, uint64_t>;
    deque<vector<set<Owner>>> began;    // Of each active call, what its names stood for when it began.

    Watcher(const Module &m, function<void(const string &)> print, const LeadsTo &_leads) : Interpreter(m, std::move(print)), leads(_leads) {}

    const LeadsTo::Known &Here() const { return leads.known[fr->f - m.functions.data()]; }

    // Whether a cell leads anywhere now.
    bool Live(const Cell &c) const { return c.to && c.to != &never && c.to->there && c.to->born <= c.when; }

    bool Is(const Object *o, int name) const {
        if (name == LeadsTo::TEXT) return o->text;
        auto &n = Here().names[name];
        return n.level ? began[nframes - 1][name].count({ o, o->born }) : fr->storage[n.storage] == o;
    }

    void Fits(const Object *o, const Places &p, const string &what) {
        if (none_of(p.begin(), p.end(), [&](int n) { return Is(o, n); })) Mistake(cat(what, o->name, ", which was not found"));
    }
    void Fits(const Cell *c, size_t n, const Places &p, const string &what) {
        for (size_t i = 0; i < n; i++) if (Live(c[i])) Fits(c[i].to, p, what);
    }

    void Check(const Roots &, size_t, const Cell *, size_t, const char *, const string &) override {}

    // Compares what is in all storage that has a name here, after the current operation.
    void Compare() {
        auto &k = Here();
        auto &holds = k.holds[op->id];
        if (holds.size() != k.holding.size()) Mistake("it ends, which was not found");
        for (size_t i = 0; i < holds.size(); i++) {
            auto &name = k.names[k.holding[i]];
            auto Each = [&](const Object *o) { Fits(Start(*o), Count(*o), holds[i], cat("what is in ", o->name, " leads into ")); };
            if (!name.level) { if (auto o = fr->storage[name.storage]; o && o->there) Each(o); }
            else for (auto &[o, born] : began[nframes - 1][k.holding[i]]) if (o->there && o->born == born) Each(o);
        }
    }
    void Step(const Op &o) override {
        Interpreter::Step(o);
        if ((o.kind == OP_STORE || o.kind == OP_PUSH) && leads.Depth(TypeOf(get<Val>(o.args[1])))) Compare();
    }
    void Built(const Op &o, Building &b) override {
        Interpreter::Built(o, b);
        if (b.to && leads.Depth(fr->f->sinks[o.blocks[0].sink].type)) Compare();
    }
    void Returned(const Exit &exit) override {
        Interpreter::Returned(exit);
        Compare();
    }

    void Classes() override {
        began.resize(nframes);
        auto &k = Here();
        if (!k.called) Mistake("it is called, which was not found");
        auto &is = began.back();
        is.assign(k.names.size(), {});
        auto Add = [&](int name, const Cell *c, size_t n) {
            for (size_t i = 0; i < n; i++) if (Live(c[i])) is[name].insert({ c[i].to, c[i].to->born });
        };
        for (size_t n = 1; n < is.size(); n++) {
            auto &name = k.names[n];
            if (name.level == 1 && name.param >= 0) {
                auto v = fr->f->params[name.param];
                Add((int)n, Slot(v), (size_t)sizes[fr->f->values[v].type]);
            }
            if (!name.level && fr->storage[name.storage]) is[n].insert({ fr->storage[name.storage], fr->storage[name.storage]->born });
            if (name.next >= 0) for (auto &[o, _] : is[n]) Add(name.next, Start(*o), Count(*o));
        }
        for (auto a : k.handed) for (auto b : k.handed) {
            if (a >= b || k.same.count({ a, b })) continue;
            for (auto &o : is[a]) if (!o.first->text && is[b].count(o)) Mistake(cat("two of its names are ", o.first->name, ", which was not found"));
        }
        for (auto v : fr->f->params) Came(v);
    }

    void Came(int value) override {
        auto &k = Here();
        if (k.slots[value] < 0) return;
        auto &v = fr->f->values[value];
        Fits(Slot(value), (size_t)sizes[v.type], k.values[value], cat("%", v.name, " leads into "));
    }

    void Reached(const Spot &p) override {
        if (p.o->there && p.o->born <= p.when) Fits(p.o, Here().reached[op->id], "it is in ");
    }
    void Over(const Spot &p) override {
        auto place = get_if<Place>(&op->args[0]);
        if (place && Ty(Typing { leads.m, *fr->f }.Of(*place)).kind == T_SLICE) Fits(p.o, Here().over[op->id], "it goes over ");
    }
};

}  // namespace goose::hir
