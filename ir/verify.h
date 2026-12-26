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

// Of each function, those that a call of it may go back to by a `return from`,
// itself not counted. If there are any, the caller's blocks are left as well. -1 is
// for those that are not in the module. `any`: whether there is a `return from` in the
// function or in one that it calls at all.
struct Returning { set<int> to; bool any = false; };
inline vector<Returning> ReturnsFrom(const Module &m) {
    vector<Returning> from(m.functions.size());
    vector<set<int>> callees(m.functions.size());
    for (size_t i = 0; i < m.functions.size(); i++) {
        auto Walk = [&](auto &self, const Block &b) -> void {
            for (auto &o : b.ops) {
                if (o.kind == OP_RETURN_FROM && o.callee != (int)i) { from[i].to.insert(o.callee); from[i].any = true; }
                if (o.kind == OP_CALL) callees[i].insert(o.callee);
                for (auto &sub : o.blocks) self(self, sub);
            }
        };
        auto &f = m.functions[i];
        Walk(Walk, f.body);
        if (f.declared) from[i] = { { f.leaves.begin(), f.leaves.end() }, f.returnsfrom };
    }
    for (auto again = true; again;) {
        again = false;
        for (size_t i = 0; i < from.size(); i++)
            for (auto callee : callees[i]) {
                for (auto to : set<int>(from[callee].to)) if (to != callee) again |= from[i].to.insert(to).second;
                again |= from[callee].any && !exchange(from[i].any, true);
            }
    }
    for (size_t i = 0; i < from.size(); i++) from[i].to.erase((int)i);
    return from;
}

// How many arrays a `return … from` brings, or at most one that can leave a call. -1: that
// can go to a function that is not in the module.
inline int Brings(const Module &m, const vector<Returning> &from, const Op &o) {
    auto Grow = [&](int f) { return (int)count_if(m.functions[f].results.begin(), m.functions[f].results.end(), [&](auto t) { return m.types[t].kind == T_GROW; }); };
    if (o.kind == OP_RETURN_FROM) return Grow(o.callee);
    auto most = 0;
    for (auto to : from[o.callee].to) {
        if (to < 0) return -1;
        most = max(most, Grow(to));
    }
    return most;
}

// Of each function, the number of those that it can call and that can call it, from 1. 0 if
// it cannot call itself. Only what the module shows.
inline vector<int> Cycles(const Module &m) {
    vector<set<int>> callees(m.functions.size());
    for (size_t i = 0; i < callees.size(); i++) {
        auto Walk = [&](auto &self, const Block &b) -> void {
            for (auto &o : b.ops) {
                if (o.kind == OP_CALL) callees[i].insert(o.callee);
                for (auto &sub : o.blocks) self(self, sub);
            }
        };
        Walk(Walk, m.functions[i].body);
    }
    // Tarjan's, with a stack of its own.
    vector<int> cycle(callees.size()), number(callees.size()), low(callees.size()), open;
    vector<char> isopen(callees.size());
    struct At { int function; set<int>::const_iterator next; };
    vector<At> path;
    auto numbers = 0, cycles = 0;
    auto Enter = [&](int i) {
        number[i] = low[i] = ++numbers;
        open.push_back(i);
        isopen[i] = 1;
        path.push_back({ i, callees[i].begin() });
    };
    for (size_t i = 0; i < callees.size(); i++) {
        if (number[i]) continue;
        for (Enter((int)i); !path.empty();) {
            auto [at, next] = path.back();
            if (next != callees[at].end()) {
                path.back().next++;
                if (!number[*next]) Enter(*next);
                else if (isopen[*next]) low[at] = min(low[at], number[*next]);
                continue;
            }
            path.pop_back();
            if (!path.empty()) low[path.back().function] = min(low[path.back().function], low[at]);
            if (low[at] != number[at]) continue;
            auto alone = open.back() == at && !callees[at].count(at);
            if (!alone) cycles++;
            for (auto last = -1; last != at;) {
                last = open.back();
                open.pop_back();
                isopen[last] = 0;
                cycle[last] = alone ? 0 : cycles;
            }
        }
    }
    return cycle;
}

// Gives the functions that can call each other a number, where they have none.
inline void NumberCycles(Module &m) {
    auto cycles = Cycles(m);
    map<int, int> given;
    auto most = 0;
    for (size_t i = 0; i < cycles.size(); i++) {
        auto has = m.functions[i].cycle;
        most = max(most, has);
        if (cycles[i] && has) given.insert({ cycles[i], has });
    }
    for (size_t i = 0; i < cycles.size(); i++) {
        if (!cycles[i] || m.functions[i].cycle) continue;
        auto [it, fresh] = given.insert({ cycles[i], most + 1 });
        most += fresh;
        m.functions[i].cycle = it->second;
    }
}

// Whether C can have a function of this name, and whether it can be one of the program's.
inline bool WordOfC(const string &name) {
    static const set<string_view> words = {
        "auto", "break", "case", "char", "const", "continue", "default", "do", "double", "else", "enum", "extern", "float", "for", "goto", "if",
        "inline", "int", "long", "register", "restrict", "return", "short", "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
        "unsigned", "void", "volatile", "while", "alignas", "alignof", "asm", "bool", "constexpr", "false", "nullptr", "static_assert",
        "thread_local", "true", "typeof", "typeof_unqual", "_Alignas", "_Alignof", "_Atomic", "_BitInt", "_Bool", "_Complex", "_Generic",
        "_Imaginary", "_Noreturn", "_Static_assert", "_Thread_local" };
    return words.count(name) > 0;
}
inline bool FreeInC(const string &name) {
    return ValidSymbol(name) && !WordOfC(name) && name[0] != '_' && !name.starts_with("gs_") && name != "main" && name != "goose_init" && name != "goose_exit";
}

// ---- Shape ------------------------------------------------------------------

struct Shape : Checks {
    // How often each is defined, and whether it is used.
    struct Entry { int defs = 0; bool used = false; };
    vector<Entry> values, storage, sinks, labels;
    set<int> ops, blocks;                           // Which ids are taken.
    set<int> taken;                                 // The storage that there is a take of.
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
        Globals();
        set<string> names;
        map<string, const Function *> symbols;
        const Function *start = nullptr;
        for (auto &fn : m.functions) {
            f = &fn;
            if (fn.starts && start) Bad(cat(start->name, " is what the program does before main already"));
            if (fn.starts) start = &fn;
            if (fn.starts && (fn.declared || fn.exported || fn.name == "main" || !fn.params.empty() || !fn.with.empty() || !fn.results.empty()))
                Bad("what the program does before main has a body, takes nothing, gives nothing, and is not called");
            InC(symbols);
            if (!ValidName(fn.name, true)) Bad("not a name for a function");
            else if (!names.insert(fn.name).second) Bad("there are two functions of this name");
            Signature();
            if (fn.name == "main" && (!fn.params.empty() || !fn.with.empty() || !fn.results.empty()))
                Bad("main takes nothing and gives nothing");
        }
        f = nullptr;
        if (start && m.lacksstart) Bad(cat(start->name, " is what the program does before main, which the module is said to lack"));
        if (!start && !m.lacksstart && any_of(m.globals.begin(), m.globals.end(), [](auto &g) { return !g.constant; })) Bad("nothing gives the globals their contents");
    }

    void Globals() {
        set<string> names;
        for (auto &g : m.globals) {
            if (!ValidGlobal(g.name)) Bad(cat("@", g.name, " is no name for a global"));
            else if (!names.insert(g.name).second) Bad(cat("there are two @", g.name));
            if (!ValidType(g.type)) { Bad(cat("@", g.name, " has no type")); continue; }
            if (!g.constant) {
                if (!g.data.empty()) Bad(cat("@", g.name, " has contents from the beginning, but is no constant"));
                continue;
            }
            if (g.let || !g.roots.empty()) Bad(cat("@", g.name, " is a constant, which has neither roots nor a let"));
            auto n = m.Scalars(g.type);
            if (n < 0) { Bad(cat("@", g.name, " is ", An(g.type), ", which is no constant")); continue; }
            auto t = g.type;
            while (m.types[t].kind == T_FIXED) t = m.types[t].sub;
            if ((size_t)n != g.data.size()) Bad(cat("@", g.name, " has ", g.data.size(), " integers, not ", n));
            else if (any_of(g.data.begin(), g.data.end(), [&](auto v) { return m.Immediate(t, v).bits != v; })) Bad(cat("@", g.name, " has what is no ", TypeText(m, t)));
        }
    }

    // What C and a function have to know of each other. Only integers and booleans pass between them yet.
    void InC(map<string, const Function *> &symbols) {
        if (f->pure && !f->external) Bad("only what is in C says that it is pure");
        if (f->symbol.empty() && !f->external) return;
        if (f->external && (!f->declared || f->exported)) Bad("it is in C, and so has no body here, and is not exported");
        if (f->external && f->name == "main") Bad("main is not in C");
        if (f->external && (!f->reaches.empty() || any_of(f->storage.begin(), f->storage.end(), [](auto &s) { return s.kind == L_GLOBAL; }))) Bad("it is in C, which knows of no global");
        if (!f->external && (!f->exported || f->declared)) Bad("it has a name in C, but is not exported, or not here");
        if (f->external ? !ValidSymbol(f->symbol) || WordOfC(f->symbol) : !FreeInC(f->symbol)) Bad("its name in C is not one that it can have");
        auto Scalar = [&](TypeId t) { return ValidType(t) && (m.types[t].kind == T_INT || m.types[t].kind == T_BOOL); };
        auto fine = f->with.empty() && f->results.size() < 2 && f->leaves.empty() && !f->returnsfrom;
        for (auto v : f->params) fine &= InRange(f->values, v) && Scalar(f->values[v].type);
        for (auto t : f->results) fine &= Scalar(t);
        if (!fine) Bad("C takes and gives integers and booleans, and gives at most one");
        // Two declarations can bind the same function in C.
        auto [it, fresh] = symbols.insert({ f->symbol, f });
        if (fresh) return;
        auto &other = *it->second;
        if (!f->external || !other.external) { Bad(cat(other.name, " has the same name in C")); return; }
        auto Same = [&](int v, int w) { return !InRange(f->values, v) || !InRange(other.values, w) || f->values[v].type == other.values[w].type; };
        if (f->results != other.results || !equal(f->params.begin(), f->params.end(), other.params.begin(), other.params.end(), Same)) Bad(cat(other.name, " is the same in C, and has other types"));
    }

    void Signature() {
        if (f->pos != -1 && !InRange(m.positions, f->pos)) Bad("the function's position is out of range");
        for (auto v : f->params) if (!InRange(f->values, v)) Bad("a parameter that is no value");
        for (auto l : f->with) {
            if (!InRange(f->storage, l)) Bad("it is handed what is no storage");
            else if (f->storage[l].kind != L_CAPTURED && f->storage[l].kind != L_OWNED)
                Bad(cat("it is handed ", StorageName(l), ", which is a ", f->storage[l].kind == L_GLOBAL ? "global" : "local"));
            else if (!ValidType(f->storage[l].type)) Bad(cat(StorageName(l), " has no type"));
            else if (f->storage[l].kind == L_OWNED && m.types[f->storage[l].type].kind != T_GROW)
                Bad(cat("it is handed ", StorageName(l), " as its own, which is ", An(f->storage[l].type), " and no T[>..]"));
        }
        for (auto t : f->results) if (!ValidType(t)) Bad("a result without a type");
        set<int> globals;
        for (auto &s : f->storage) {
            if (s.kind != L_GLOBAL) { if (s.global != -1) Bad(cat("@", s.name, " is a global, and is not")); continue; }
            if (!InRange(m.globals, s.global)) { Bad(cat("@", s.name, " is no global")); continue; }
            auto &g = m.globals[s.global];
            if (s.name != g.name || s.type != g.type || s.roots != g.roots || !s.given.empty() || s.once) Bad(cat("what it says of @", g.name, " is not what the module says"));
            if (!globals.insert(s.global).second) Bad(cat("it uses @", g.name, " twice"));
        }
        for (size_t i = 0; i < f->reaches.size(); i++)
            if (auto g = f->reaches[i]; !InRange(m.globals, g) || (i && g <= f->reaches[i - 1]) || globals.count(g)) Bad("what it reaches are no globals, in order, that it does not use");
        set<int> leaves;
        for (auto to : f->leaves) {
            if (to != -1 && (!InRange(m.functions, to) || &m.functions[to] == f)) Bad("it may return from what is no other function");
            else if (!leaves.insert(to).second) Bad("it says twice where it may return from");
        }
        if (!leaves.empty() && !f->returnsfrom) Bad("it may return from another function, but has no return from");
        if (!f->declared && f->returnsfrom) Bad("it has a body, and says what that shows");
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
            if (r.function == Root::GLOBAL) {
                if (r.cls || !InRange(m.globals, r.storage)) Bad(cat(what, " has a root that is no global"));
                else if (r.how == Root::IN && !m.HasRoom(m.globals[r.storage].type, t)) Bad(cat(what, " cannot lead into @", m.globals[r.storage].name, ", which is ", An(m.globals[r.storage].type)));
                continue;
            }
            if (!f) { Bad(cat(what, " has a root in a function")); continue; }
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

    // Once all types and functions are known to be right otherwise.
    void Claims() {
        f = nullptr;
        for (auto &g : m.globals) Check(g.roots, g.type, "@" + g.name, true);
    }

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
            if (s.kind == L_GLOBAL) continue;
            Check(s.roots, s.type, "@" + s.name, s.kind == L_CAPTURED);
            if (s.once && m.types[s.type].kind == T_GROW) Bad(cat("@", s.name, " is a T[>..], which is no let without a value"));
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
            auto global = false;
            if constexpr (is_same_v<T, Storage>) global = table[i].kind == L_GLOBAL;
            if (!global && !ValidName(name, false)) Bad(cat(sigil, name, " is not a name"));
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
        taken.clear();
        if (fn.mir && fn.declared) Bad("it is only declared, which is neither HIR nor MIR");
        if (fn.cycle < 0) Bad("a cycle's number is from 1");
        for (auto v : fn.params) DefineValue(v);
        for (auto l : fn.with) storage[l].defs++;
        for (size_t l = 0; l < fn.storage.size(); l++) if (fn.storage[l].kind == L_GLOBAL) storage[l].defs++;
        if (!fn.body.binders.empty() || fn.body.sink >= 0) Bad("the function's body has binders or a sink");
        if (!fn.declared) Walk(fn.body);
        else if (!fn.body.ops.empty()) Bad("it is only declared, but has a body");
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

    size_t Blocks(const Op &o) const {
        switch (o.kind) {
            case OP_IF:
                return 2;
            case OP_SCOPE: case OP_BLOCK: case OP_LOOP: case OP_FOR: case OP_FOR_REF: case OP_COUNT: case OP_DEFER:
                return 1;
            case OP_RETURN: case OP_CALL:
                return o.blocks.empty() ? 0 : 1;
            case OP_RETURN_FROM:
                return o.blocks.empty() ? 0 : f->mir ? 2 : 1;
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

        if (o.kind == OP_RETURN_FROM && f->mir && o.blocks.size() == 1) Bad("it does not say what is done when the function is left");
        else if (o.blocks.size() != Blocks(o)) Bad("not as many blocks as it has");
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
        auto stack = f->mir ? o.num >= 0 : o.num == -1;
        if (o.kind == OP_CALL && !stack) Bad(f->mir ? "it does not say which stacks are free" : "only in MIR it says which stacks are free");
        else if (o.kind == OP_PRINT && !stack) Bad(f->mir ? "it does not say which stack its text is on" : "only in MIR its text is on a stack");
        else if (strchr(info.args, 'N') ? o.num < 0 : o.kind != OP_CALL && o.kind != OP_PRINT && o.num != -1) Bad("not the number that it takes");
        if (o.why != Op::ASKED && o.kind != OP_COPY) Bad("only a copy says whether the program asks for it");
        else if (o.why == Op::MOVED && !f->mir) Bad("only in MIR a move is a copy");
        if (o.kind == OP_CALL && !o.blocks.empty() && !f->mir) Bad("only in MIR it says what is done when it is left");
        if (info.Has(f->mir ? 'H' : 'M')) Bad(cat("there is no ", info.name, " in ", f->mir ? "MIR" : "HIR"));
        if ((o.kind == OP_TAKE || o.kind == OP_TAKE_RESULT) && !o.args.empty())
            if (auto l = get_if<StorageRef>(&o.args[0]); l && !taken.insert(l->id).second) Bad("what it names has another take");
        if (o.kind == OP_CALL || o.kind == OP_RETURN_FROM ? !InRange(m.functions, o.callee) : o.callee != -1) Bad("not the function that it takes");

        auto named = loops || o.kind == OP_BLOCK || o.kind == OP_LOOP, jumps = o.kind == OP_BREAK || o.kind == OP_CONTINUE;
        if (named || jumps ? (jumps || o.label != -1) && !Use(labels, o.label) : o.label != -1) Bad("not the label that it takes");
        else if (named && o.label >= 0) labels[o.label].defs++;

        if (o.kind == OP_LOCAL && !o.args.empty())
            if (auto l = get_if<StorageRef>(&o.args[0]); l && InRange(f->storage, l->id)) {
                storage[l->id].defs++;
                if (f->storage[l->id].kind != L_LOCAL) Bad(f->storage[l->id].kind == L_GLOBAL ? "a local that is a global" : "a local that the function is handed");
                if (!ValidType(f->storage[l->id].type)) Bad(cat(StorageName(l->id), " has no type"));
            }
    }
};

// ---- Types ------------------------------------------------------------------

struct Types : Checks {
    const vector<Returning> &from;      // ReturnsFrom.
    // The operations around this one, from the outside in. LEFT stands for a `return … from` in
    // its left block, so that this is like the one of a call.
    vector<const Op *> around;
    inline static const Op LEFT { OP_CALL };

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
    // a defer or a left block.
    const Op *Labelled(int label) const {
        for (auto i = around.size(); i-- > 0;) {
            if (around[i]->kind == OP_DEFER || around[i]->kind == OP_CALL) return nullptr;
            if (around[i]->label == label) return around[i];
        }
        return nullptr;
    }
    bool In(OpKind kind) const { return any_of(around.begin(), around.end(), [&](auto o) { return o->kind == kind; }); }
    bool InDefer() const { return In(OP_DEFER); }
    // The return that it belongs to, or what is in between, or nullptr.
    const Op *OfReturn() const {
        for (auto i = around.size(); i-- > 0;)
            if (auto k = around[i]->kind; k == OP_RETURN || k == OP_RETURN_FROM || k == OP_DEFER || k == OP_CALL) return around[i];
        return nullptr;
    }

    // Where the program is entered, there is nothing else that it may go back to.
    void Running(int to) {
        if ((f->name == "main" || f->starts || !f->symbol.empty()) && (to < 0 || f != &m.functions[to])) Bad(cat("it may return from ", to < 0 ? "a function that is not here" : m.functions[to].name, ", which is not running"));
    }

    void Run(const Function &fn) {
        f = &fn;
        op = nullptr;
        around.clear();
        Walk(fn.body);
        op = nullptr;
        for (auto to : fn.leaves) Running(to);
        if (!fn.declared && !Ends(fn.body)) Bad("its body has to end in a return, or in what else ends a block");
    }

    // Only what the program does before main gives a global its contents.
    void First(int id) {
        auto &s = f->storage[id];
        if (s.kind != L_GLOBAL) return;
        if (!f->starts) Bad(cat("@", s.name, " gets its contents before main"));
        else if (m.globals[s.global].constant) Bad(cat("@", s.name, " is a constant, and has its contents"));
    }
    // Something new is put in place of all that is in a storage, by its name.
    void Replaced(const Operand &o) {
        auto p = get_if<Place>(&o);
        if (!p || p->onvalue || f->storage[p->base].kind != L_GLOBAL) return;
        auto &g = m.globals[f->storage[p->base].global];
        auto direct = none_of(p->steps.begin(), p->steps.end(), [](auto &s) { return s.kind == S_DEREF; });
        if (g.constant && direct) Bad(cat("@", g.name, " is a constant"));
        else if (g.let && p->steps.empty()) Bad(cat("@", g.name, " is a let, which has a value"));
    }

    static bool Ends(const Block &b) { return !b.ops.empty() && Info(b.ops.back().kind).Has('E'); }

    void Walk(const Block &b) {
        for (auto &o : b.ops) {
            op = &o;
            auto before = problems.size();
            Check(o);
            if (o.pos < 0 && problems.size() == before && (o.kind == OP_CALL || CanAbort(m, *f, o))) Bad("it needs a position");
            for (auto &sub : o.blocks) {
                auto left = &sub == LeftBlock(o);
                around.push_back(left && o.kind != OP_CALL ? &LEFT : &o);
                Walk(sub);
                around.pop_back();
                op = &o;
                if (!Ends(sub) && (left || !Produced(o).empty()))
                    Bad(cat(left ? "its left block" : o.kind != OP_IF ? "its block" : &sub == &o.blocks[0] ? "its first block" : "its else block",
                            " has to end in a ", left ? "leave" : "produce", ", or in what else ends a block"));
            }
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
                Replaced(o.args[0]);
                break;
            }
            case OP_STORE_INIT: {
                auto &p = get<Place>(o.args[0]);
                auto t = Of(o.args[0]);
                if (p.onvalue || !p.steps.empty() || f->storage[p.base].kind != L_GLOBAL) { Bad("it gives a global its contents, and this is none"); break; }
                if (Is(t, T_GROW)) Bad(cat(An(t), " is not stored, but built"));
                else Want(o, 1, t, "what is stored");
                First(p.base);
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
                else if (auto id = get<StorageRef>(o.args[0]).id; f->storage[id].kind != L_LOCAL && f->storage[id].kind != L_GLOBAL) Bad(cat(StorageName(id), " is not a local of ", f->name));
                else Region(o, Ty(t).sub);
                First(get<StorageRef>(o.args[0]).id);
                break;
            }
            case OP_BUILD_ASSIGN: case OP_BUILD_APPEND: {
                auto elem = Growing(o);
                if (elem >= 0) Region(o, elem);
                if (o.kind == OP_BUILD_ASSIGN) Replaced(o.args[0]);
                break;
            }
            case OP_BUILD_RESULT: {
                auto ret = OfReturn();
                if (!ret) { Bad("there is no return around it"); break; }
                if (ret->kind == OP_DEFER) { Bad("there is no return around it in the defer"); break; }
                if (ret->kind == OP_CALL) { Bad("the return around it is being left"); break; }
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
                if (o.why != Op::MOVED) break;
                auto p = get_if<Place>(&o.args[1]);
                if (!p || p->onvalue || !p->steps.empty() || !Is(Of(o.args[1]), T_GROW)) Bad("only a T[>..] that is storage by itself is moved");
                else if (auto region = around.empty() ? nullptr : around.back(); !region || region->kind != OP_BUILD_RESULT || region->blocks[0].sink != get<SinkRef>(o.args[0]).id)
                    Bad(cat(SinkName(get<SinkRef>(o.args[0]).id), " is no result of a return, to which something could be moved"));
                break;
            }
            case OP_MOVE: {
                auto elem = SinkOf(o, 0, false), t = Of(o.args[1]);
                if (auto &p = get<Place>(o.args[1]); p.onvalue || !p.steps.empty()) Bad("it moves what is not storage by itself");
                else if (!Is(t, T_GROW)) Bad(cat(An(t), " is a value, which is not moved"));
                else if (elem >= 0 && elem != Ty(t).sub) Bad(cat("its elements are ", TypeText(m, Ty(t).sub), ", not ", TypeText(m, elem)));
                auto to = get<SinkRef>(o.args[0]).id;
                auto region = around.empty() ? nullptr : around.back();
                if (!region || region->kind != OP_BUILD_RESULT || region->blocks[0].sink != to || region->blocks[0].ops.size() != 1)
                    Bad(cat(SinkName(to), " is no result of a return that has only this"));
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
                if (!to) Bad(cat(InDefer() ? "it would leave a defer, or " : In(OP_CALL) ? "it would leave a left block, or " : "", ":", f->labels[o.label], " is not around it"));
                else if (o.kind == OP_CONTINUE && to->kind == OP_BLOCK) Bad(cat(":", f->labels[o.label], " is not a loop"));
                else if (o.kind == OP_BREAK) Match(o, to->results.empty() ? vector<TypeId> {} : vector<TypeId> { f->values[to->results[0]].type });
                break;
            }
            case OP_RETURN: case OP_RETURN_FROM: {
                if (InDefer()) Bad("it would leave a defer");
                if (In(OP_CALL)) Bad("it would leave a left block");
                if (o.kind == OP_RETURN_FROM && f == &m.functions[o.callee]) Bad("it leaves the function that it is in, which is a return");
                else if (o.kind == OP_RETURN_FROM && m.functions[o.callee].starts) Bad("what the program does before main is left by nothing else");
                else if (o.kind == OP_RETURN_FROM) Running(o.callee);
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
            case OP_TAKE: case OP_GIVE: {
                auto id = get<StorageRef>(o.args[0]).id;
                if (f->storage[id].kind != L_LOCAL) Bad(cat(StorageName(id), " is not a local of ", f->name));
                else if (!Array(f->storage[id].type)) Bad(cat(An(f->storage[id].type), " has no place on a data stack"));
                break;
            }
            case OP_TAKE_RESULT: case OP_KEEP_RESULT: {
                auto id = get<StorageRef>(o.args[0]).id;
                auto in = OfReturn();
                if (f->storage[id].kind != L_LOCAL) Bad(cat(StorageName(id), " is not a local of ", f->name));
                else if (!InRange(f->results, o.num)) Bad(cat(f->name, " has no result ", o.num));
                else if (!Is(f->results[o.num], T_GROW)) Bad(cat("result ", o.num, " of ", f->name, " is a value, which is not built"));
                else if (f->storage[id].type != f->results[o.num]) Bad(cat(An(f->storage[id].type), " is not result ", o.num, " of ", f->name));
                else if (o.kind == OP_TAKE_RESULT && in) Bad(in->kind == OP_CALL ? "the function is being left" : "there is a return around it already");
                else if (o.kind == OP_KEEP_RESULT && (!in || in->kind != OP_RETURN)) Bad(cat("there is no return of ", f->name, " around it"));
                break;
            }
            case OP_LOCAL: case OP_LOAD: case OP_REF: case OP_TEXT: case OP_SCOPE: case OP_BLOCK: case OP_LOOP: case OP_DEFER:
            case OP_UNREACHABLE: case OP_DROP: case OP_COUNT_:
                break;
            case OP_LEAVE:
                if (around.empty() || around.back()->kind != OP_CALL) Bad("it is not the end of a left block");
                break;
            case OP_ASIDE: {
                auto of = around.empty() ? nullptr : around.back();
                if (!of || of == &LEFT || (of->kind != OP_CALL && of->kind != OP_RETURN_FROM) || &o != of->blocks[0].ops.data()) Bad("it does not begin a return from, or the left block of a call");
                else if (auto n = Brings(m, from, *of); n <= 0) Bad(n ? "nobody knows how many results there are" : "there are no results to be put aside");
                break;
            }
        }
    }

    void Call(const Op &o) {
        auto &callee = m.functions[o.callee];
        if (from[o.callee].any && InDefer()) Bad(cat("a defer calls ", callee.name, ", in which there is a return from"));
        if (from[o.callee].any && In(OP_CALL)) Bad(cat("it calls ", callee.name, ", in which there is a return from, while another is under way"));
        for (auto to : from[o.callee].to) Running(to);
        if (callee.starts) Bad(cat(callee.name, " is what the program does before main"));
        for (auto &s : callee.storage)
            if (s.kind == L_GLOBAL && none_of(f->storage.begin(), f->storage.end(), [&](auto &has) { return has.kind == L_GLOBAL && has.global == s.global; }))
                Bad(cat(callee.name, " uses @", s.name, ", and ", f->name, " does not say so"));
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
            if (has.kind == L_GLOBAL) Bad(cat("@", has.name, " is a global, which is not handed over"));
            if (want.kind == L_OWNED && has.kind == L_CAPTURED) Bad(cat("@", has.name, " belongs to another function, and cannot be handed over"));
            if (has.once != want.once) Bad(cat("@", has.name, " is ", has.once ? "" : "not ", "given a value only once, but ", callee.name, " says otherwise"));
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
    set<int> built;                     // The sinks of the results that the returns around have built.

    void Run(const Function &fn) {
        f = &fn;
        op = nullptr;
        given.assign(fn.values.size(), 0);
        there.assign(fn.storage.size(), 0);
        open.assign(fn.sinks.size(), 0);
        values.clear();
        storage.clear();
        built.clear();
        for (auto v : fn.params) given[v] = 1;
        for (auto l : fn.with) there[l] = 1;
        for (size_t l = 0; l < fn.storage.size(); l++) there[l] |= fn.storage[l].kind == L_GLOBAL;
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
            else if (auto d = get_if<SinkRef>(&a); d && !open[d->id] && !(o.kind == OP_DROP && built.count(d->id))) Bad(cat("there is no ", SinkName(d->id), " here"));
        }
        auto region = o.blocks.size() == 1 && (o.blocks[0].sink >= 0 || o.kind == OP_SCOPE);
        // A defer's block runs when what is being built here may be finished.
        auto hidden = o.kind == OP_DEFER ? exchange(open, vector<char>(open.size(), 0)) : vector<char> {};
        auto before = o.kind == OP_RETURN || o.kind == OP_RETURN_FROM ? built : set<int> {};
        for (auto &b : o.blocks) {
            // What it has built is not its own any more then.
            if (o.kind == OP_RETURN_FROM && &b == LeftBlock(o)) built = before;
            Walk(b, region);
        }
        if (o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) built = std::move(before);
        if (o.kind == OP_BUILD_RESULT) built.insert(o.blocks[0].sink);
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

// What is known is, behind the storage, whether each result was built, and of each
// region: of an append, whether it has begun, and of an assignment, whether one
// further in has taken its place.
struct Flow : FlowWalk<uint8_t> {
    const vector<Returning> &from;      // ReturnsFrom.
    // Whether storage has to have contents, but for a T[>..], which always has to.
    bool contents;
    vector<vector<int>> returns;        // For each return around this, where its results are known.

    Flow(Module &_m, vector<Problem> &_problems, const vector<Returning> &_from, bool _contents)
        : FlowWalk(_m, _problems), from(_from), contents(_contents) {}

    void Run(const Function &fn) {
        vector<uint8_t> has(fn.storage.size(), H_NO);
        for (auto l : fn.with) has[l] = m.types[fn.storage[l].type].kind == T_GROW ? H_YES : H_CALLED;
        for (size_t l = 0; l < fn.storage.size(); l++)
            if (fn.storage[l].kind == L_GLOBAL && !fn.starts) has[l] = H_YES;
        returns.clear();
        f = &fn;
        if (fn.starts) {
            globals.assign(m.globals.size(), -1);
            for (size_t l = 0; l < fn.storage.size(); l++) if (fn.storage[l].kind == L_GLOBAL) globals[fn.storage[l].global] = (int)l;
        }
        FlowWalk::Run(fn, std::move(has));
    }

    // ---- What the program does before main ----
    //
    // Each global gets its contents in its turn, and nothing names it before that. A constant
    // has them from the beginning.

    vector<int> globals;                // Of each, which storage of this function it is, or -1.

    // The first of those before `end` that has no contents, or -1. The names of two functions
    // for one global are the same.
    int Missing(size_t end) const {
        for (size_t g = 0; g < end; g++) if (!m.globals[g].constant && (globals[g] < 0 || at.has[globals[g]] != H_YES)) return (int)g;
        return -1;
    }
    void InTurn(int global) {
        if (!at.reached || !f->starts) return;
        if (auto g = Missing((size_t)global); g >= 0) Bad(cat("@", m.globals[g].name, " comes before @", m.globals[global].name, ", and has no contents yet"));
    }

    // ---- Uses ----

    // Its contents are read, changed or referred to.
    void Contents(int id) {
        if (!at.reached || Gone(id)) return;
        if (auto &s = f->storage[id]; s.kind == L_GLOBAL && m.globals[s.global].constant) return;
        else if (!contents && s.kind != L_GLOBAL && m.types[s.type].kind != T_GROW) return;
        if (at.has[id] == H_NO) Bad(cat(StorageName(id), " has no contents yet"));
        else if (at.has[id] & H_NO) Bad(cat(StorageName(id), " has contents only on some of the ways here"));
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
            if (r.op->kind != OP_BUILD_ASSIGN || Dropped(r)) continue;
            auto &target = get<Place>(r.op->args[0]);
            if (!Within(target, p) || (op->kind == OP_BUILD_ASSIGN && target == p)) continue;
            Bad("it uses the array that is being assigned to");
            return;
        }
    }

    // Nor may a T[n] be used in parts while it is being built: its elements may be there one after the
    // other, or all at the end. If a region further in has built it, it is there.
    void Unbuilt(int id) {
        if (!at.reached || at.has[id] == H_YES) return;
        for (auto &r : regions)
            if (r.op->kind == OP_BUILD_INIT && get<StorageRef>(r.op->args[0]).id == id && !Dropped(r)) {
                Bad("it uses the array that is being built");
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

    // Whether it has been given up, whichever way it got here, so that the way leads out of it. What
    // it was for is free then. Nobody knows where no way leads.
    bool Dropped(const Region &r) const { return at.reached ? !(at.has[r.dropped] & H_NO) : f->mir; }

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

    void Does(const Op &o) override {
        for (auto &a : o.args) {
            auto p = get_if<Place>(&a);
            if (!p) continue;
            if (!p->onvalue) {
                if (o.kind == OP_STORE_INIT) {
                    InTurn(f->storage[p->base].global);
                    First((size_t)p->base, cat(StorageName(p->base), " has contents already"));
                    at.has[p->base] = H_YES;
                } else if (f->storage[p->base].kind == L_GLOBAL) Contents(p->base);
                else if (Defines(o, *p)) at.has[p->base] = H_YES;
                else if (!InParts(o, *p)) Contents(p->base);
                else Unbuilt(p->base);      // The rest is for the interpreter to look after.
            }
            Untouched(*p);
        }
        // To render a reference is to read what it refers to.
        for (size_t i = 0; i < o.args.size(); i++)
            if (auto v = get_if<Val>(&o.args[i]); v && DoesTo(o, i) & DEEP && !v->Immediate() && m.types[f->values[v->id].type].kind == T_REF)
                Untouched({ true, v->id, { { S_DEREF } } });
        if (DoesToPlace(o, LONGER | SHORTER)) Resized(o);
        switch (o.kind) {
            case OP_LOCAL:
                at.has[get<StorageRef>(o.args[0]).id] = H_NO;
                break;
            case OP_GIVE: {
                auto &has = at.has[get<StorageRef>(o.args[0]).id];
                has = H_NO | (has & H_GONE);
                break;
            }
            case OP_KEEP_RESULT: {
                auto id = get<StorageRef>(o.args[0]).id;
                auto known = returns.back()[o.num];
                Contents(id);
                First(known, cat("result ", o.num, " has been built already"));
                at.has[known] = H_YES;
                at.has[id] = H_NO;
                break;
            }
            case OP_DROP:
                for (auto &r : regions) {
                    if (r.op->blocks[0].sink != get<SinkRef>(o.args[0]).id || !at.reached) continue;
                    at.has[r.dropped] = H_YES;
                    if (r.op->kind == OP_BUILD_APPEND) at.has[r.known] = H_NO;      // There is nothing behind the array any more.
                }
                break;
            case OP_WRITE:
            case OP_COPY:
            case OP_MOVE:
                Written(get<SinkRef>(o.args[0]).id);
                break;
            case OP_CALL:
                Call(o);
                break;
            case OP_BUILD_INIT: {
                auto id = get<StorageRef>(o.args[0]).id;
                Gone(id);
                if (f->storage[id].kind == L_GLOBAL) InTurn(f->storage[id].global);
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
                auto known = Know();
                InRegion(o, known);
                Forget(known);
                break;
            }
            case OP_RETURN:
            case OP_RETURN_FROM:
                Return(o);
                if (f->starts && at.reached) if (auto g = Missing(m.globals.size()); g >= 0) Bad(cat("@", m.globals[g].name, " has got no contents"));
                Leave(o);
                break;
            default:
                Control(o);
                break;
        }
    }

    void Call(const Op &o) {
        auto &callee = m.functions[o.callee];
        for (auto &s : callee.storage) {
            if (s.kind != L_GLOBAL) continue;
            auto id = (int)(find_if(f->storage.begin(), f->storage.end(), [&](auto &has) { return has.kind == L_GLOBAL && has.global == s.global; }) - f->storage.begin());
            Untouched({ false, id });
            if (!f->starts || !at.reached) continue;
            if (!m.globals[s.global].constant && at.has[id] != H_YES) Bad(cat(callee.name, " uses @", s.name, ", which has no contents yet"));
        }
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
                else if (!Gone(l->id) && has & H_NO) {
                    Unbuilt(l->id);
                    has = (has & ~H_NO) | H_CALLED;
                }
            }
        }
        for (auto id : own) {
            if (count(o.args.begin(), o.args.end(), Operand { StorageRef { id } }) > 1)
                Bad(cat(StorageName(id), " is handed over, and handed to it as well"));
            at.has[id] = H_GONE;
        }
        // It may leave the blocks here too, which runs their defers.
        if (!from[o.callee].to.empty()) {
            auto before = at;
            Leave(o);
            at = before;
        }
    }

    static bool Whole(const Operand &place, int id) { return get<Place>(place) == Place { false, id }; }

    void InRegion(const Op &o, size_t known) {
        auto dropped = Know();
        regions.push_back({ &o, known, o.kind == OP_BUILD_RESULT ? returns.size() : 0, dropped });
        Walk(o.blocks[0]);
        op = &o;
        regions.pop_back();
        Forget(dropped);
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
};

// ---- Data stacks ------------------------------------------------------------

// Of a function in MIR: that its arrays have their places when they are used, no two the
// same, and that whichever way it goes, each is given back.
struct Stacks : FlowWalk<uint8_t> {
    const vector<Returning> &from;      // ReturnsFrom.
    vector<int> cycles;                 // Cycles.
    static constexpr int NONE = -1, RESULT = -2;
    vector<int> stack;                  // Of each storage that has a take, which one. RESULT - n: where result n goes.
    // Each result that the returns around this build on a stack: whether that is done, which
    // is known behind the storage, and which scope the return's block is.
    struct Result { int num; size_t known, scope; bool here; };
    vector<Result> results;
    map<int, size_t> built;             // Which one a sink is for.
    struct Aside { int first, n; };     // The stacks that have the results of a return on its way.
    vector<Aside> asides;
    const Op *leaves = nullptr;         // Which operation those are of that begin now.

    Stacks(Module &_m, vector<Problem> &_problems, const vector<Returning> &_from)
        : FlowWalk(_m, _problems), from(_from), cycles(Cycles(_m)) {}

    void Run(const Function &fn) {
        f = &fn;
        op = nullptr;
        // Those that can call each other have to know it. In HIR it can be left out, and of two
        // that differ only one is named.
        auto index = &fn - m.functions.data();
        for (size_t i = 0; cycles[index] && i < cycles.size(); i++) {
            auto has = m.functions[i].cycle;
            if (cycles[i] != cycles[index] || (has && has == fn.cycle)) continue;
            if (!fn.mir && (!has || !fn.cycle || m.functions[i].mir || i > (size_t)index)) continue;
            Bad(cat("it can call ", m.functions[i].name, " and be called by it, but they have not the same cycle"));
            break;
        }
        if (!fn.mir) return;
        stack.assign(fn.storage.size(), NONE);
        results.clear();
        built.clear();
        asides.clear();
        auto Find = [&](auto &self, const Block &b) -> void {
            for (auto &o : b.ops) {
                if (o.kind == OP_TAKE || o.kind == OP_TAKE_RESULT) stack[get<StorageRef>(o.args[0]).id] = Which(o);
                for (auto &sub : o.blocks) self(self, sub);
            }
        };
        Find(Find, fn.body);
        FlowWalk::Run(fn, vector<uint8_t>(fn.storage.size(), H_NO));
    }

    static int Which(const Op &o) { return o.kind == OP_TAKE || o.kind == OP_PRINT ? o.num : RESULT - o.num; }
    static string Where(int place) { return place > NONE ? cat("on stack ", place) : cat("in result ", RESULT - place); }

    bool Needs(int id) const { return f->storage[id].kind == L_LOCAL && (stack[id] != NONE || m.types[f->storage[id].type].kind == T_GROW); }
    void Used(int id) {
        if (!at.reached || !Needs(id) || at.has[id] == H_YES) return;
        // Once is enough. But what was found in a loop is forgotten when it is gone through again.
        auto what = cat(StorageName(id), " has no place on a data stack");
        auto Told = [&](auto &p) { return p.function == f->name && p.message.starts_with(what); };
        if (none_of(problems.begin(), problems.end(), Told)) Bad(cat(what, at.has[id] & H_YES ? " on some of the ways here" : ""));
        at.has[id] = H_NO;
    }
    // The path of a loop is followed again in each round.
    void Begins(const Op &o) override {
        for (auto &a : o.args) if (auto p = get_if<Place>(&a); p && !p->onvalue) Used(p->base);
    }
    // Those that have a place, if only on some of the ways here.
    template<typename F> void Each(F f) { for (size_t i = 0; i < stack.size(); i++) if (at.has[i] & H_YES) f((int)i); }

    void Does(const Op &o) override {
        if (!at.reached) { Inside(o); return; }
        auto id = o.args.empty() || !holds_alternative<StorageRef>(o.args[0]) ? -1 : get<StorageRef>(o.args[0]).id;
        switch (o.kind) {
            case OP_LOCAL:
                at.has[id] = H_NO;
                return;
            case OP_TAKE:
            case OP_TAKE_RESULT:
                Each([&](int other) {
                    if (other == id) Bad(cat(StorageName(id), " has a place already"));
                });
                Free(Which(o), id);
                at.has[id] = H_YES;
                return;
            case OP_GIVE:
            case OP_KEEP_RESULT:
                if (stack[id] == NONE) Bad(cat(StorageName(id), " never has a place on a data stack"));
                else if (o.kind == OP_KEEP_RESULT && stack[id] != Which(o)) Bad(cat(StorageName(id), " has its place ", Where(stack[id])));
                else Used(id);
                // An array of a fixed size only counts what it has so far. If the way leads out
                // of the region from here, nothing has to be given up first.
                for (auto &r : regions)
                    if (Builds(*r.op, id) && Holds(r)) Bad(cat(StorageName(id), " is being built in ", SinkName(r.op->blocks[0].sink)));
                at.has[id] = H_NO;
                if (o.kind == OP_KEEP_RESULT) Built(o.num);
                return;
            case OP_DROP:
                Drop(get<SinkRef>(o.args[0]).id);
                return;
            case OP_ASIDE: {
                Aside a { o.num, Brings(m, from, *leaves) };
                for (auto i = 0; i < a.n; i++) Free(a.first + i);
                asides.push_back(a);
                return;
            }
            default: break;
        }
        for (auto &a : o.args) {
            if (auto p = get_if<Place>(&a); p && !p->onvalue) Used(p->base);
            if (auto l = get_if<StorageRef>(&a)) Used(l->id);
            if (auto s = get_if<SinkRef>(&a))
                for (auto &r : regions) {
                    if (r.op->blocks[0].sink != s->id) continue;
                    BuildsIn(*r.op);
                    if (Open(*r.op) && at.has[r.dropped] & H_YES) Bad(cat(SinkName(s->id), " has been given up"));
                }
        }
        if (o.kind == OP_CALL) Call(o);
        Inside(o);
    }

    // The innermost return's.
    Result &Which(int result) { return *find_if(results.rbegin(), results.rend(), [&](auto &r) { return r.num == result; }); }
    void Built(int result) { at.has[Which(result).known] = H_YES; }

    // Whether there is what a region has built on a data stack.
    bool Holds(const Region &r) {
        return Open(*r.op) && at.has[r.dropped] & H_NO;
    }

    // A region for a result begins. A return further out builds its own in the same place.
    void Begins(int sink, size_t result) {
        built[sink] = result;
        if (!at.reached || !results[result].here) return;
        for (size_t i = 0; i < result; i++) {
            if (!results[i].here || results[i].num != results[result].num) continue;
            // Once is enough.
            auto has = at.has[results[i].known] & H_YES;
            if (has) at.has[results[i].known] = H_CALLED;
            for (auto &r : regions) if (r.op->kind == OP_BUILD_RESULT && built[r.op->blocks[0].sink] == i && Holds(r)) has = at.has[r.dropped] = H_YES;
            if (has) Bad(cat("the return around it has not given up its result ", results[i].num));
        }
    }

    // Whether both build the same, so that the one further in has taken the place of the other.
    bool Instead(const Region &in, const Region &r) {
        if (in.op->kind != r.op->kind || in.op->kind == OP_PRINT) return false;
        return in.op->kind == OP_BUILD_RESULT ? built[in.op->blocks[0].sink] == built[r.op->blocks[0].sink] : in.op->args == r.op->args;
    }

    // Gives up what a region builds, or has built for a return that is left.
    void Drop(int sink) {
        for (auto &r : regions) {
            if (r.op->blocks[0].sink != sink) continue;
            if (!Open(*r.op)) Bad("it builds an array of a fixed size, which is not given up");
            else if (at.has[r.dropped] & H_YES) Bad("it has been given up already");
            else if (at.has[r.dropped] & H_CALLED || any_of(&r + 1, regions.data() + regions.size(), [&](auto &in) { return Instead(in, r) && Holds(in); }))
                Bad("a region in it has taken its place");
            at.has[r.dropped] = H_YES;
            return;
        }
        auto &has = at.has[results[built[sink]].known];
        if (has != H_YES) Bad(cat("result ", results[built[sink]].num, " is ", has & H_YES ? "there only on some of the ways here" : "not there"));
        has = H_CALLED;                 // So that the return cannot end here.
    }

    // Nothing is on a stack that something takes.
    void Free(int place, int by = -1) {
        Each([&](int id) { if (stack[id] == place && id != by) Bad(cat(StorageName(id), " has its place ", Where(place))); });
        for (auto &r : regions) if (r.op->kind == OP_PRINT && r.op->num == place && Holds(r)) Bad(cat("the text of ", SinkName(r.op->blocks[0].sink), " is ", Where(place)));
        for (auto &a : asides) if (place >= a.first && place - a.first < a.n) Bad(cat("a result that was put aside is ", Where(place)));
    }

    void Call(const Op &o) {
        auto &callee = m.functions[o.callee];
        for (auto &r : regions)
            if (r.op->kind == OP_PRINT && r.op->num >= o.num && Holds(r)) Bad(cat("the text of ", SinkName(r.op->blocks[0].sink), " is on stack ", r.op->num, ", which it leaves to ", callee.name));
        Each([&](int id) { if (stack[id] >= o.num) Bad(cat(StorageName(id), " has its place on stack ", stack[id], ", which it leaves to ", callee.name)); });
        for (auto &a : asides) if (a.first > o.num - a.n) Bad(cat("a result that was put aside is on stack ", a.first + a.n - 1, ", which it leaves to ", callee.name));
        if (f->cycle && callee.cycle == f->cycle && o.num) Bad(cat(callee.name, " can call ", f->name, ", so it has to leave all stacks to it"));
        auto left = !from[o.callee].to.empty();
        if (left == o.blocks.empty()) Bad(cat(callee.name, left ? " can be left, and it does not say what is done then" : " cannot be left"));
        if (o.blocks.empty()) return;
        auto before = at;
        auto aside = asides.size();
        leaves = &o;
        Leave(o);
        op = &o;
        asides.resize(aside);
        at = before;
    }

    // A region writes to an array of a fixed size, or is done with it. One that grows cannot
    // have been given back in it.
    void BuildsIn(const Op &region) {
        if (region.args.empty() || Open(region)) return;
        if (auto l = get_if<StorageRef>(&region.args[0])) Used(l->id);
        if (auto p = get_if<Place>(&region.args[0]); p && !p->onvalue) Used(p->base);
    }

    // Whether a region builds in this storage. It can also be what a reference leads to, which only the interpreter sees.
    static bool Builds(const Op &o, int id) {
        auto l = o.args.empty() ? nullptr : get_if<StorageRef>(&o.args[0]);
        auto p = o.args.empty() ? nullptr : get_if<Place>(&o.args[0]);
        return (l && l->id == id) || (p && !p->onvalue && p->base == id && p->steps.empty());
    }

    // Whether what a region builds lies on a data stack until its end.
    bool Open(const Op &o) { return o.kind == OP_BUILD_RESULT || o.kind == OP_PRINT || m.types[Typing { m, *f }.Of(o.args[0])].kind == T_GROW; }

    void Inside(const Op &o) {
        if (Info(o.kind).Has('R')) {
            // The result of another function goes somewhere else.
            if (at.reached && (o.kind == OP_PRINT || (o.kind == OP_BUILD_RESULT && results.back().here))) Free(Which(o));
            auto dropped = at.has.size();
            if (o.kind == OP_BUILD_RESULT) Begins(o.blocks[0].sink, &Which(o.num) - results.data());
            regions.push_back({ &o, 0, 0, dropped });
            at.has.push_back(H_NO);
            Walk(o.blocks[0]);
            op = &o;
            regions.pop_back();
            if (at.reached && at.has[dropped] & H_YES) Bad("its end is reached, though it has been given up");
            at.has.resize(dropped);
            if (o.kind != OP_BUILD_RESULT) BuildsIn(o);
            else Built(o.num);
            // There is nothing any more of what those around it have built of this result.
            for (auto &r : regions)
                if (o.kind == OP_BUILD_RESULT && r.op->kind == o.kind && built[r.op->blocks[0].sink] == built[o.blocks[0].sink] && at.has[r.dropped] & H_NO) at.has[r.dropped] = H_CALLED;
            return;
        }
        auto returns = o.kind == OP_RETURN || o.kind == OP_RETURN_FROM || o.kind == OP_LEAVE;
        if (returns && !o.blocks.empty()) {
            // It leaves only once it has this. What is built in it is on a stack until then.
            auto around = results.size(), known = at.has.size();
            auto &target = o.kind == OP_RETURN ? *f : m.functions[o.callee];
            for (size_t i = 0; i < target.results.size(); i++) {
                if (m.types[target.results[i]].kind != T_GROW) continue;
                results.push_back({ (int)i, at.has.size(), scopes.size(), o.kind == OP_RETURN });
                at.has.push_back(H_NO);
            }
            auto aside = asides.size();
            leaves = &o;
            Walk(o.blocks[0]);
            op = &o;
            for (auto i = around; i < results.size() && at.reached; i++)
                if (at.has[results[i].known] & H_CALLED) Bad(cat("result ", results[i].num, " has been given up"));
            results.resize(around);
            at.has.resize(known);
            // The rest is said of the `leave`.
            auto left = LeftBlock(o);
            if (left) Leave(o);
            asides.resize(aside);
            if (left) return;
        }
        op = &o;
        if (at.reached && (returns || o.kind == OP_BREAK || o.kind == OP_CONTINUE))
            for (auto i = returns ? 0 : scopes[targets[o.label].scope].regions; i < regions.size(); i++)
                if (Holds(regions[i])) Bad(cat("what is being built in ", SinkName(regions[i].op->blocks[0].sink), " is not given up"));
        if (at.reached && (returns || o.kind == OP_BREAK || o.kind == OP_CONTINUE))
            for (auto &r : results)
                if (at.has[r.known] & H_YES && (returns || targets[o.label].scope <= r.scope)) Bad(cat("result ", r.num, " is not given up"));
        if (returns && o.kind != OP_LEAVE) Leave(0);
        else if (o.kind != OP_CALL) Control(o);
    }

    // Each way out of a block has to have given back what has its place in it.
    void Ends(size_t scope) override {
        for (auto id : scopes[scope].locals) {
            if (!(at.has[id] & H_YES)) continue;
            Bad(cat(StorageName(id), " is not given back", at.has[id] & H_NO ? " on some of the ways here" : ""));
            at.has[id] = H_NO;
        }
    }
};

// Everything that is wrong with the module, or nothing. Without `contents`, that
// storage may be used before it has contents is not said, unless it is a T[>..]. For
// that is a rule of Goose's as well, which assigned.h looks after.
inline vector<Problem> Verify(Module &m, bool contents = true) {
    vector<Problem> problems;
    Shape shape { { m, problems } };
    shape.Tables();
    if (!problems.empty()) return problems;
    auto Part = [&](auto &&part) {
        for (auto &fn : m.functions) part.Run(fn);
        return problems.empty();
    };
    if (!Part(shape)) return problems;
    shape.Claims();
    for (auto &fn : m.functions) shape.Claims(fn);
    if (!problems.empty()) return problems;
    auto from = ReturnsFrom(m);
    if (Part(Types { { m, problems }, from }) && Part(Scopes { { m, problems } }) && Part(Stacks { m, problems, from })) Part(Flow { m, problems, from, contents });
    return problems;
}

}  // namespace goose::hir
