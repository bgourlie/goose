// Goose IR — what an operation does to storage, and where references go, by the table in hir.h.
// Who has to know that of any operation asks here: the verifier, the analyses, the lowering, what c.h prints
// from. The interpreter sees what really happens, and compares.
#pragma once
#include "hir.h"

namespace goose::hir {

enum Does : uint8_t { READS = 1, DEEP = 2, LENGTH = 4, WRITES = 8, LONGER = 16, SHORTER = 32, EMPTIES = 64, REFERS = 128 };

constexpr string_view DOES = "rRnw+-0a";    // Their letters, in order. That something leads into it from now on, a, follows from where references go.

// A reference that goes from one place to another.
struct Route {
    enum From : uint8_t { VALUE, PLACE, INSIDE, ELEMENTS, IN_ELEMENTS, LITERAL } from = VALUE;
    int arg = 0;                // Of which operand.
    int to = RESULT;
    static constexpr int RESULT = -1;       // Or what a round of a loop is entered with.
    bool operator==(const Route &) const = default;
};

constexpr int NARGS = 4;

// Whether each operand has its letters, and no other. N and T are none.
constexpr bool Matches(string_view args, string_view does) {
    size_t n = 0, groups = !does.empty(), first = 0;
    for (auto c : args) n += c != 'N' && c != 'T';
    for (size_t i = 0; i <= does.size() && !does.empty(); i++) {
        if (i < does.size() && does[i] != ' ') {
            auto c = does[i];
            if (c == '.' ? i != first || (i + 1 < does.size() && does[i + 1] != ' ') : c == 'a' || DOES.find(c) == string_view::npos || does.substr(first, i - first).find(c) != string_view::npos) return false;
            continue;
        }
        if (i == first) return false;
        groups += i < does.size();
        first = i + 1;
    }
    return n == groups && n <= NARGS;
}
// Whether each route is one, from an operand that can be that, and to where something can be put.
constexpr bool Lead(string_view args, char results, string_view routes) {
    auto Operand = [&](char number) {
        for (auto c : args) if (c != 'N' && c != 'T' && number-- == '0') return c;
        return '?';
    };
    while (!routes.empty()) {
        auto n = min(routes.find(' '), routes.size());
        auto s = routes.substr(0, n);
        routes.remove_prefix(n);
        if (!routes.empty()) routes.remove_prefix(1);
        if (s.size() < 3 || s[s.size() - 2] != '>') return false;
        auto from = s.substr(0, s.size() - 2);
        auto to = s.back();
        // A loop brings something to its rounds.
        if (to == '%' ? results == '0' && args != "a" : Operand(to) != 'p' && Operand(to) != '$') return false;
        if (from == "t" ? args != "t" : from.size() == 1 && Operand(from[0]) != 'v') return false;
        if (from == "t" || from.size() == 1) continue;
        auto of = Operand(from.back());
        auto how = from.substr(0, from.size() - 1);
        if (how == "&" || how == "*" ? of != 'p' : how == "[" || how == "*[" ? of != 'p' && of != 'a' : true) return false;
    }
    return true;
}
#define X(kind, name, args, results, flags, does, routes) \
    static_assert(Matches(args, does), name ": of each operand it has to say what is done there"); \
    static_assert(Lead(args, results, routes), name ": this is not how references go");
GOOSE_HIR_OPS(X)
#undef X
static_assert(!Matches("vv", " ") && !Matches("vv", "r ") && !Matches("v", ".r") && !Matches("v", "rr") && !Matches("v", ". .") && Matches("Tpv", "rn ."));
static_assert(!Lead("pv", '0', "1>") && !Lead("pv", '0', "2>0") && !Lead("pv", '0', "0>1") && !Lead("v", '1', "&0>%") && !Lead("pv", '0', "1>%"));

// The table, read. Only the test of it (test/does.py) changes anything here.
struct Table {
    array<array<uint8_t, NARGS>, OP_COUNT_> does {};
    array<vector<Route>, OP_COUNT_> routes;
    array<string, OP_COUNT_> flags;

    Table() {
        for (int k = 0; k < OP_COUNT_; k++) {
            auto &info = Info((OpKind)k);
            auto arg = 0;
            for (auto c = info.does; *c; c++) {
                if (*c == ' ') arg++;
                else if (*c != '.') does[k][arg] |= Letter(*c) | (*c == 'R' ? READS | LENGTH : 0);
            }
            string_view all = info.routes;
            while (!all.empty()) {
                auto n = min(all.find(' '), all.size());
                routes[k].push_back(Read(all.substr(0, n)));
                all.remove_prefix(min(n + 1, all.size()));
            }
            flags[k] = info.flags;
        }
    }

    static uint8_t Letter(char c) { return uint8_t(1 << DOES.find(c)); }
    static Route Read(string_view s) {
        Route route;
        size_t i = 0;
        auto Is = [&](string_view start, Route::From from) { if (s.starts_with(start)) { route.from = from; i = start.size(); } };
        Is("&", Route::PLACE);
        Is("*", Route::INSIDE);
        Is("[", Route::ELEMENTS);
        Is("*[", Route::IN_ELEMENTS);
        Is("t", Route::LITERAL);
        if (route.from != Route::LITERAL) route.arg = s[i++] - '0';
        if (auto to = s[i + 1]; to != '%') route.to = to - '0';
        return route;
    }

    // `load 0 -r` takes a letter from what is done to operand 0 of a load, and `load 0 +w` adds
    // one. `load route -*0>%` and `load flag +A` are the same for the other columns. Here R is
    // only what it has more than r and n.
    // One that is not in the table cannot be taken from it.
    bool Change(string_view change) {
        auto last = change.rfind(' '), first = last == string_view::npos || !last ? last : change.rfind(' ', last - 1);
        if (first == string_view::npos || last + 2 >= change.size()) return false;
        auto name = change.substr(0, first), what = change.substr(first + 1, last - first - 1), rest = change.substr(last + 2);
        auto adds = change[last + 1] == '+';
        for (int k = 0; k < OP_COUNT_; k++) {
            if (Info((OpKind)k).name != name) continue;
            if (what == "route") {
                if (!Lead(Info((OpKind)k).args, Info((OpKind)k).results, rest)) return false;
                auto route = Read(rest);
                if (adds) routes[k].push_back(route); else return erase(routes[k], route) > 0;
            } else if (what == "flag") {
                if (adds) flags[k] += rest; else return erase(flags[k], rest[0]) > 0;
            } else if (what.size() == 1 && what[0] >= '0' && what[0] < '0' + NARGS && DOES.find(rest[0]) != string_view::npos) {
                auto &to = does[k][what[0] - '0'];
                if (!adds && !(to & Letter(rest[0]))) return false;
                to = adds ? to | Letter(rest[0]) : to & (uint8_t)~Letter(rest[0]);
            } else {
                return false;
            }
            return true;
        }
        return false;
    }
};
inline Table &TheTable() { static Table table; return table; }

inline string DoesText(uint8_t does) {
    string s;
    for (size_t i = 0; i < DOES.size(); i++) if (does & 1 << i) s += DOES[i];
    return s;
}

// That to a result is there even if the operation has none, which is up to who asks.
inline const vector<Route> &Routes(const Op &o) { return TheTable().routes[o.kind]; }
inline uint8_t DoesTo(const Op &o, size_t arg) {
    if (arg >= NARGS) return 0;
    auto does = TheTable().does[o.kind][arg];
    for (auto &r : Routes(o))
        if (r.arg == (int)arg && (r.from == Route::PLACE || r.from == Route::ELEMENTS) && !(Info(o.kind).results == '?' && o.results.empty())) does |= REFERS;
    return does;
}
// Whether it does so to a place, by itself and not by what is in its blocks.
inline bool DoesToPlace(const Op &o, uint8_t what) {
    for (size_t i = 0; i < o.args.size(); i++) if (holds_alternative<Place>(o.args[i]) && DoesTo(o, i) & what) return true;
    return false;
}
inline bool Flagged(const Op &o, char flag) { return TheTable().flags[o.kind].find(flag) != string::npos; }

// How many references there are one behind the other. A value that a pass has left behind may
// have any type.
inline int Depth(const Module &m, TypeId t) {
    auto n = 0;
    for (; InRange(m.types, t); t = m.types[t].sub) n += m.types[t].kind == T_REF || m.types[t].kind == T_SLICE;
    return n;
}

// What is done to one storage that an operand leads to, once `level` references have been
// followed: 0 is the storage that it names. With DEEP all that leads on from there is read, too,
// and how long that is. A call does all of it there.
struct Access { int arg, level; uint8_t does; };

// What any function may do with what it is handed.
constexpr uint8_t ANYTHING = READS | DEEP | LENGTH | WRITES | LONGER | SHORTER | REFERS;

// All storage that an operation touches, in the order in which it gets there, but for what is
// in its blocks, and in the defers that it runs in HIR if it leaves some. Of a call that is what it could be by the types. A region does it from its
// beginning to its end, and a loop in each round.
template<typename F> void Accesses(const Module &m, const Function &f, const Op &o, F &&access) {
    auto Say = [&](int arg, int level, uint8_t does, TypeId t) {
        if (t >= 0 && m.types[t].kind != T_GROW) does &= (uint8_t)~(LENGTH | LONGER | SHORTER);
        if (does) access(Access { arg, level, does });
    };
    for (size_t i = 0; i < o.args.size(); i++) {
        auto n = (int)i;
        auto does = o.kind == OP_CALL ? ANYTHING : DoesTo(o, i);
        if (auto v = get_if<Val>(&o.args[i])) {
            auto t = v->Immediate() ? v->type : f.values[v->id].type;
            if (!Depth(m, t)) continue;
            // How long a slice is, it says itself. A call can do more further on, which is said here, too.
            while (m.types[t].kind == T_FIXED) t = m.types[t].sub;
            Say(n, 1, does, o.kind == OP_CALL ? NOTYPE : m.types[t].sub);
        } else if (auto p = get_if<Place>(&o.args[i])) {
            auto t = p->onvalue ? f.values[p->base].type : f.storage[p->base].type;
            auto level = 0;
            for (size_t j = 0; j < p->steps.size(); j++) {
                auto &ty = m.types[t];
                // The way through a reference reads that, unless it is a value. And an index is below a length.
                if (ty.kind == T_REF || ty.kind == T_SLICE) {
                    if (j || !p->onvalue) Say(n, level, READS, NOTYPE);
                    level++;
                } else if (ty.kind == T_GROW) {
                    Say(n, level, LENGTH, t);
                }
                t = ty.sub;
            }
            // The elements of a slice are somewhere else, and the slice says how many there are.
            if (m.types[t].kind == T_SLICE && does & LENGTH) {
                Say(n, level++, READS, NOTYPE);
                does &= (uint8_t)~LENGTH;
                t = m.types[t].sub;
            }
            Say(n, level, does, t);
        } else if (auto l = get_if<StorageRef>(&o.args[i])) {
            auto owned = false;
            if (o.kind == OP_CALL) {
                auto &callee = m.functions[o.callee];
                owned = callee.storage[callee.with[i - callee.params.size()]].kind == L_OWNED;
            }
            Say(n, 0, owned ? does | EMPTIES : does, f.storage[l->id].type);
        } else if (holds_alternative<SinkRef>(o.args[i])) {
            Say(n, 0, o.kind == OP_CALL ? LONGER : does, NOTYPE);
        }
    }
}

// Whether nothing is another way once this is done, but for its results. It can end the
// program, or claim something. Storage that begins was nobody's before.
inline bool Quiet(const Op &o) {
    if (o.kind == OP_LOCAL) return true;
    if (!o.blocks.empty() || o.kind == OP_CALL || Flagged(o, 'E') || Flagged(o, 'M') || Flagged(o, 'O')) return false;
    for (size_t i = 0; i < o.args.size(); i++) if (DoesTo(o, i) & (WRITES | LONGER | SHORTER | EMPTIES)) return false;
    return true;
}

// Whether it claims something that it does not test. So it may not run before what makes that true.
inline bool Claims(const Module &m, const Function &f, const Op &o) {
    // That what builds a T[n] gets n elements.
    if (Flagged(o, 'T') || (o.kind == OP_BUILD_INIT && m.types[f.storage[get<StorageRef>(o.args[0]).id].type].kind == T_FIXED)) return true;
    return any_of(o.args.begin(), o.args.end(), [](auto &a) {
        auto p = get_if<Place>(&a);
        return p && any_of(p->steps.begin(), p->steps.end(), [](auto &s) { return s.kind == S_INDEX; });
    });
}

// Whether an integer type has all numbers of another.
inline bool HasAllOf(const Type &wide, const Type &narrow) {
    return wide.sign == narrow.sign ? wide.bits >= narrow.bits : wide.sign && wide.bits > narrow.bits;
}

// Whether an operation can end the program with a message. Then it says where it is. A call and
// what adds to an array can also find that there is no more room, which is not asked here.
inline bool CanAbort(const Module &m, const Function &f, const Op &o) {
    if (Flagged(o, 'A')) return true;
    if (!Flagged(o, 'I') && !Flagged(o, 'V')) return false;
    auto v = get_if<Val>(&o.args[0]);
    if (!v) return false;
    auto &t = m.types[v->Immediate() ? v->type : f.values[v->id].type];
    if (t.kind != T_INT) return false;
    return Flagged(o, 'I') ? t.sign : m.types[o.type].kind == T_INT && !HasAllOf(m.types[o.type], t);
}

}  // namespace goose::hir
