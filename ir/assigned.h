// Goose IR — whether every variable has a value before it is used, and whether a
// `let` that is declared without one gets it only once (docs/goose_spec.md §4.4,
// §7.5), also where a function assigns a variable of another, and where an exit
// leads out of several functions. It asks the type checker only which storage is
// such a `let` (Storage::once).
//
// The block of a `defer` runs at the exits, and what it assigns has a value from
// there on. Besides, it has to be right where it is written (§6.6), as if it ran
// there.
//
// Each function is gone through by itself, with what is not known at its beginning
// left open. That gives what is so of the variables of others where it is left,
// which each call then has. Once this has settled, what is so at each beginning
// follows from the calls. Nothing is lost by that: what may be so of a variable
// does not depend on any other.
#pragma once

namespace goose::hir {

// What may be so of storage at a point of the program, joined with |.
enum Assigned : uint8_t {
    A_NO = 1,
    A_YES = 2,
    A_GIVEN = 4,                // What was so when the function began.
};

// What is wrong. SHARED: the calls of a recursive cycle have the variable in common,
// so none of them may assign it, on whichever way (§4.4).
enum Misuse : uint8_t { M_USE, M_PART, M_AGAIN, M_SHARED };

struct Assignments : FlowWalk<uint8_t> {
    using Var = pair<int, int>;         // A function, and its storage.
    struct Spot {
        int function, op, storage;
        Misuse what;
        auto operator<=>(const Spot &) const = default;
    };

    int fn = -1;
    // Of each function, by the one that an exit leads to, what is so there of the
    // storage that it is handed.
    vector<map<int, State>> exits;
    // What there is to judge: as the program runs, and where defers are written.
    struct Facts {
        map<Spot, pair<const Op *, uint8_t>> seen;      // Each use and assignment, with what may be so there.
        map<pair<Var, Var>, uint8_t> handed;            // The same of storage that a call hands on.
        map<pair<int, int>, string> calls;              // With what this cannot tell, if there is something.
    };
    Facts facts[2];

    using FlowWalk::FlowWalk;

    void Settle() {
        exits.resize(m.functions.size());
        for (auto again = true; again;) {
            again = false;
            // A function that is called comes after most of its callers.
            for (auto i = m.functions.size(); i-- > 0;) {
                auto &g = m.functions[i];
                auto before = exits[i];
                vector<uint8_t> has(g.storage.size(), A_NO);
                for (auto l : g.with) has[l] = g.storage[l].kind == L_OWNED ? A_YES : A_GIVEN;
                // The verifier has looked at when globals get their contents.
                for (size_t l = 0; l < has.size(); l++) if (g.storage[l].kind == L_GLOBAL) has[l] = A_YES;
                fn = (int)i;
                Run(g, std::move(has));
                again = again || exits[i] != before;
            }
        }
    }

    void Note(const Op &o, int storage, Misuse what) {
        if (!at.reached) return;
        auto &s = facts[asis].seen[{ fn, o.id, storage, what }];
        s = { &o, s.second | at.has[storage] };
    }

    void Assign(const Op &o, int storage) {
        if (f->storage[storage].once) Note(o, storage, M_AGAIN);
        at.has[storage] = A_YES;
    }

    void Does(const Op &o) override {
        const Place *whole = nullptr;
        for (auto &a : o.args)
            if (auto p = get_if<Place>(&a); p && !p->onvalue) {
                if (Defines(o, *p)) whole = p;
                else Note(o, p->base, InParts(o, *p) ? M_PART : M_USE);
            }
        if (whole) Assign(o, whole->base);
        switch (o.kind) {
            case OP_LOCAL:
                at.has[get<StorageRef>(o.args[0]).id] = A_NO;
                break;
            case OP_BUILD_INIT:
            case OP_BUILD_ASSIGN:
            case OP_BUILD_APPEND:
            case OP_BUILD_RESULT:
                Walk(o.blocks[0]);
                if (o.kind == OP_BUILD_INIT) Assign(o, get<StorageRef>(o.args[0]).id);
                break;
            case OP_DEFER: {
                auto before = at;
                auto outer = exchange(asis, true);
                Defers({ &o });
                asis = outer;
                at = before;
                Control(o);
                break;
            }
            case OP_CALL:
                if (at.reached && !m.functions[o.callee].external) Call(o);
                break;
            case OP_RETURN:
            case OP_RETURN_FROM:
                if (!o.blocks.empty()) Walk(o.blocks[0]);
                Exit(o, o.kind == OP_RETURN ? fn : o.callee);
                break;
            default:
                Control(o);
        }
    }

    // Leaves this function, to where a call of `to` was made.
    void Exit(const Op &o, int to) {
        auto left = Leave(o);
        State there { left.reached, {} };
        for (auto l : f->with) there.has.push_back(left.has[l]);
        Join(exits[fn][to], there, there.has.size());
    }

    // A callee has only the ways out that were found so far. If there is none, what
    // follows is not reached yet.
    virtual void Call(const Op &o) {
        auto given = Hand(o);
        auto before = at, after = at;
        after.reached = false;
        for (auto &[to, left] : map<int, State>(exits[o.callee])) {
            if (!left.reached) continue;
            at = before;
            for (size_t i = 0; i < given.size(); i++) at.has[given[i]] = Then(left.has[i], before.has[given[i]]);
            // The call that it goes back to is this one, or one of a function further out.
            if (to == o.callee) after = at; else Exit(o, to);
        }
        at = after;
    }

    // The storage that a call hands on.
    vector<int> Hand(const Op &o) {
        auto &callee = m.functions[o.callee];
        vector<int> given;
        for (auto &a : o.args) if (auto l = get_if<StorageRef>(&a)) given.push_back(l->id);
        auto &unclear = facts[asis].calls[{ fn, o.callee }];
        for (size_t i = 0; i < given.size(); i++) {
            if (count(given.begin(), given.end(), given[i]) > 1) unclear = cat("in ", f->name, ", ", StorageName(given[i]), " is handed to ", callee.name, " twice");
            if (callee.storage[callee.with[i]].kind == L_OWNED) Note(o, given[i], M_USE);
            else facts[asis].handed[{ { fn, given[i] }, { o.callee, callee.with[i] } }] |= at.has[given[i]];
        }
        return given;
    }

    static uint8_t Then(uint8_t has, uint8_t given) { return has & A_GIVEN ? (has & ~A_GIVEN) | given : has; }

    // ---- What was found, once all functions were gone through ----

    // What `start` can become by one step or several.
    template<typename T, typename Steps> static set<T> After(const T &start, const Steps &steps) {
        set<T> all;
        vector<T> next { start };
        while (!next.empty()) {
            auto from = next.back();
            next.pop_back();
            for (auto &[way, _] : steps) if (way.first == from && all.insert(way.second).second) next.push_back(way.second);
        }
        return all;
    }

    // What more may be so where a function begins than what the calls hand it.
    virtual uint8_t Again(const Var &, uint8_t) const { return 0; }

    // What is wrong in the functions that the program can get to. If this cannot
    // tell, it says why in `unclear`.
    map<Spot, const Op *> Wrong(const Facts &facts, string &unclear) const {
        set<int> reached;
        for (size_t i = 0; i < m.functions.size(); i++) {
            if (!m.functions[i].exported && !m.functions[i].Entry()) continue;
            reached.merge(After((int)i, facts.calls));
            reached.insert((int)i);
        }
        for (auto &[way, why] : facts.calls) if (reached.count(way.first) && !why.empty()) unclear = why;
        map<pair<Var, Var>, uint8_t> steps;
        for (auto &way : facts.handed) if (reached.count(way.first.first.first)) steps.insert(way);
        map<Var, uint8_t> begins;       // What is so where a function begins.
        for (auto again = true; again;) {
            again = false;
            for (auto &[way, has] : steps) {
                auto &to = begins[way.second];
                auto with = uint8_t(to | Then(has, begins[way.first]));
                with |= Again(way.second, with);
                again = again || with != to;
                to = with;
            }
        }
        // What a cycle has in common, a function that it calls has as well.
        set<Var> shared;
        for (auto &[way, _] : steps) {
            auto &v = way.second;
            if (!m.functions[v.first].storage[v.second].once || shared.count(v)) continue;
            if (auto after = After(v, steps); after.count(v)) shared.insert(after.begin(), after.end());
        }
        map<Spot, const Op *> wrong;
        for (auto &[where, s] : facts.seen) {
            auto spot = where;
            if (!reached.count(spot.function)) continue;
            Var v { spot.function, spot.storage };
            auto given = begins.find(v);
            auto has = Then(s.second, given == begins.end() ? uint8_t(0) : given->second);
            if (spot.what == M_AGAIN && !(has & A_YES)) {
                if (!shared.count(v)) continue;
                spot.what = M_SHARED;
            } else if (spot.what != M_AGAIN && !(has & A_NO)) {
                continue;
            }
            wrong[spot] = s.first;
        }
        return wrong;
    }

    // Whether the checker lets an array be used in part before it has a value: only a
    // `var`, and only if any bits are a valid element.
    bool Allowed(const Storage &s) const {
        auto t = s.type;
        while (m.types[t].kind == T_FIXED) t = m.types[t].sub;
        return !s.once && m.types[t].kind == T_INT;
    }

    // Everything that breaks these rules. The module has to be right otherwise.
    vector<Problem> Check(string &unclear) {
        Settle();
        problems.clear();       // The verifier has said what the walk finds by itself.
        auto both = facts[1];
        for (auto &[way, why] : facts[0].calls) if (auto &to = both.calls[way]; to.empty()) to = why;
        for (auto &[way, has] : facts[0].handed) both.handed[way] |= has;
        for (auto &[spot, s] : facts[0].seen) both.seen[spot] = { s.first, both.seen[spot].second | s.second };
        auto runs = Wrong(facts[0], unclear), all = Wrong(both, unclear);
        for (auto &[spot, o] : all) {
            f = &m.functions[spot.function];
            op = o;
            auto &s = f->storage[spot.storage];
            auto name = s.name.substr(0, s.name.find('#'));
            auto text = spot.what == M_AGAIN ? cat("let ", name, " may be assigned already") :
                        spot.what == M_SHARED ? cat("let ", name, " is assigned in a recursive cycle, whose calls share it") :
                        cat(name, " may be used ", spot.what == M_PART ? "in part " : "", "before it is assigned");
            if (spot.what == M_PART && Allowed(s)) text += ", which the checker allows";
            if (!runs.count(spot)) text += ", where the defer is written";
            problems.push_back(Here(text));
        }
        return problems;
    }
};

}  // namespace goose::hir
