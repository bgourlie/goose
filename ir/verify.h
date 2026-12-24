// Goose IR — the verifier: whether a module is HIR as ir/README.md defines it.
// It runs on what the translator and every pass give, so it takes any contents
// of the data structures, in four parts. Each assumes that the ones before it
// found nothing in the whole module:
//
//   Shape   the tables, indices and operands are what hir.h says they are;
//   Types   each operation has operands of the right types, in the right place;
//   Scopes  values, storage and sinks are used only where they are there;
//   Flow    whichever way a function goes, storage has contents when it is
//           used, results are built once, and no array changes behind a region.
//
// It finds what the text of a function shows by itself, and leaves the rest of
// what the README calls a mistake to the interpreter.
#pragma once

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

// Of each function, those that a call of it may go back to by a `return from`,
// itself not counted. If there are any, the caller's blocks are left as well.
inline vector<set<int>> ReturnsFrom(const Module &m) {
    vector<set<int>> from(m.functions.size()), callees(m.functions.size());
    for (size_t i = 0; i < m.functions.size(); i++) {
        auto Walk = [&](auto &self, const Block &b) -> void {
            for (auto &o : b.ops) {
                if (o.kind == OP_RETURN_FROM) from[i].insert(o.callee);
                if (o.kind == OP_CALL) callees[i].insert(o.callee);
                for (auto &sub : o.blocks) self(self, sub);
            }
        };
        Walk(Walk, m.functions[i].body);
    }
    for (auto again = true; again;) {
        again = false;
        for (size_t i = 0; i < from.size(); i++)
            for (auto callee : callees[i])
                for (auto to : set<int>(from[callee])) if (to != callee) again |= from[i].insert(to).second;
    }
    for (size_t i = 0; i < from.size(); i++) from[i].erase((int)i);
    return from;
}

template<typename T, typename U> bool InRange(const T &table, U id) { return id >= 0 && (size_t)id < table.size(); }

// ---- Shape ------------------------------------------------------------------

struct Shape : Checks {
    // How often each is defined, and whether it is used.
    struct Entry { int defs = 0; bool used = false; };
    vector<Entry> values, storage, sinks, labels;
    set<int> ops, blocks;                           // Which ids are taken.
    int depth = 0;                                  // How many blocks are around this.

    bool ValidType(TypeId t) const { return InRange(m.types, t); }

    void Tables() {
        vector<int> depth;
        for (size_t i = 0; i < m.types.size(); i++) {
            auto &t = m.types[i];
            depth.push_back(t.sub >= 0 && (size_t)t.sub < i ? depth[t.sub] + 1 : 0);
            auto Element = [&]() {
                if (t.sub < 0 || (size_t)t.sub >= i) return false;
                auto &sub = m.types[t.sub];
                return sub.kind != T_GROW && !(sub.kind == T_FIXED && !sub.count);
            };
            auto fine = false;
            switch (t.kind) {
                case T_BOOL:  fine = t == Type { T_BOOL }; break;
                case T_INT:   fine = (t.bits == 8 || t.bits == 16 || t.bits == 32 || t.bits == 64) && t.sub == NOTYPE && !t.count; break;
                case T_FIXED: fine = Element() && t.count >= 0 && !t.sign && !t.bits; break;
                case T_GROW:
                case T_SLICE: fine = Element() && !t.count && !t.sign && !t.bits; break;
                case T_REF:   fine = t.sub >= 0 && (size_t)t.sub < i && m.types[t.sub].kind != T_REF && !t.count && !t.sign && !t.bits; break;
            }
            if (!fine) Bad(cat("type ", i, " is not one that there is"));
            if (depth.back() > MAXDEPTH) Bad(cat("type ", i, " is nested too deeply"));
        }
        if (!m.Interned()) Bad("the table of types was changed by other means than Intern");
        for (size_t i = 0; i < m.positions.size(); i++)
            if (!InRange(m.files, m.positions[i].file) || m.positions[i].line < 0) Bad(cat("position ", i, " is in no file"));
        set<string> names;
        for (auto &fn : m.functions) {
            f = &fn;
            if (!ValidName(fn.name, true)) Bad("not a name for a function");
            else if (!names.insert(fn.name).second) Bad("there are two functions of this name");
            Signature();
            if (fn.name == "main" && (!fn.params.empty() || !fn.with.empty() || !fn.results.empty()))
                Bad("main takes nothing and gives nothing");
        }
        f = nullptr;
    }

    void Signature() {
        if (f->pos != -1 && !InRange(m.positions, f->pos)) Bad("the function's position is out of range");
        for (auto v : f->params) if (!InRange(f->values, v)) Bad("a parameter that is no value");
        for (auto l : f->with) {
            if (!InRange(f->storage, l)) Bad("it is handed what is no storage");
            else if (f->storage[l].kind != L_CAPTURED && f->storage[l].kind != L_OWNED)
                Bad(cat("it is handed ", StorageName(l), ", which is a local"));
            else if (!ValidType(f->storage[l].type)) Bad(cat(StorageName(l), " has no type"));
            else if (f->storage[l].kind == L_OWNED && m.types[f->storage[l].type].kind != T_GROW)
                Bad(cat("it is handed ", StorageName(l), " as its own, which is ", An(f->storage[l].type), " and no T[>..]"));
        }
        for (auto t : f->results) if (!ValidType(t)) Bad("a result without a type");
        if (f->resultroots.size() != f->results.size()) Bad("not as many roots of results as results");
    }

    // ---- Roots ----

    // Of each function, how often its values and storage are defined.
    struct Found { vector<Entry> values, storage; };
    vector<Found> found;

    // Whether one of the function's parameters says what the class is.
    static bool HasClass(const Function &fn, int cls) {
        auto Says = [&](const Roots &roots) { return NamesClass(roots) && roots[0].cls == cls; };
        for (auto v : fn.params) if (Says(fn.values[v].roots)) return true;
        for (auto l : fn.with) if (Says(fn.storage[l].given)) return true;
        return false;
    }

    // `outside`: of what there is before the function begins, or after it.
    void Check(const Roots &roots, TypeId t, const string &what, bool outside) {
        if (roots.empty()) return;
        while (m.types[t].kind == T_FIXED || m.types[t].kind == T_GROW) t = m.types[t].sub;
        if (m.types[t].kind != T_REF && m.types[t].kind != T_SLICE) { Bad(cat(what, " has roots, but leads nowhere")); return; }
        set<tuple<int, int, int>> places;
        for (auto &r : roots) {
            if (r.how > Root::NOWHERE) { Bad(cat(what, " has a root of no kind")); continue; }
            // It is of no use to say `in @x | outlives @x`.
            if (!places.insert({ r.storage, r.cls, r.function }).second) Bad(cat(what, " has a root twice"));
            if (r.how == Root::NOWHERE && roots.size() > 1) Bad(cat(what, " leads nowhere, but has other roots"));
            if (r.how == Root::STATIC || r.how == Root::NOWHERE) {
                if (r != Root { r.how }) Bad(cat(what, " has a root with more than it needs"));
                continue;
            }
            if (r.function != -1 && (!InRange(m.functions, r.function) || &m.functions[r.function] == f)) {
                Bad(cat(what, " has a root in ", InRange(m.functions, r.function) ? "this function, named as another" : "no function"));
                continue;
            }
            auto owns = r.function < 0 ? (size_t)(f - m.functions.data()) : (size_t)r.function;
            auto &owner = m.functions[owns];
            if (r.cls) {
                if (r.cls < 0) Bad(cat(what, " has a root in class #", r.cls, ", which cannot be"));
                else if (r.storage != -1) Bad(cat(what, " has a root that is two"));
                else if (!HasClass(owner, r.cls)) Bad(cat(what, " has a root in class #", r.cls, ", which no parameter of ", owner.name, " names"));
            } else if (!InRange(owner.storage, r.storage) || !found[owns].storage[r.storage].defs) {
                Bad(cat(what, " has a root that is no storage"));
            } else if (outside && r.function < 0 && owner.storage[r.storage].kind != L_CAPTURED) {
                Bad(cat(what, " has a root in @", owner.storage[r.storage].name, ", which is there only while ", owner.name, " runs"));
            } else if (r.how == Root::IN && !m.HasRoom(owner.storage[r.storage].type, t)) {
                Bad(cat(what, " cannot lead into @", owner.storage[r.storage].name, ", which is ", An(owner.storage[r.storage].type)));
            }
        }
    }

    // Once all functions are known to be right otherwise.
    void Claims(const Function &fn) {
        f = &fn;
        auto &[values, storage] = found[f - m.functions.data()];
        for (size_t i = 0; i < f->values.size(); i++) {
            auto &v = f->values[i];
            if (!values[i].defs || (v.roots.empty() && !v.known)) continue;
            if (find(f->params.begin(), f->params.end(), (int)i) == f->params.end()) Bad(cat("%", v.name, " has roots, but is no parameter"));
            else Check(v.roots, v.type, "%" + v.name, true);
            if (!v.known) continue;
            if (v.known > Value::DISTINCT || !NamesClass(v.roots) || v.roots[0].how != Root::IN || m.types[v.type].kind == T_FIXED)
                Bad(cat("%", v.name, " is exact or distinct, but does not lead into a class"));
        }
        for (size_t i = 0; i < f->storage.size(); i++) {
            if (!storage[i].defs) continue;
            auto &s = f->storage[i];
            Check(s.roots, s.type, "@" + s.name, s.kind == L_CAPTURED);
            if (s.kind == L_OWNED) Check(s.given, s.type, "@" + s.name, true);
            else if (!s.given.empty()) Bad(cat("@", s.name, " says what it was given, but is not handed over"));
        }
        for (size_t i = 0; i < f->results.size(); i++) Check(f->resultroots[i], f->results[i], cat("result ", i), true);
    }

    // An entry that is neither defined nor used is what a pass has left behind,
    // and may be anything.
    template<typename T> void Names(const vector<Entry> &entries, const vector<T> &table, char sigil) {
        set<string> names;
        for (size_t i = 0; i < table.size(); i++) {
            auto &e = entries[i];
            if (!e.defs && !e.used) continue;
            string name;
            if constexpr (is_same_v<T, string>) name = table[i]; else name = table[i].name;
            if (e.defs != 1) Bad(e.defs ? cat(sigil, name, " is defined ", e.defs, " times") : cat("nothing defines ", sigil, name));
            if (!ValidName(name, false)) Bad(cat(sigil, name, " is not a name"));
            else if (!names.insert(name).second) Bad(cat("there are two ", sigil, name));
        }
    }

    void Run(const Function &fn) {
        f = &fn;
        op = nullptr;
        values.assign(fn.values.size(), {});
        storage.assign(fn.storage.size(), {});
        sinks.assign(fn.sinks.size(), {});
        labels.assign(fn.labels.size(), {});
        ops.clear();
        blocks.clear();
        for (auto v : fn.params) DefineValue(v);
        for (auto l : fn.with) storage[l].defs++;
        if (!fn.body.binders.empty() || fn.body.sink >= 0) Bad("the function's body has binders or a sink");
        Walk(fn.body);
        op = nullptr;
        Names(values, fn.values, '%');
        Names(storage, fn.storage, '@');
        Names(sinks, fn.sinks, '$');
        Names(labels, fn.labels, ':');
        found.push_back({ values, storage });
    }

    void DefineValue(int v) {
        if (!InRange(f->values, v)) { Bad("a result or binder that is no value"); return; }
        values[v].defs++;
        if (!ValidType(f->values[v].type)) Bad(cat("%", f->values[v].name, " has no type"));
        else if (m.types[f->values[v].type].kind == T_GROW) Bad(cat("%", f->values[v].name, " is ", An(f->values[v].type), ", which cannot be a value"));
    }

    void Id(set<int> &taken, int id, int next, const char *what) {
        if (id < 0 || id >= next) Bad(cat("its ", what, " number ", id, " is out of range"));
        else if (!taken.insert(id).second) Bad(cat("its ", what, " number ", id, " is taken"));
    }

    template<typename T> bool Use(vector<T> &entries, int id) {
        if (!InRange(entries, id)) return false;
        entries[id].used = true;
        return true;
    }

    void Walk(const Block &b) {
        Id(blocks, b.id, f->nextblock, "block's");
        if (++depth > MAXDEPTH) {
            Bad("blocks nested too deeply");
            depth--;
            return;
        }
        for (auto &o : b.ops) {
            op = &o;
            Check(o);
            if (o.kind < OP_COUNT_ && Info(o.kind).Has('E') && &o != &b.ops.back()) Bad("something follows, though this ends its block");
            for (auto &sub : o.blocks) {
                Walk(sub);
                op = &o;
            }
        }
        depth--;
    }

    void Check(const Val &v) {
        if (!v.Immediate()) {
            if (!Use(values, v.id)) Bad("an operand that is no value");
            if (v != Val { v.id }) Bad("a value with what only a constant has");
        } else if (!ValidType(v.type) || (m.types[v.type].kind != T_INT && m.types[v.type].kind != T_BOOL)) {
            Bad("a constant without a type that has any");
        } else if (m.Immediate(v.type, v.bits) != v) {
            Bad(cat("a constant that is no ", TypeText(m, v.type)));
        }
    }
    void Check(const Place &p) {
        if (!Use(p.onvalue ? values : storage, p.base)) Bad("a place that starts nowhere");
        if (p.onvalue && p.steps.empty()) Bad("a place that is a value");
        for (auto &s : p.steps) {
            if (s.kind == S_INDEX) {
                Check(s.index);
                Check(s.limit);
            } else if (s.kind != S_DEREF) {
                Bad("a step that there is not");
            } else if (s != Step { S_DEREF }) {
                Bad("a step through a reference that has an index");
            }
        }
    }
    void Check(const Operand &o) {
        if (auto v = get_if<Val>(&o)) Check(*v);
        else if (auto p = get_if<Place>(&o)) Check(*p);
        else if (auto l = get_if<StorageRef>(&o)) { if (!Use(storage, l->id)) Bad("an operand that is no storage"); }
        else if (auto d = get_if<SinkRef>(&o)) { if (!Use(sinks, d->id)) Bad("an operand that is no sink"); }
    }

    static bool Fits(const Operand &o, char kind) {
        auto value = holds_alternative<Val>(o), place = holds_alternative<Place>(o), text = holds_alternative<Text>(o);
        switch (kind) {
            case 'v': return value;
            case 'p': return place;
            case 'a': return value || place;
            case 'x': return value || place || text;
            case 's': return value || text;
            case 't': return text;
            case '@': return holds_alternative<StorageRef>(o);
            case '$': return holds_alternative<SinkRef>(o);
            default:  return false;
        }
    }

    void Operands(const Op &o) {
        for (auto &a : o.args) Check(a);
        auto fine = true;
        if (o.kind == OP_CALL) {
            // Values, then storage, then sinks.
            for (size_t i = 0; i < o.args.size(); i++) {
                auto at = o.args[i].index();
                fine &= holds_alternative<Val>(o.args[i]) || holds_alternative<StorageRef>(o.args[i]) || holds_alternative<SinkRef>(o.args[i]);
                fine &= !i || o.args[i - 1].index() <= at;
            }
        } else if (o.kind == OP_PRODUCE || o.kind == OP_BREAK || o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) {
            for (auto &a : o.args) fine &= Fits(a, 'v');
        } else {
            size_t n = 0;
            for (auto k = Info(o.kind).args; *k; k++) {
                if (*k == 'T' || *k == 'N') continue;
                fine &= n < o.args.size() && Fits(o.args[n], *k);
                n++;
            }
            fine &= n == o.args.size();
        }
        if (!fine) Bad("not the operands that it takes");
    }

    static size_t Blocks(const Op &o) {
        switch (o.kind) {
            case OP_IF:
                return 2;
            case OP_SCOPE: case OP_BLOCK: case OP_LOOP: case OP_FOR: case OP_FOR_REF: case OP_COUNT: case OP_DEFER:
                return 1;
            case OP_RETURN: case OP_RETURN_FROM:
                return o.blocks.empty() ? 0 : 1;
            default:
                return Info(o.kind).Has('R') ? 1 : 0;
        }
    }

    void Check(const Op &o) {
        Id(ops, o.id, f->nextop, "own");
        if (o.kind >= OP_COUNT_) { Bad("no operation that there is"); return; }
        auto &info = Info(o.kind);
        if (o.pos != -1 && !InRange(m.positions, o.pos)) Bad("its position is out of range");
        Operands(o);

        auto n = o.results.size();
        if (info.results == '0' ? n > 0 : info.results == '1' ? n != 1 : info.results == '?' && n > 1) Bad("not as many results as it gives");
        for (auto v : o.results) DefineValue(v);

        if (o.blocks.size() != Blocks(o)) Bad("not as many blocks as it has");
        auto loops = o.kind == OP_FOR || o.kind == OP_FOR_REF ? 2 : o.kind == OP_COUNT ? 1 : 0;
        for (auto &b : o.blocks) {
            if (loops ? b.binders.empty() || b.binders.size() > (size_t)loops : !b.binders.empty()) Bad("not as many binders as it has");
            for (auto v : b.binders) DefineValue(v);
            if (!info.Has('R')) {
                if (b.sink != -1) Bad("a sink, though it builds nothing");
            } else if (!InRange(f->sinks, b.sink)) {
                Bad("it builds what is no sink");
            } else {
                sinks[b.sink].defs++;
                if (o.kind != OP_PRINT && !ValidType(f->sinks[b.sink].type)) Bad(cat(SinkName(b.sink), " has no type"));
            }
        }

        if (strchr(info.args, 'T') ? !ValidType(o.type) : o.type != NOTYPE) Bad("not the type that it takes");
        if (strchr(info.args, 'N') ? o.num < 0 : o.num != -1) Bad("not the number that it takes");
        if (o.kind == OP_CALL || o.kind == OP_RETURN_FROM ? !InRange(m.functions, o.callee) : o.callee != -1) Bad("not the function that it takes");

        auto named = loops || o.kind == OP_BLOCK || o.kind == OP_LOOP, jumps = o.kind == OP_BREAK || o.kind == OP_CONTINUE;
        if (named || jumps ? (jumps || o.label != -1) && !Use(labels, o.label) : o.label != -1) Bad("not the label that it takes");
        else if (named && o.label >= 0) labels[o.label].defs++;

        if (o.kind == OP_LOCAL && !o.args.empty())
            if (auto l = get_if<StorageRef>(&o.args[0]); l && InRange(f->storage, l->id)) {
                storage[l->id].defs++;
                if (f->storage[l->id].kind != L_LOCAL) Bad("a local that the function is handed");
                if (!ValidType(f->storage[l->id].type)) Bad(cat(StorageName(l->id), " has no type"));
            }
    }
};

// ---- Types ------------------------------------------------------------------

struct Types : Checks {
    const vector<set<int>> &from;       // ReturnsFrom.
    // The operations around this one, from the outside in.
    vector<const Op *> around;

    const Type &Ty(TypeId t) const { return m.types[t]; }
    bool Is(TypeId t, TypeKind kind) const { return t >= 0 && Ty(t).kind == kind; }
    bool Array(TypeId t) const { return Is(t, T_FIXED) || Is(t, T_GROW); }

    TypeId Of(const Operand &o) { return Typing { m, *f }.Of(o); }

    bool Want(const Val &v, TypeId t, const char *what) {
        auto is = Of(v);
        if (is != t) Bad(cat(what, " is ", An(is), ", not ", An(t)));
        return is == t;
    }
    // A claim about an array of a fixed size names that.
    void Limit(const Val &v, TypeId array, const char *what) {
        if (Want(v, m.I64(), cat(what, "'s limit").c_str()) && Is(array, T_FIXED) && v != m.Immediate(m.I64(), (uint64_t)Ty(array).count))
            Bad(cat("the limit of ", what, " in ", An(array), " is not ", Ty(array).count));
    }
    void Want(const Op &o, size_t arg, TypeId t, const char *what) { Want(get<Val>(o.args[arg]), t, what); }

    // A place, and whether finding it reads no memory. A path, which a `for`
    // follows again and again, may read; but then an index after that could no
    // longer be the one that was checked.
    void CheckPlace(const Place &p, bool path) {
        auto t = p.onvalue ? f->values[p.base].type : f->storage[p.base].type;
        if (p.onvalue && !Is(t, T_REF) && !Is(t, T_SLICE)) { Bad(cat("a place in ", An(t), ", which is a value")); return; }
        auto inmemory = !p.onvalue, read = false;
        for (auto &s : p.steps) {
            auto kind = Ty(t).kind;
            if (kind == T_REF || kind == T_SLICE) {
                if (inmemory && !path) { Bad(cat("finding the place reads ", An(t), ": load it first")); return; }
                read |= inmemory;
            }
            if (s.kind == S_DEREF) {
                if (kind != T_REF) { Bad(cat(".* of ", An(t), ", which is no reference")); return; }
            } else {
                if (kind != T_FIXED && kind != T_GROW && kind != T_SLICE) { Bad(cat("an index into ", An(t), ", which has no elements")); return; }
                Want(s.index, m.I64(), "an index");
                Limit(s.limit, t, "an index");
                if (kind != T_FIXED && read) Bad(cat("an index into ", An(t), " that the path finds by reading"));
            }
            t = Ty(t).sub;
            inmemory = true;
        }
    }

    // The elements of an array or slice operand.
    TypeId Elements(const Op &o, size_t arg, bool path = false) {
        auto t = Of(o.args[arg]);
        if (t < 0) return NOTYPE;
        auto place = holds_alternative<Place>(o.args[arg]);
        if (Array(t) && place) return Ty(t).sub;
        if (!Is(t, T_SLICE)) { Bad(cat(An(t), Array(t) ? " that is a value, and no place" : " has no elements")); return NOTYPE; }
        if (place && !path) { Bad(cat(An(t), " in storage: load it first")); return NOTYPE; }
        return Ty(t).sub;
    }
    TypeId Growing(const Op &o) {
        auto t = Of(o.args[0]);
        if (t < 0 || Is(t, T_GROW)) return t < 0 ? NOTYPE : Ty(t).sub;
        Bad(cat(An(t), " does not grow"));
        return NOTYPE;
    }

    bool Holds(TypeId wide, TypeId narrow) const {
        auto &w = Ty(wide), &n = Ty(narrow);
        return w.sign == n.sign ? w.bits >= n.bits : w.sign && w.bits > n.bits;
    }

    bool CanAbort(const Op &o) {
        switch (o.kind) {
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_NEG: case OP_DIV: {
                auto t = Of(o.args[0]);
                return Is(t, T_INT) && Ty(t).sign;
            }
            case OP_CONV: {
                auto t = Of(o.args[0]);
                return Is(t, T_INT) && Is(o.type, T_INT) && !Holds(o.type, t);
            }
            case OP_ABORT:
                return true;
            default:
                return o.kind >= OP_CHECK_BOUNDS && o.kind <= OP_CHECK_ASSERT;
        }
    }

    // The types that a return to `target` gives as values, and whether it has
    // to build others.
    vector<TypeId> GivenValues(const Function &target) const {
        vector<TypeId> out;
        for (auto t : target.results) if (!Is(t, T_GROW)) out.push_back(t);
        return out;
    }
    void Match(const Op &o, const vector<TypeId> &want) {
        if (o.args.size() != want.size()) { Bad(cat("it gives ", o.args.size(), " values where ", want.size(), " are wanted")); return; }
        for (size_t i = 0; i < want.size(); i++) Want(o, i, want[i], "a value");
    }

    const Function &Target(const Op &ret) const { return ret.kind == OP_RETURN_FROM ? m.functions[ret.callee] : *f; }

    // What the block of an operation must give with a `produce`, if anything.
    vector<TypeId> Produced(const Op &owner) const {
        switch (owner.kind) {
            case OP_IF:
            case OP_BLOCK:
                return owner.results.empty() ? vector<TypeId> {} : vector<TypeId> { f->values[owner.results[0]].type };
            case OP_RETURN:
            case OP_RETURN_FROM:
                return GivenValues(Target(owner));
            default:
                return {};
        }
    }

    // The construct around this that has the label, or nullptr. None is outside
    // a defer.
    const Op *Labelled(int label) const {
        for (auto i = around.size(); i-- > 0;) {
            if (around[i]->kind == OP_DEFER) return nullptr;
            if (around[i]->label == label) return around[i];
        }
        return nullptr;
    }
    bool InDefer() const { return any_of(around.begin(), around.end(), [](auto o) { return o->kind == OP_DEFER; }); }

    // The program starts at main, so what it may go back to from there is to be main.
    void Running(int to) {
        if (f->name == "main" && f != &m.functions[to]) Bad(cat("it may return from ", m.functions[to].name, ", which is not running"));
    }

    void Run(const Function &fn) {
        f = &fn;
        op = nullptr;
        around.clear();
        Walk(fn.body);
        op = nullptr;
        if (!Ends(fn.body)) Bad("its body has to end in a return, or in what else ends a block");
    }

    static bool Ends(const Block &b) { return !b.ops.empty() && Info(b.ops.back().kind).Has('E'); }

    void Walk(const Block &b) {
        for (auto &o : b.ops) {
            op = &o;
            auto before = problems.size();
            Check(o);
            if (o.pos < 0 && problems.size() == before && (o.kind == OP_CALL || CanAbort(o))) Bad("it needs a position");
            around.push_back(&o);
            for (auto &sub : o.blocks) {
                Walk(sub);
                op = &o;
                if (!Ends(sub) && !Produced(o).empty())
                    Bad(cat(o.kind != OP_IF ? "its block" : &sub == &o.blocks[0] ? "its first block" : "its else block",
                            " has to end in a produce, or in what else ends a block"));
            }
            around.pop_back();
        }
    }

    void Results(const Op &o) {
        auto construct = o.kind == OP_IF || o.kind == OP_BLOCK || o.kind == OP_LOOP;
        for (size_t i = 0; i < o.results.size() && !construct; i++) {
            Typing ty { m, *f };
            auto t = ty.Result(o, i);
            auto has = f->values[o.results[i]].type;
            if (t < 0) Bad(ty.err);
            else if (t != has) Bad(cat("%", f->values[o.results[i]].name, " is ", An(has), ", not ", An(t)));
        }
        for (auto &b : o.blocks)
            for (size_t i = 0; i < b.binders.size(); i++) {
                Typing ty { m, *f };
                auto t = ty.Binder(o, i);
                auto has = f->values[b.binders[i]].type;
                if (t < 0) Bad(ty.err);
                else if (t != has) Bad(cat("%", f->values[b.binders[i]].name, " is ", An(has), ", not ", An(t)));
            }
    }

    void Region(const Op &o, TypeId elem) {
        auto has = f->sinks[o.blocks[0].sink].type;
        if (o.kind == OP_PRINT ? has != NOTYPE : elem >= 0 && has != elem)
            Bad(cat(SinkName(o.blocks[0].sink), " takes ", An(has), elem >= 0 ? cat(", not ", An(elem)) : ", not text"));
    }

    // What a sink of elements takes, or NOTYPE for one of text.
    TypeId SinkOf(const Op &o, size_t arg, bool text) {
        auto id = get<SinkRef>(o.args[arg]).id;
        auto t = f->sinks[id].type;
        if (text != (t < 0)) Bad(cat(SinkName(id), text ? " takes elements, not text" : " takes text, not elements"));
        return t;
    }

    void Check(const Op &o) {
        auto before = problems.size();
        for (auto &a : o.args)
            if (auto p = get_if<Place>(&a)) CheckPlace(*p, o.kind == OP_FOR || o.kind == OP_FOR_REF);
        if (problems.size() == before) CheckKind(o);
        if (problems.size() == before) Results(o);
    }

    void CheckKind(const Op &o) {
        auto i64 = m.I64(), boolean = m.Bool();
        auto Integers = [&](size_t n) {
            auto t = Of(o.args[0]);
            if (!Is(t, T_INT)) { Bad(cat("it works on integers, not on ", An(t))); return NOTYPE; }
            if (n > 1) Want(o, 1, t, "the second operand");
            return t;
        };
        switch (o.kind) {
            case OP_STORE: {
                auto t = Of(o.args[0]);
                if (Is(t, T_GROW)) Bad(cat(An(t), " is not stored, but built"));
                else Want(o, 1, t, "what is stored");
                break;
            }
            case OP_LEN:
                Elements(o, 0);
                break;
            case OP_SLICE: {
                Elements(o, 0);
                for (size_t i = 1; i < 3; i++) Want(o, i, i64, "a bound");
                Limit(get<Val>(o.args[3]), Of(o.args[0]), "a slice");
                break;
            }
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
            case OP_AND: case OP_OR: case OP_XOR:
            case OP_LT: case OP_LE: case OP_GT: case OP_GE:
                Integers(2);
                break;
            case OP_SHL: case OP_SHR: {
                Integers(1);
                auto count = Of(o.args[1]);
                if (!Is(count, T_INT)) Bad(cat("it shifts by an integer, not by ", An(count)));
                break;
            }
            case OP_NEG: {
                auto t = Integers(1);
                if (t >= 0 && !Ty(t).sign) Bad(cat("there is no negative ", TypeText(m, t)));
                break;
            }
            case OP_INV:
                Integers(1);
                break;
            case OP_NOT:
                Want(o, 0, boolean, "the operand");
                break;
            case OP_EQ: case OP_NE: {
                auto t = Of(o.args[0]);
                if (Is(t, T_FIXED)) Bad(cat("it does not compare the elements of ", An(t)));
                Want(o, 1, t, "the second operand");
                break;
            }
            case OP_CONV: case OP_WRAP:
                Integers(1);
                if (!Is(o.type, T_INT)) Bad(cat("it gives integers, not ", An(o.type)));
                break;
            case OP_CHECK_BOUNDS: case OP_CHECK_SLICE: case OP_CHECK_POP: case OP_CHECK_POP_N:
            case OP_CHECK_RESIZE: case OP_CHECK_SHRINK:
                for (size_t i = 0; i < o.args.size(); i++) Want(o, i, i64, "an operand");
                break;
            case OP_CHECK_DIVISOR:
                Integers(1);
                break;
            case OP_CHECK_ASSERT:
                Want(o, 0, boolean, "the operand");
                break;
            case OP_PUSH: {
                auto elem = Growing(o);
                if (elem >= 0) Want(o, 1, elem, "the element");
                break;
            }
            case OP_POP:
                Growing(o);
                break;
            case OP_TRUNCATE:
                Growing(o);
                Want(o, 1, i64, "the length");
                break;
            case OP_BUILD_INIT: {
                auto t = Of(o.args[0]);
                if (!Array(t)) Bad(cat(An(t), " is not built"));
                else if (auto id = get<StorageRef>(o.args[0]).id; f->storage[id].kind != L_LOCAL) Bad(cat(StorageName(id), " is not a local of ", f->name));
                else Region(o, Ty(t).sub);
                break;
            }
            case OP_BUILD_ASSIGN: case OP_BUILD_APPEND: {
                auto elem = Growing(o);
                if (elem >= 0) Region(o, elem);
                break;
            }
            case OP_BUILD_RESULT: {
                auto i = around.size();
                while (i > 0 && around[i - 1]->kind != OP_RETURN && around[i - 1]->kind != OP_RETURN_FROM && around[i - 1]->kind != OP_DEFER) i--;
                if (!i) { Bad("there is no return around it"); break; }
                auto ret = around[i - 1];
                if (ret->kind == OP_DEFER) { Bad("there is no return around it in the defer"); break; }
                auto &target = Target(*ret);
                if (!InRange(target.results, o.num)) Bad(cat(target.name, " has no result ", o.num));
                else if (!Is(target.results[o.num], T_GROW)) Bad(cat("result ", o.num, " of ", target.name, " is a value, which is not built"));
                else Region(o, Ty(target.results[o.num]).sub);
                break;
            }
            case OP_PRINT:
                Region(o, NOTYPE);
                break;
            case OP_WRITE: {
                auto elem = SinkOf(o, 0, false);
                if (elem >= 0) Want(o, 1, elem, "the element");
                break;
            }
            case OP_COPY: {
                auto elem = SinkOf(o, 0, false), has = Elements(o, 1);
                if (elem >= 0 && has >= 0 && elem != has) Bad(cat("its elements are ", TypeText(m, has), ", not ", TypeText(m, elem)));
                break;
            }
            case OP_RENDER:
                SinkOf(o, 0, true);
                break;
            case OP_CALL:
                Call(o);
                break;
            case OP_IF:
                Want(o, 0, boolean, "the condition");
                break;
            case OP_FOR: case OP_FOR_REF:
                Elements(o, 0, true);
                break;
            case OP_COUNT:
                Integers(2);
                break;
            case OP_PRODUCE: {
                auto want = around.empty() ? vector<TypeId> {} : Produced(*around.back());
                if (want.empty()) Bad("nothing wants its value here");
                else Match(o, want);
                break;
            }
            case OP_BREAK: case OP_CONTINUE: {
                auto to = Labelled(o.label);
                if (!to) Bad(cat(InDefer() ? "it would leave a defer, or " : "", ":", f->labels[o.label], " is not around it"));
                else if (o.kind == OP_CONTINUE && to->kind == OP_BLOCK) Bad(cat(":", f->labels[o.label], " is not a loop"));
                else if (o.kind == OP_BREAK) Match(o, to->results.empty() ? vector<TypeId> {} : vector<TypeId> { f->values[to->results[0]].type });
                break;
            }
            case OP_RETURN: case OP_RETURN_FROM: {
                if (InDefer()) Bad("it would leave a defer");
                if (o.kind == OP_RETURN_FROM) Running(o.callee);
                auto want = GivenValues(Target(o));
                auto builds = want.size() < Target(o).results.size();
                if (!o.blocks.empty() && !builds) Bad("it has nothing to build");
                else if (o.blocks.empty() && builds) Bad(cat(Target(o).name, " has results to be built"));
                else if (o.blocks.empty()) Match(o, want);
                else if (!o.args.empty()) Bad("its values belong in the block's produce");
                break;
            }
            case OP_ABORT:
                if (auto v = get_if<Val>(&o.args[0])) Want(*v, m.Slice(m.Int(8, false)), "the text");
                break;
            case OP_EXIT:
                Want(o, 0, i64, "the code");
                break;
            case OP_LOCAL: case OP_LOAD: case OP_REF: case OP_TEXT: case OP_SCOPE: case OP_BLOCK: case OP_LOOP: case OP_DEFER:
            case OP_UNREACHABLE: case OP_COUNT_:
                break;
        }
    }

    void Call(const Op &o) {
        auto &callee = m.functions[o.callee];
        if (!from[o.callee].empty() && InDefer()) Bad(cat("a return from in ", callee.name, " would leave a defer"));
        for (auto to : from[o.callee]) Running(to);
        size_t i = 0;
        size_t vals = 0, stores = 0, into = 0;
        for (auto &a : o.args) (holds_alternative<Val>(a) ? vals : holds_alternative<StorageRef>(a) ? stores : into)++;
        vector<TypeId> built;
        set<int> sinks;
        for (auto t : callee.results) if (Is(t, T_GROW)) built.push_back(Ty(t).sub);
        if (vals != callee.params.size()) { Bad(cat(callee.name, " takes ", callee.params.size(), " values, not ", vals)); return; }
        if (stores != callee.with.size()) { Bad(cat(callee.name, " is handed ", callee.with.size(), " storage, not ", stores)); return; }
        if (into != built.size()) { Bad(cat(callee.name, " builds ", built.size(), " results, not ", into)); return; }
        if (o.results.size() != callee.results.size() - built.size()) {
            Bad(cat(callee.name, " gives ", callee.results.size() - built.size(), " values, not ", o.results.size()));
            return;
        }
        for (auto p : callee.params) Want(o, i++, callee.values[p].type, "an argument");
        for (auto l : callee.with) {
            auto &want = callee.storage[l];
            auto &has = f->storage[get<StorageRef>(o.args[i++]).id];
            if (has.type != want.type) Bad(cat("@", has.name, " is ", An(has.type), ", not ", An(want.type)));
            if (want.kind == L_OWNED && has.kind == L_CAPTURED) Bad(cat("@", has.name, " belongs to another function, and cannot be handed over"));
        }
        for (auto elem : built) {
            if (auto id = get<SinkRef>(o.args[i]).id; !sinks.insert(id).second) Bad(cat(SinkName(id), " is for two of its results"));
            auto has = SinkOf(o, i++, false);
            if (has >= 0 && has != elem) Bad(cat(callee.name, " builds ", TypeText(m, elem), " elements, not ", TypeText(m, has)));
        }
    }
};

// ---- Scopes -----------------------------------------------------------------

struct Scopes : Checks {
    vector<char> given, there, open;    // Values, storage and sinks that can be named here.
    vector<int> values, storage;        // Those, in order, to take back at the end of a block.

    void Run(const Function &fn) {
        f = &fn;
        op = nullptr;
        given.assign(fn.values.size(), 0);
        there.assign(fn.storage.size(), 0);
        open.assign(fn.sinks.size(), 0);
        values.clear();
        storage.clear();
        for (auto v : fn.params) given[v] = 1;
        for (auto l : fn.with) there[l] = 1;
        Walk(fn.body, false);
    }

    void Give(int v) {
        given[v] = 1;
        values.push_back(v);
    }

    // The values of a block that has no way on but through its end stay.
    void Walk(const Block &b, bool stay) {
        auto nvalues = values.size(), nstorage = storage.size();
        for (auto v : b.binders) Give(v);
        if (b.sink >= 0) open[b.sink] = 1;
        for (auto &o : b.ops) Step(o);
        if (b.sink >= 0) open[b.sink] = 0;
        for (; storage.size() > nstorage; storage.pop_back()) there[storage.back()] = 0;
        if (!stay) for (; values.size() > nvalues; values.pop_back()) given[values.back()] = 0;
    }

    void Step(const Op &o) {
        op = &o;
        if (o.kind == OP_LOCAL) {
            storage.push_back(get<StorageRef>(o.args[0]).id);
            there[storage.back()] = 1;
        }
        for (auto &a : o.args) {
            if (auto v = get_if<Val>(&a)) Use(*v);
            else if (auto p = get_if<Place>(&a)) Use(*p);
            else if (auto l = get_if<StorageRef>(&a)) UseStorage(l->id);
            else if (auto d = get_if<SinkRef>(&a); d && !open[d->id]) Bad(cat("there is no ", SinkName(d->id), " here"));
        }
        auto region = o.blocks.size() == 1 && (o.blocks[0].sink >= 0 || o.kind == OP_SCOPE);
        // A defer's block runs when what is being built here may be finished.
        auto hidden = o.kind == OP_DEFER ? exchange(open, vector<char>(open.size(), 0)) : vector<char> {};
        for (auto &b : o.blocks) Walk(b, region);
        if (o.kind == OP_DEFER) open = std::move(hidden);
        for (auto v : o.results) Give(v);
    }

    void Use(const Val &v) {
        if (!v.Immediate() && !given[v.id]) Bad(cat("there is no ", ValueName(v), " here"));
    }
    void UseStorage(int id) {
        if (!there[id]) Bad(cat("there is no ", StorageName(id), " here"));
    }
    void Use(const Place &p) {
        if (p.onvalue) Use(Val { p.base }); else UseStorage(p.base);
        for (auto &s : p.steps)
            if (s.kind == S_INDEX) {
                Use(s.index);
                Use(s.limit);
            }
    }
};

// ---- Flow -------------------------------------------------------------------

// What may be true at a point of the program of one thing: whether a storage has
// contents, a result has been built, an append has begun. There is one of these
// for each way to get there, joined with |.
enum Has : uint8_t {
    H_NO = 1,
    H_YES = 2,
    H_CALLED = 4,               // Not known here: another function that uses it may have given it contents.
    H_GONE = 8,                 // It was handed over to a function as its own.
};

// Goes through a function the way it runs, and through the block of a defer
// wherever the defer runs.
struct Flow : Checks {
    const vector<set<int>> &from;       // ReturnsFrom.

    // The Has of each storage, and behind those that of each result and region
    // open there. A state further in only has more at its end.
    struct State {
        bool reached = false;
        vector<uint8_t> has;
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

    // The regions around this that build an array. What is known is, for an
    // append, whether it has begun, and for an assignment, whether one further
    // in has taken its place. Storage and results have that themselves.
    struct Region { const Op *op; size_t known, ret; };
    vector<Region> regions;
    vector<vector<int>> returns;        // For each return around this, where its results are known.

    // The blocks around this, and the defers they have come past.
    struct Scope { size_t known, regions; vector<const Op *> defers; };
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
    // others each time (`run`, 0 outside of defers).
    struct Ran { State after; vector<Problem> problems; };
    map<pair<int, State>, Ran> ran;
    int run = 0, runs = 0;

    void Run(const Function &fn) {
        f = &fn;
        op = nullptr;
        targets.assign(fn.labels.size(), {});
        regions.clear();
        returns.clear();
        scopes.clear();
        heads.clear();
        ran.clear();
        run = runs = 0;
        at = { true, vector<uint8_t>(fn.storage.size(), H_NO) };
        for (auto l : fn.with) at.has[l] = m.types[fn.storage[l].type].kind == T_GROW ? H_YES : H_CALLED;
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
        scopes.push_back({ at.has.size(), regions.size(), {} });
        const Op *before = nullptr;
        for (auto &o : b.ops) {
            op = &o;
            // Whether a call returns is not known here.
            if (o.kind == OP_UNREACHABLE && at.reached && !(before && before->kind == OP_CALL)) Bad("it can be reached");
            Step(o);
            before = &o;
        }
        Defers(scopes.back().defers);
        scopes.pop_back();
    }

    void Defers(vector<const Op *> defers) {
        auto cur = op;
        for (; !defers.empty() && at.reached; defers.pop_back()) {
            pair key { defers.back()->id, at };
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
        }
        regions = within;
        auto left = at;
        at.has.resize(known);
        at.reached = false;
        return left;
    }

    // ---- Uses ----

    // Its contents are read, changed or referred to.
    void Contents(int id) {
        if (!at.reached || Gone(id)) return;
        if (at.has[id] == H_NO) Bad(cat(StorageName(id), " has no contents yet"));
        else if (at.has[id] & H_NO) Bad(cat(StorageName(id), " has contents only on some of the ways here"));
    }

    // An array of a fixed size can be filled an element at a time, so its parts
    // are for the interpreter to look after.
    bool InParts(const Op &o, const Place &p) {
        if (m.types[f->storage[p.base].type].kind != T_FIXED) return false;
        return !p.steps.empty() || o.kind == OP_SLICE;
    }

    // What was handed over is not touched again.
    bool Gone(int id) {
        if (!at.reached || !(at.has[id] & H_GONE)) return false;
        Bad(cat(StorageName(id), " was handed over", at.has[id] == H_GONE ? "" : " on some of the ways here"));
        return true;
    }

    static bool Within(const Place &whole, const Place &p) {
        return whole.onvalue == p.onvalue && whole.base == p.base && whole.steps.size() <= p.steps.size() &&
               equal(whole.steps.begin(), whole.steps.end(), p.steps.begin());
    }

    // Nothing may use an array while it is assigned to.
    void Untouched(const Place &p) {
        for (auto &r : regions) {
            if (r.op->kind != OP_BUILD_ASSIGN) continue;
            auto &target = get<Place>(r.op->args[0]);
            if (!Within(target, p) || (op->kind == OP_BUILD_ASSIGN && target == p)) continue;
            Bad("it uses the array that is being assigned to");
            return;
        }
    }

    // Nor may one grow or shrink with elements being built behind it.
    void Resized(const Op &o) {
        for (auto &r : regions)
            if (r.op->kind == OP_BUILD_APPEND && r.op->args[0] == o.args[0] && at.reached && at.has[r.known] & H_YES) {
                Bad("it may change the length of an array while elements are being built behind it");
                return;
            }
    }

    static bool SameTarget(const Region &a, const Region &b) {
        return a.op->kind == b.op->kind && a.op->args == b.op->args && a.op->num == b.op->num && a.ret == b.ret;
    }

    // Something is written to a sink, or a call begins to.
    void Written(int sink) {
        const Region *to = nullptr;
        for (auto &r : regions) {
            if (r.op->blocks[0].sink == sink) {
                to = &r;
                if (at.reached && r.op->kind == OP_BUILD_APPEND) at.has[r.known] = H_YES;
            } else if (to && SameTarget(*to, r)) {
                Bad(cat(SinkName(sink), " has the same target as ", SinkName(r.op->blocks[0].sink), ", which is being built now"));
                return;
            } else if (to && r.op->kind == OP_BUILD_ASSIGN && to->op->kind == OP_BUILD_APPEND && r.op->args[0] == to->op->args[0]) {
                Bad("it builds behind the array that is being assigned to");
                return;
            }
        }
        if (to->op->kind != OP_BUILD_APPEND && at.reached && at.has[to->known] & H_YES) Bad(cat("a region in that of ", SinkName(sink), " has taken its place"));
    }

    // ---- Operations ----

    // One more thing that is known, until Forget.
    size_t Know() {
        at.has.push_back(H_NO);
        return at.has.size() - 1;
    }
    void Forget(size_t n) { at.has.resize(n); }

    void Step(const Op &o) {
        for (auto &a : o.args) {
            auto p = get_if<Place>(&a);
            if (!p) continue;
            if (!p->onvalue) {
                if (o.kind == OP_STORE && p->steps.empty()) at.has[p->base] = H_YES;
                else if (!InParts(o, *p)) Contents(p->base);
            }
            Untouched(*p);
        }
        // To render a reference is to read what it refers to.
        if (o.kind == OP_RENDER)
            if (auto v = get_if<Val>(&o.args[1]); v && !v->Immediate() && m.types[f->values[v->id].type].kind == T_REF)
                Untouched({ true, v->id, { { S_DEREF } } });
        switch (o.kind) {
            case OP_LOCAL:
                at.has[get<StorageRef>(o.args[0]).id] = H_NO;
                break;
            case OP_PUSH:
            case OP_POP:
            case OP_TRUNCATE:
                Resized(o);
                break;
            case OP_WRITE:
            case OP_COPY:
                Written(get<SinkRef>(o.args[0]).id);
                break;
            case OP_CALL:
                Call(o);
                break;
            case OP_BUILD_INIT: {
                auto id = get<StorageRef>(o.args[0]).id;
                Gone(id);
                Build(o, id, cat(StorageName(id), " has contents already"));
                break;
            }
            case OP_BUILD_RESULT:
                Build(o, returns.back()[o.num], cat("result ", o.num, " has been built already"));
                break;
            case OP_BUILD_ASSIGN:
                Assign(o);
                break;
            case OP_BUILD_APPEND: {
                Resized(o);
                auto known = Know();
                InRegion(o, known);
                Forget(known);
                break;
            }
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
            case OP_RETURN:
            case OP_RETURN_FROM:
                Return(o);
                Leave(0);
                break;
            case OP_ABORT:
            case OP_EXIT:
            case OP_UNREACHABLE:
                at.reached = false;
                break;
            default:
                break;
        }
    }

    void Call(const Op &o) {
        auto &callee = m.functions[o.callee];
        size_t next = 0;
        vector<int> own;
        for (auto &a : o.args) {
            if (auto d = get_if<SinkRef>(&a)) Written(d->id);
            auto l = get_if<StorageRef>(&a);
            if (!l) continue;
            Untouched({ false, l->id });
            if (callee.storage[callee.with[next++]].kind == L_OWNED) {
                Contents(l->id);
                own.push_back(l->id);
                for (auto &r : regions)
                    if (r.op->kind == OP_BUILD_INIT ? r.op->args[0] == a : r.op->kind == OP_BUILD_APPEND && Whole(r.op->args[0], l->id))
                        Bad(cat(StorageName(l->id), " is handed over in a region that builds in it"));
            } else {
                // The function may be what gives it contents, or go on to one
                // that is. But only a local's own function can build it.
                auto &has = at.has[l->id];
                if (m.types[f->storage[l->id].type].kind == T_GROW) Contents(l->id);
                else if (!Gone(l->id) && has & H_NO) has = (has & ~H_NO) | H_CALLED;
            }
        }
        for (auto id : own) {
            if (count(o.args.begin(), o.args.end(), Operand { StorageRef { id } }) > 1)
                Bad(cat(StorageName(id), " is handed over, and handed to it as well"));
            at.has[id] = H_GONE;
        }
        // It may leave the blocks here too, which runs their defers.
        if (!from[o.callee].empty()) {
            auto before = at;
            Leave(0);
            at = before;
        }
    }

    static bool Whole(const Operand &place, int id) { return get<Place>(place) == Place { false, id }; }

    void InRegion(const Op &o, size_t known) {
        regions.push_back({ &o, known, o.kind == OP_BUILD_RESULT ? returns.size() : 0 });
        Walk(o.blocks[0]);
        op = &o;
        regions.pop_back();
    }

    // What `known` stands for is built once: neither before the region, nor in
    // it by one that takes its place.
    void Build(const Op &o, size_t known, const string &already) {
        First(known, already);
        InRegion(o, known);
        First(known, REPLACED);
        at.has[known] = H_YES;
    }
    void First(size_t known, const string &already) {
        if (!at.reached || !(at.has[known] & H_YES)) return;
        Bad(already + (at.has[known] == H_YES ? "" : ", on some of the ways here"));
        at.has[known] = H_NO;       // Once is enough.
    }
    static constexpr const char *REPLACED = "its end is reached, though a region in it has taken its place";

    void Assign(const Op &o) {
        Resized(o);
        auto known = Know();
        InRegion(o, known);
        First(known, REPLACED);
        Forget(known);
        for (auto &r : regions)
            if (r.op->kind == o.kind && r.op->args[0] == o.args[0] && at.reached) at.has[r.known] = H_YES;
    }

    void Return(const Op &o) {
        if (o.blocks.empty()) return;
        auto &target = o.kind == OP_RETURN_FROM ? m.functions[o.callee] : *f;
        auto known = at.has.size();
        returns.emplace_back();
        for (auto t : target.results) returns.back().push_back(m.types[t].kind == T_GROW ? (int)Know() : -1);
        Walk(o.blocks[0]);
        op = &o;
        for (size_t i = 0; i < target.results.size() && at.reached; i++)
            if (auto k = returns.back()[i]; k >= 0 && at.has[k] != H_YES)
                Bad(cat("result ", i, " of ", target.name, at.has[k] == H_NO ? " is not built" : " is built only on some of the ways here"));
        returns.pop_back();
        Forget(known);
    }

    void Repeated(const Op &o) {
        auto known = at.has.size(), found = problems.size();
        Target none, &to = o.label >= 0 ? targets[o.label] : none;
        auto Body = [&]() {
            to = { scopes.size(), {}, {} };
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
};

// Everything that is wrong with the module, or nothing.
inline vector<Problem> Verify(Module &m) {
    vector<Problem> problems;
    Shape shape { { m, problems } };
    shape.Tables();
    if (!problems.empty()) return problems;
    auto Part = [&](auto &&part) {
        for (auto &fn : m.functions) part.Run(fn);
        return problems.empty();
    };
    if (!Part(shape)) return problems;
    for (auto &fn : m.functions) shape.Claims(fn);
    if (!problems.empty()) return problems;
    auto from = ReturnsFrom(m);
    if (Part(Types { { m, problems }, from }) && Part(Scopes { { m, problems } })) Part(Flow { { m, problems }, from });
    return problems;
}

}  // namespace goose::hir
