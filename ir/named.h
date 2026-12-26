// Goose IR — which of a function's own arrays are built where the caller wants a result
// (spec §7.3), for lower.h. ir/README.md says when that is so.
#pragma once

namespace goose::hir {

// What of a function may have to do with one array of its own: which values may lead into
// it. This does not follow the ways that the function goes, and calls may do anything with
// what they are handed.
struct Reach {
    const Module &m;
    const Function &f;
    int array;
    vector<bool> leads;                 // Each value.
    vector<bool> holds;                 // Each local, if one that is stored in it by its name may.
    bool stored = false;                // Any storage may hold one.
    bool more = false;
    vector<const Op *> labelled;

    Reach(const Module &_m, const Function &_f, int _array) : m(_m), f(_f), array(_array) {
        leads.assign(f.values.size(), false);
        holds.assign(f.storage.size(), false);
        labelled.assign(f.labels.size(), nullptr);
        do { more = false; Walk(f.body, nullptr); } while (more);
    }

    int Depth(TypeId t) const { return hir::Depth(m, t); }

    bool Leads(const Operand &o) const { auto v = get_if<Val>(&o); return v && !v->Immediate() && leads[v->id]; }

    // Whether what is in this storage may lead there. -1: in some.
    bool Holds(int storage) const {
        return stored || (storage >= 0 ? holds[storage] : find(holds.begin(), holds.end(), true) != holds.end());
    }

    // Whether a place may be in the array, its type, and the storage that it is in if no
    // reference is on the way, or -1.
    struct At { bool in; TypeId type; int storage; };
    At Where(const Place &p) const {
        At at { p.onvalue ? leads[p.base] : p.base == array, p.onvalue ? f.values[p.base].type : f.storage[p.base].type, p.onvalue ? -1 : p.base };
        for (size_t i = 0; i < p.steps.size(); i++) {
            // A value has led there already.
            if ((i || !p.onvalue) && Refers(at.type)) at = { Holds(at.storage), at.type, -1 };
            at.type = m.types[at.type].sub;
        }
        return at;
    }
    bool Refers(TypeId t) const { return m.types[t].kind == T_REF || m.types[t].kind == T_SLICE; }
    // The same of the elements of an array or slice.
    At Elements(const Operand &o) const {
        auto p = get_if<Place>(&o);
        if (!p) return { Leads(o), NOTYPE, -1 };
        auto at = Where(*p);
        return m.types[at.type].kind == T_SLICE ? At { Holds(at.storage), at.type, -1 } : at;
    }

    void Gives(int value, bool into) {
        if (!into || leads[value] || !Depth(f.values[value].type)) return;
        leads[value] = more = true;
    }
    void Stores(bool into, int storage = -1) {
        if (!into || stored) return;
        // Another function's can have two names here.
        if (storage < 0 || f.storage[storage].kind != L_LOCAL) stored = more = true;
        else if (!holds[storage]) holds[storage] = more = true;
    }

    void Walk(const Block &b, const Op *of) {
        for (auto &o : b.ops) {
            for (auto &route : Routes(o)) {
                if (route.from == Route::LITERAL) continue;
                auto &from = o.args[route.arg];
                auto into = false;
                switch (route.from) {
                    case Route::PLACE:       into = Where(get<Place>(from)).in; break;
                    case Route::INSIDE:      into = Holds(Where(get<Place>(from)).storage); break;
                    case Route::ELEMENTS:    into = Elements(from).in; break;
                    case Route::IN_ELEMENTS: into = Holds(Elements(from).storage); break;
                    default:                into = Leads(from);
                }
                if (route.to == Route::RESULT) {
                    auto &to = Loops(o) ? o.blocks[0].binders : o.results;
                    if (!to.empty()) Gives(to[0], into);
                } else if (auto p = get_if<Place>(&o.args[route.to])) {
                    Stores(into, Where(*p).storage);
                } else if (Depth(f.sinks[get<SinkRef>(o.args[route.to]).id].type)) {
                    Stores(into);
                }
            }
            switch (o.kind) {
                case OP_CALL: {
                    if (!Handed(o)) break;
                    for (auto v : o.results) Gives(v, true);
                    // It may put them into what holds references, or into a result.
                    auto holds = Slots(o);
                    for (auto &a : o.args) {
                        if (auto v = get_if<Val>(&a)) holds |= Depth(v->Immediate() ? v->type : f.values[v->id].type) > 1;
                        else if (auto l = get_if<StorageRef>(&a)) holds |= Depth(f.storage[l->id].type) > 0;
                        else holds |= Depth(f.sinks[get<SinkRef>(a).id].type) > 0;
                    }
                    Stores(holds);
                    break;
                }
                case OP_PRODUCE: case OP_BREAK: {
                    auto to = o.kind == OP_BREAK ? labelled[o.label] : of;
                    if (to->kind == OP_RETURN || to->kind == OP_RETURN_FROM) break;
                    for (size_t i = 0; i < o.args.size(); i++) Gives(to->results[i], Leads(o.args[i]));
                    break;
                }
                default: break;
            }
            if (o.label >= 0 && !o.blocks.empty()) labelled[o.label] = &o;
            for (auto &inner : o.blocks) Walk(inner, &o);
        }
    }

    // Whether what a call calls has to do with globals that hold references.
    bool Slots(const Op &o) const {
        auto &all = m.functions[o.callee].storage;
        return any_of(all.begin(), all.end(), [&](auto &s) { return s.kind == L_GLOBAL && Depth(s.type); });
    }

    // Whether an operation, without what is in its blocks, names the array or uses what may lead there.
    bool Handed(const Op &o) const {
        if (o.kind == OP_CALL && Holds(-1) && Slots(o)) return true;
        for (auto &a : o.args) {
            if (Leads(a)) return true;
            if (auto l = get_if<StorageRef>(&a); l && (l->id == array || Beyond(f.storage[l->id].type, l->id))) return true;
            if (auto v = get_if<Val>(&a); v && !v->Immediate() && Beyond(f.values[v->id].type, -1)) return true;
            if (auto p = get_if<Place>(&a)) {
                if (p->onvalue ? leads[p->base] : p->base == array) return true;
                if (p->onvalue ? Beyond(f.values[p->base].type, -1) : Beyond(f.storage[p->base].type, p->base)) return true;
            }
        }
        return false;
    }
    // Whether something may lead there that is read on the way through a value, or through what is in a storage.
    bool Beyond(TypeId t, int storage) const { return Depth(t) > 1 ? Holds(-1) : Depth(t) && storage >= 0 && Holds(storage); }

    // Whether it, or something in it, may read the array, or change it.
    bool Uses(const Op &o) const {
        if (Handed(o)) return true;
        for (auto &b : o.blocks) for (auto &inner : b.ops) if (Uses(inner)) return true;
        return false;
    }
    bool Changes(const Op &o) const {
        auto changes = o.kind == OP_CALL;
        for (size_t i = 0; i < o.args.size(); i++) changes |= !holds_alternative<SinkRef>(o.args[i]) && DoesTo(o, i) & (WRITES | LONGER | SHORTER);
        if (changes && Handed(o)) return true;
        for (auto &b : o.blocks) for (auto &inner : b.ops) if (Changes(inner)) return true;
        return false;
    }
};

// Which local is built as which result.
struct Named {
    const Module &m;
    const Function &f;
    vector<int> as;                     // Of each storage, the number of the result, or -1.

    // A return with a block, and the arrays that are there then.
    struct Return { const Op *op; vector<int> there; };
    vector<Return> returns;
    vector<vector<int>> around;         // Of each array, those that were there before it in the same blocks.
    vector<int> locals;                 // In the order in which they are declared.

    Named(const Module &_m, const Function &_f) : m(_m), f(_f), as(_f.storage.size(), -1), around(_f.storage.size()) {
        vector<int> there;
        Find(f.body, there);
        auto n = (int)f.results.size();
        // Which results each may be. First comes a result for which no other is ever returned,
        // since the spec promises that one, and then one that no other can be.
        vector<vector<int>> can(n);
        for (auto id : locals) for (auto i = 0; i < n; i++) if (Can(id, i)) can[i].push_back(id);
        for (auto promised : { true, false })
            for (auto i = 0; i < n; i++)
                if (can[i].size() == 1 && as[can[i][0]] < 0 && (!promised || Moved(i).size() == 1)) as[can[i][0]] = i;
        for (auto i = 0; i < n; i++)
            for (auto id : can[i])
                if (as[id] < 0 && none_of(locals.begin(), locals.end(), [&](int other) { return as[other] == i && Together(id, other); })) as[id] = i;
    }

    // `inside`: of a return, which may have begun to build a result. An array there is none.
    void Find(const Block &b, vector<int> &there, bool inside = false) {
        auto before = there.size();
        for (auto &o : b.ops) {
            if (o.kind == OP_LOCAL) {
                if (inside) continue;
                auto id = get<StorageRef>(o.args[0]).id;
                if (m.types[f.storage[id].type].kind != T_GROW) continue;
                around[id] = there;
                there.push_back(id);
                locals.push_back(id);
                continue;
            }
            auto returns = (o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) && !o.blocks.empty();
            if (returns && o.kind == OP_RETURN) this->returns.push_back({ &o, there });
            for (auto &inner : o.blocks) Find(inner, there, inside || returns);
        }
        there.resize(before);
    }

    static bool Has(const vector<int> &all, int id) { return find(all.begin(), all.end(), id) != all.end(); }
    bool Together(int a, int b) const { return Has(around[a], b) || Has(around[b], a); }

    // The operation in a return's block that builds a result, or has those in it that do. -1:
    // the return never gets that far.
    static int At(const Op &ret, int result) {
        auto &ops = ret.blocks[0].ops;
        auto Builds = [&](auto &self, const Op &o) -> bool {
            if (o.kind == OP_BUILD_RESULT && o.num == result) return true;
            if (o.kind == OP_RETURN || o.kind == OP_RETURN_FROM) return false;      // Another one's.
            for (auto &b : o.blocks) for (auto &inner : b.ops) if (self(self, inner)) return true;
            return false;
        };
        for (size_t i = 0; i < ops.size(); i++) if (Builds(Builds, ops[i])) return (int)i;
        return -1;
    }

    // The storage that this operation gives as a result, and nothing else. Or -1.
    static int Gives(const Op &o) {
        if (o.kind != OP_BUILD_RESULT || o.blocks[0].ops.size() != 1 || o.blocks[0].ops[0].kind != OP_MOVE) return -1;
        return get<Place>(o.blocks[0].ops[0].args[1]).base;
    }

    set<int> Moved(int result) const {
        set<int> all;
        for (auto &r : returns) if (auto i = At(*r.op, result); i >= 0) if (auto id = Gives(r.op->blocks[0].ops[i]); id >= 0) all.insert(id);
        return all;
    }

    // Whether a break or continue in a return leaves that.
    static bool Leaves(const Op &ret) {
        set<int> inside, to;
        auto Look = [&](auto &self, const Op &o) -> void {
            if (o.label >= 0) (o.blocks.empty() ? to : inside).insert(o.label);
            for (auto &b : o.blocks) for (auto &inner : b.ops) self(self, inner);
        };
        Look(Look, ret);
        return !includes(inside.begin(), inside.end(), to.begin(), to.end());
    }

    // Each return has to give it as this result, and not change it after that. Or it does not need
    // it any more when the result is built, and nothing can go on with it instead.
    bool Can(int id, int result) const {
        auto moved = false;
        optional<Reach> reach;
        for (auto &r : returns) {
            if (!Has(r.there, id)) continue;
            auto &ops = r.op->blocks[0].ops;
            auto at = At(*r.op, result);
            if (at < 0) continue;
            if (!reach) reach.emplace(m, f, id);
            auto gives = Gives(ops[at]) == id;
            if (!gives && Leaves(*r.op)) return false;
            for (auto i = (size_t)at + gives; i < ops.size(); i++) if (gives ? reach->Changes(ops[i]) : reach->Uses(ops[i])) return false;
            moved |= gives;
        }
        return moved;
    }
};

}  // namespace goose::hir
