// Goose IR — which globals a function has to do with. Of what it names itself, or what it calls names, it has
// storage that says so (L_GLOBAL). What it only gets to by way of references is in Function::reaches, once all of the
// program is there.
#pragma once
#include "leads.h"

namespace goose::hir {

// Gives each function storage for the globals that what it calls names.
inline void Close(Module &m) {
    if (m.globals.empty()) return;
    vector<set<int>> calls(m.functions.size()), uses(m.functions.size());
    for (size_t i = 0; i < m.functions.size(); i++) {
        auto Look = [&](auto &self, const Block &b) -> void {
            for (auto &o : b.ops) {
                if (o.kind == OP_CALL && InRange(m.functions, o.callee)) calls[i].insert(o.callee);
                for (auto &inner : o.blocks) self(self, inner);
            }
        };
        Look(Look, m.functions[i].body);
        for (auto &s : m.functions[i].storage) if (s.kind == L_GLOBAL) uses[i].insert(s.global);
    }
    for (auto again = true; again;) {
        again = false;
        for (auto i = uses.size(); i-- > 0;)
            for (auto to : calls[i]) {
                if (to == (int)i) continue;
                auto before = uses[i].size();
                uses[i].insert(uses[to].begin(), uses[to].end());
                again |= uses[i].size() > before;
            }
    }
    for (size_t i = 0; i < uses.size(); i++) {
        auto &f = m.functions[i];
        for (auto &s : f.storage) if (s.kind == L_GLOBAL) uses[i].erase(s.global);
        for (auto g : uses[i]) f.storage.push_back(m.StorageOf(g));
    }
}

// Which globals each function gets to by way of references alone, or nothing if a part of the program is not here.
inline vector<vector<int>> Reached(const Module &m) {
    if (m.globals.empty() || !m.Lacks().empty()) return {};
    auto all = Hosted(m);
    vector<Problem> none;
    LeadsTo leads { all, none };
    leads.Find();
    auto reaches = leads.Reaches();
    reaches.pop_back();
    return reaches;
}

// Says of each function of a whole program what it has to do with globals, after its own say what they name. If something
// is wrong with the module, whoever takes it finds that.
inline void Complete(Module &m) {
    Close(m);
    if (m.globals.empty() || !Verify(m, false).empty()) return;
    auto all = Reached(m);
    for (size_t i = 0; i < all.size(); i++) m.functions[i].reaches = std::move(all[i]);
}

// What is wrong with what the functions of a whole program say they reach.
inline vector<Problem> CheckReaches(const Module &m) {
    vector<Problem> wrong;
    auto all = Reached(m);
    for (size_t i = 0; i < all.size(); i++) {
        auto &f = m.functions[i];
        for (auto g : all[i])
            if (!binary_search(f.reaches.begin(), f.reaches.end(), g)) {
                auto &p = wrong.emplace_back();
                p.function = f.name;
                p.pos = f.pos;
                p.message = cat("it does not say that it reaches @", m.globals[g].name);
            }
    }
    return wrong;
}

}  // namespace goose::hir
