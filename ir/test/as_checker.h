// The analysis of assigned.h as the type checker does it, for goose-ir-past: what
// the checker finds is what this finds, or one of them is wrong. It leaves out two
// things that happen when the program runs:
//
// * To the checker, a defer does nothing where it runs. Its block is only looked at
//   where it is written.
// * To the checker, a call back into a function that it is still going through does
//   nothing. Instead, it goes through the function again, which then begins with
//   what it left before.
//
// The checker can still find more or less about some variables, which this names:
//
// * More, if such a call never returns. The checker only knows that the second time,
//   and what it found before in the code after the call stays. HIR does not have that
//   code.
// * Less, if such a function assigns a `let`. That is an error, and what follows it is
//   not reliable: as the function begins with the `let` assigned the second time, the
//   checker takes it for assigned where its callers begin as well.
#pragma once

namespace goose::hir {

struct AsChecker : Assignments {
    using Assignments::Assignments;
    set<pair<int, int>> back;           // The calls back into a function: where they are.
    set<int> heads, inside, done;       // Those functions, and which ones the checker is in, or was.

    void Find(int from, const Block &b) {
        for (auto &o : b.ops) {
            for (auto &inner : o.blocks) Find(from, inner);
            if (o.kind != OP_CALL) continue;
            if (inside.count(o.callee)) {
                back.insert({ from, o.id });
                heads.insert(o.callee);
            } else {
                Enter(o.callee);
            }
        }
    }
    void Enter(int into) {
        if (into < 0 || !done.insert(into).second) return;
        inside.insert(into);
        Find(into, m.functions[into].body);
        inside.erase(into);
    }

    void Does(const Op &o) override {
        if (o.kind != OP_DEFER) return Assignments::Does(o);
        auto before = at;
        Walk(o.blocks[0]);
        at = before;
    }
    void Call(const Op &o) override {
        if (!back.count({ fn, o.id })) Assignments::Call(o);
    }
    uint8_t Again(const Var &v, uint8_t has) const override {
        if (!heads.count(v.first)) return 0;
        auto left = exits[v.first].find(v.first);
        auto &with = m.functions[v.first].with;
        if (left == exits[v.first].end() || !left->second.reached) return 0;
        return Then(left->second.has[find(with.begin(), with.end(), v.second) - with.begin()], has);
    }
    vector<Problem> Check(string &unclear) {
        Enter(m.FindFunction("main"));
        for (size_t i = 0; i < m.functions.size(); i++) if (m.functions[i].exported) Enter((int)i);
        auto found = Assignments::Check(unclear);
        string more, less;
        for (auto h : heads) {
            auto left = exits[h].find(h);
            auto returns = left != exits[h].end() && left->second.reached;
            auto &g = m.functions[h];
            for (size_t i = 0; i < g.with.size(); i++) {
                auto &s = g.storage[g.with[i]];
                auto name = " " + s.name.substr(0, s.name.find('#'));
                if (!returns) more += name;
                else if (s.once && left->second.has[i] & A_YES) less += name;
            }
        }
        if (!more.empty() || !less.empty()) unclear = cat("the checker may find more about:", more, ", less about:", less);
        return found;
    }
};

}  // namespace goose::hir
