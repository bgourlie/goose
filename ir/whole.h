// Goose IR — C of a whole program from its module alone, which can come from text. Nothing of the
// compiler is asked: names, types and how functions are called follow from the module (plan.h).
//
// Each function gives a text of its own and a list of what it needs besides: types, literal
// texts, positions. What these are called depends on what they are, and not on which function
// needs them first. So functions can be printed in any order, or at once.
#pragma once
#include "c.h"

namespace goose::hir {

// What a function needs that stands outside of it.
struct Needs {
    set<TypeId> types;
    set<string> texts;
    set<int> files;
    set<Pos> places;            // Of calls that say where they are.
    set<int> channels;          // The functions that a `return … from` brings something to here.
    set<int> globals, externals;    // Those that it names, and the functions in C that it calls.
    bool leaves = false;        // Whether it asks gs_rf.

    void Add(const Needs &n) {
        types.insert(n.types.begin(), n.types.end());
        texts.insert(n.texts.begin(), n.texts.end());
        files.insert(n.files.begin(), n.files.end());
        places.insert(n.places.begin(), n.places.end());
        channels.insert(n.channels.begin(), n.channels.end());
        globals.insert(n.globals.begin(), n.globals.end());
        externals.insert(n.externals.begin(), n.externals.end());
        leaves |= n.leaves;
    }
};

// ---- Names -------------------------------------------------------------------
//
// A function's ends with _fn and its number (gs_f32 is a type of the runtime), a global's with _gl and its number, and a variable's
// with _g and perhaps one, or is t and one, so that they are no words of C, none of the runtime's, and never the same. What C knows of has the
// name that it has there.

inline string Clean(string_view s) {
    string r;
    for (auto c : s) r += isalnum((uint8_t)c) ? c : '_';
    return r;
}
inline string NameOf(const Module &m, int function) {
    auto &f = m.functions[function];
    return f.external ? f.symbol : cat(Clean(f.name), "_fn", function);
}
// Whether one of the program could be called this.
inline bool OurName(string_view s) {
    if (s == "main" || s == "goose_init" || s == "goose_exit") return true;
    if (s.ends_with("_stk")) s.remove_suffix(4);
    auto digits = s.size();
    while (digits && isdigit((uint8_t)s[digits - 1])) digits--;
    auto stem = s.substr(0, digits);
    return stem.ends_with("_g") || (digits < s.size() && (stem == "t" || stem.ends_with("_fn") || stem.ends_with("_gl")));
}
inline string GlobalName(const Module &m, int global) {
    auto &name = m.globals[global].name;
    return cat(Clean(name.starts_with("::") ? name.substr(2) : name), "_gl", global);
}
inline string NameOf(const string &text) {
    uint64_t h = 14695981039346656037ull;
    for (auto c : text) h = (h ^ (uint8_t)c) * 1099511628211ull;
    char buf[32];
    snprintf(buf, sizeof buf, "gs_str_%016llx", (unsigned long long)h);
    return buf;
}

struct CTypes {
    const Module &m;
    set<TypeId> &needs;

    // What it is called in the name of another.
    string Short(TypeId id) const {
        auto &t = m.types[id];
        switch (t.kind) {
            case T_BOOL:  return "bool";
            case T_INT:   return Suffix(t);
            case T_REF:   return "ref_" + Short(t.sub);
            case T_SLICE: return "sl_" + Short(t.sub);
            case T_FIXED: return cat("a", t.count, "_", Short(t.sub));
            case T_GROW:  return "g_" + Short(t.sub);
        }
        return "";
    }
    string Name(TypeId id) {
        auto &t = m.types[id];
        if (t.kind == T_BOOL) return "uint8_t";
        if (t.kind == T_INT) return IntType(t);
        if (t.kind == T_GROW) return "gs_rhdr";
        if (t.kind == T_REF && m.types[t.sub].kind == T_GROW) return "gs_rref";
        needs.insert(id);
        return Short(id);
    }
    // As a part of something, which is packed: with the alignment of an `int64_t`, and not of a gs_i64, since
    // clang 18 can lose what is behind the eighth byte of a parameter otherwise.
    string Part(TypeId id) {
        auto &t = m.types[id];
        if (t.kind == T_INT) return cat(t.sign ? "int" : "uint", (int)t.bits, "_t");
        if (t.kind == T_REF && m.types[t.sub].kind != T_GROW) return Name(t.sub) + " *";
        return Name(id);
    }
    // What is in it comes first.
    void Declare(string &out, set<TypeId> &done, TypeId id) {
        auto &t = m.types[id];
        if (t.kind == T_BOOL || t.kind == T_INT || !done.insert(id).second) return;
        Declare(out, done, t.sub);
        if (t.kind == T_GROW || (t.kind == T_REF && m.types[t.sub].kind == T_GROW)) return;
        auto name = Name(id);
        if (t.kind == T_REF) Append(out, "typedef ", Name(t.sub), " *", name, " GS_ALIGN1;\n");
        else if (t.kind == T_SLICE) Append(out, "typedef struct { ", Name(t.sub), " *data; int64_t len; } ", name, ";\n");
        else Append(out, "typedef struct { ", Part(t.sub), " e[", max<int64_t>(1, t.count), "]; } ", name, ";\n");
    }
};

// ---- What is around a function -------------------------------------------------

// Where its text goes.
struct Lines {
    string text;
    int depth = 1;
    vector<string> atexits;
};

struct Whole : Lines, Around {
    const Module &m;
    const Plan &plan;
    int index;
    const Function &f;
    Needs needs;
    CTypes types;
    vector<string> params, with;

    Whole(const Module &_m, const Plan &_plan, int _index)
        : Around(Lines::text, depth, atexits, false), m(_m), plan(_plan), index(_index), f(_m.functions[_index]), types { _m, needs.types } {
        for (auto v : f.params) params.push_back(Local(f.values[v].name));
        for (auto s : f.with) with.push_back(Local(f.storage[s].name));
    }

    template<typename... Ts> void L(const Ts &...args) {
        Lines::text.append((size_t)depth * 4, ' ');
        Append(Lines::text, args..., "\n");
    }

    string Refuses(int stacks) override { return stacks == plan.of[index].stacks ? "" : "internal error: it needs another number of data stacks than planned"; }
    string RefusesCall(int) override { return ""; }
    string RefusesType(TypeId) override { return ""; }

    // ---- Names ----

    int temps = 0, labels = 0;
    unordered_map<string, int> locals;
    string Fresh() override { return cat("t", temps++); }
    string Label() override { return cat("L", labels++); }
    string Local(const string &name) override {
        auto x = Clean(name) + "_g";
        auto n = locals[x]++;
        return n ? cat(x, n + 1) : x;
    }
    string Param(int nth) override { return params[nth]; }
    Handed With(int nth) override { return { with[nth], with[nth] + "_stk" }; }
    string Stack(int num) override { return cat("GS(gs_sp + ", num, ")"); }
    // Nothing is stored in a constant, so what leads there need not say that it is one.
    Handed Global(int global) override {
        needs.globals.insert(global);
        auto x = GlobalName(m, global);
        if (m.globals[global].constant) return { cat("(*(", Type(m.globals[global].type), " *)&", x, ")"), "" };
        return { x, cat("(&", x, "_stk)") };
    }

    // ---- What stands outside of functions ----

    string Type(TypeId t) override { return types.Name(t); }
    string Bytes(const string &text) override {
        needs.texts.insert(text);
        return cat("((uint8_t *)", NameOf(text), ")");
    }
    bool AtCaller(int pos) const { return plan.of[index].placed && m.files[m.positions[pos].file].library; }
    string Where(int pos) override {
        if (pos < 0) return "\"\", 0";       // Of what never fails.
        if (AtCaller(pos)) return "gs_at->file, gs_at->line";
        auto &p = m.positions[pos];
        needs.files.insert(p.file);
        return cat("gs_file", p.file, ", ", p.line);
    }
    string Place(int pos) {
        if (AtCaller(pos)) return "gs_at";
        auto &p = m.positions[pos];
        needs.files.insert(p.file);
        needs.places.insert(p);
        return cat("&gs_loc", p.file, "_", p.line);
    }

    // ---- Functions ----

    int Own(int function) override { return plan.of[function].own; }
    bool Lent(int param) override { return plan.of[index].keeps[param]; }
    bool Keeps(int function, int param) override { return plan.of[function].keeps[param]; }
    vector<Takes> Order(int function) override {
        vector<Takes> all;
        for (size_t i = 0; i < m.functions[function].params.size(); i++) all.push_back({ false, (int)i });
        for (size_t i = 0; i < m.functions[function].with.size(); i++) all.push_back({ true, (int)i });
        return all;
    }
    void Push(vector<string> &args, TypeId, const string &x) override { args.push_back(x); }

    static string Joined(const vector<string> &all) {
        string s;
        for (auto &x : all) Append(s, s.empty() ? "" : ", ", x);
        return s;
    }
    void Invoke(int function, vector<string> &args, int free, int pos, string &own, bool check) override {
        auto &of = plan.of[function];
        if (m.functions[function].external) needs.externals.insert(function);
        if (of.all) args.push_back(free ? cat("gs_sp + ", free) : "gs_sp");
        if (of.placed) args.push_back(Place(pos));
        L(of.own < 0 ? "" : own + " = ", NameOf(m, function), "(", Joined(args), ");");
        if (check) Check(function);
    }
    // In this order: parameters, what it is handed, where results go, the first data stack, and where it was called.
    string Signature() {
        vector<string> all;
        for (size_t i = 0; i < params.size(); i++) {
            auto t = f.values[f.params[i]].type;
            all.push_back(cat(Type(t), ByPointer(m, t) ? " *__restrict " : " ", params[i]));
        }
        for (size_t i = 0; i < with.size(); i++) {
            auto &s = f.storage[f.with[i]];
            all.push_back(cat(Type(s.type), s.kind == L_OWNED ? " " : " *", with[i]));
            if (m.types[s.type].kind == T_GROW) all.push_back(cat("gs_stack *", With((int)i).stack));
        }
        auto own = plan.of[index].own;
        for (size_t i = 0; i < f.results.size(); i++) {
            if (m.types[f.results[i]].kind == T_GROW) { all.push_back(cat("gs_stack *gs_dst", i)); all.push_back(cat("gs_i64 *gs_rl", i)); }
            else if ((int)i != own) all.push_back(cat(Type(f.results[i]), " *gs_r", i));
        }
        if (plan.of[index].all) all.push_back("int64_t gs_sp");
        if (plan.of[index].placed) all.push_back("const gs_loc *gs_at");
        return cat("static ", own < 0 ? "void" : Type(f.results[own]), " ", NameOf(m, index), "(", all.empty() ? "void" : Joined(all), ")");
    }

    // ---- A `return … from` ----
    //
    // The number of the function that it goes to is in gs_rf until that is reached. (0: there is none.)

    Goal To(int function) override {
        auto reached = any_of(plan.from.begin(), plan.from.end(), [&](auto &from) { return from.to.count(function) > 0; });
        Goal to { reached ? function + 1 : -1, {} };
        for (auto r : m.functions[function].results) to.grows.push_back(m.types[r].kind == T_GROW);
        return to;
    }
    vector<Goal> Leaving(int function) override {
        vector<Goal> all;
        for (auto to : plan.from[function].to) all.push_back(To(to));
        return all;
    }
    void Declare(const Goal &to) override { needs.channels.insert(to.id - 1); }
    void Leave(int id) override {
        needs.leaves = true;
        if (id >= 0) L("gs_rf = ", id, ";");
        for (auto &s : atexits) L(s);
        // Nobody looks at what it gives.
        auto own = plan.of[index].own;
        auto none = own < 0 ? "" : Fresh();
        if (own >= 0) L(Type(f.results[own]), " ", none, " = { 0 };");
        L("return", own < 0 ? "" : " ", none, ";");
    }
    void Check(int function) override {
        auto &to = plan.from[function].to;
        if (to.empty()) return;
        needs.leaves = true;
        L("if (gs_rf) {");
        depth++;
        if (to.count(index)) {
            auto id = index + 1;
            Declare({ id, {} });
            L("if (gs_rf == ", id, ") {");
            depth++;
            L("gs_rf = 0;");
            for (size_t i = 0; i < f.results.size(); i++)
                if ((int)i != plan.of[index].own) L(m.types[f.results[i]].kind == T_GROW ? "*gs_rl" : "*gs_r", i, " = gs_lret_", id, "_", i, ";");
            for (auto &s : atexits) L(s);
            L("return", plan.of[index].own < 0 ? "" : cat(" gs_lret_", id, "_", plan.of[index].own), ";");
            depth--;
            L("}");
        }
        // With only this function to go to, there is nothing else that it can be.
        if (to.size() > to.count(index)) Leave(-1);
        depth--;
        L("}");
    }
};

// ---- A program -----------------------------------------------------------------

// Of a function, what the rest has to know.
struct Piece { string signature, text; Needs needs; };

// What the module does not say, or what C cannot be made of yet, or "". `host`: a program in C starts this one.
inline string NotWhole(const Module &m, bool host) {
    if (auto lacks = m.Lacks(); !lacks.empty()) return lacks;
    for (size_t i = 0; i < m.types.size(); i++) if (m.RoomOf((TypeId)i).size > (int64_t)1 << 48) return "a type has more than 2^48 bytes";
    auto exports = false;
    for (auto &f : m.functions) {
        exports |= !f.external && !f.symbol.empty();
        if (OurName(f.symbol)) return cat("C has something called ", f.symbol, ", which is a name of the program's own");
    }
    return host ? exports ? "" : "there is nothing that C can call" : m.FindFunction("main") < 0 ? "there is no main" : "";
}
inline int Checks(const Block &b) {
    auto n = 0;
    for (auto &o : b.ops) {
        n += o.kind == OP_CHECK_BOUNDS || o.kind == OP_CHECK_SLICE;
        for (auto &inner : o.blocks) n += Checks(inner);
    }
    return n;
}

// What is in a constant, as C begins a variable with it.
inline void Data(string &out, const Module &m, TypeId t, const uint64_t *&next) {
    auto &type = m.types[t];
    if (type.kind != T_FIXED) {
        out += type.kind == T_INT && type.bits == 64 && !type.sign ? cat(*next, "ULL") : IntText((int64_t)*next);
        next++;
        return;
    }
    out += "{ { ";
    for (int64_t i = 0; i < type.count; i++) {
        if (i) out += i % 16 ? ", " : ",\n    ";
        Data(out, m, type.sub, next);
    }
    if (!type.count) out += "0";
    out += " } }";
}

// How C calls what it can call. `declared`: in the header.
struct Entries {
    const Module &m;
    const Plan &plan;
    CTypes &types;
    bool host;
    string header, code;

    static constexpr const char *ALREADY = "was called by C that Goose code called, before it returned; only a C host may call an export, between its calls into Goose";

    // `call` runs a function that takes nothing.
    string Call(int function) const { return function < 0 ? "" : cat("    ", NameOf(m, function), "(", plan.of[function].all ? "0" : "", ");\n"); }

    void Print() {
        auto grow = 0;
        string begin;
        for (size_t i = 0; i < m.globals.size(); i++) {
            if (m.types[m.globals[i].type].kind != T_GROW) continue;
            auto x = GlobalName(m, (int)i);
            Append(begin, "    gs_stack_init(&", x, "_stk);\n    ", x, ".base = ", x, "_stk.top;\n    ", x, ".len = 0;\n");
            grow++;
        }
        vector<int> exports;
        for (auto i : m.Entries()) if (!m.functions[i].symbol.empty()) exports.push_back(i);
        auto states = host || !exports.empty();
        // 0 on a thread that has not begun the program, 1 while nothing of it runs, and 2 while something does.
        if (states) code += "\nstatic int gs_program_initialized;\nstatic GS_TLS int gs_entry_state;\n";
        Append(code, "\nstatic void gs_program_init(int argc, char **argv) {\n    gs_rt_init(argc, argv, ", plan.all, ", ", plan.all + grow, ", 0);\n");
        if (states) code += "    gs_program_initialized = 1;\n    gs_entry_state = 2;\n";
        Append(code, begin, Call(m.Start()), Call(m.FindFunction("main")), "}\n");
        if (host) {
            code += "\nvoid goose_init(int argc, char **argv) {\n    if (gs_program_initialized) return;\n    GS_SIMD_REQUIRE();\n    gs_program_init(argc, argv);\n    gs_entry_state = 1;\n}\n"
                    "\nvoid goose_exit(void) {\n    if (!gs_program_initialized) return;\n"
                    "    if (gs_entry_state != 1) gs_panic(\"goose_exit must be called by the C host, on the thread the program started on (goose_init's) and between its calls into Goose\");\n"
                    "    gs_entry_state = 0;\n    gs_rt_stop();\n    gs_aligned_free(gs_stks);\n    gs_stks = NULL;\n    gs_nstks = 0;\n    gs_program_initialized = 0;\n}\n";
        } else {
            code += "\nint main(int argc, char **argv) {\n    GS_SIMD_REQUIRE();\n    gs_raise_main_stack();\n    gs_program_init(argc, argv);\n    gs_rt_stats();\n    return 0;\n}\n";
        }
        header = "#pragma once\n#include <stdint.h>\n#if (defined(__GNUC__) || defined(__clang__)) && !defined(__TINYC__)\n#define GS_ALIGN1 __attribute__((aligned(1)))\n#else\n#define GS_ALIGN1\n#endif\n";
        for (auto sign : { "", "u" }) for (auto bits : { "16", "32", "64" }) Append(header, "typedef ", sign, "int", bits, "_t gs_", *sign ? "u" : "i", bits, " GS_ALIGN1;\n");
        header += "\n#ifdef __cplusplus\nextern \"C\" {\n#endif\nvoid goose_init(int argc, char **argv);\nvoid goose_exit(void);\n";
        if (!exports.empty())
            code += "\nstatic GS_NORETURN void gs_export_refused(const char *already) {\n    if (!gs_program_initialized) gs_panic(\"goose_init must be called before exported functions\");\n"
                    "    if (!gs_entry_state) gs_panic(\"exported functions must be called on the thread the program started on (goose_init's)\");\n    gs_panic(already);\n}\n";
        for (auto i : exports) {
            auto &f = m.functions[i];
            vector<string> takes, args;
            for (auto v : f.params) { args.push_back(cat("a", args.size())); takes.push_back(cat(types.Name(f.values[v].type), " ", args.back())); }
            if (plan.of[i].all) args.push_back("0");
            auto signature = cat(f.results.empty() ? "void" : types.Name(f.results[0]), " ", f.symbol, "(", takes.empty() ? "void" : Whole::Joined(takes), ")");
            Append(header, signature, ";\n");
            Append(code, "\n", signature, " {\n    if (gs_entry_state != 1) gs_export_refused(\"export fn ", f.name, " ", ALREADY, "\");\n    gs_entry_state = 2;\n    ",
                   f.results.empty() ? "" : cat(types.Name(f.results[0]), " r = "), NameOf(m, i), "(", Whole::Joined(args), ");\n    gs_entry_state = 1;\n", f.results.empty() ? "" : "    return r;\n", "}\n");
        }
        header += "#ifdef __cplusplus\n}\n#endif\n";
    }
};

// The C of a module of MIR. If it cannot be made, `why` says the reason. `header`: a program in C starts this one, and
// that is what it has to know.
inline string PrintC(const Module &m, const Runtime &runtime, string &why, string *header = nullptr) {
    if (why = NotWhole(m, header); !why.empty()) return "";
    Plan plan(m);
    if (why = plan.wrong; !why.empty()) return "";
    vector<Piece> pieces;
    for (size_t i = 0; i < m.functions.size(); i++) {
        auto &f = m.functions[i];
        if (f.external) continue;
        Whole env(m, plan, (int)i);
        ToC c(env, m, (int)i);
        why = c.Why();
        if (!why.empty()) { why = cat(f.name, ": ", why); return ""; }
        auto signature = env.Signature();
        auto decls = c.Body();
        string text;
        if (auto n = f.checkfree ? Checks(f.body) : 0) Append(text, "// checkfree, with ", n, n > 1 ? " checks" : " check", " of an index or a slice that nothing has removed yet\n");
        Append(text, signature, " {\n", decls, env.Lines::text, "}\n");
        pieces.push_back({ std::move(signature), std::move(text), std::move(env.needs) });
    }

    Needs all;
    for (auto &p : pieces) all.Add(p.needs);
    string channels;
    CTypes types { m, all.types };
    // Also one that nothing names has to get its contents.
    for (size_t g = 0; g < m.globals.size(); g++) if (!m.globals[g].constant) all.globals.insert((int)g);
    string globals;
    for (auto i : all.globals) {
        auto &g = m.globals[i];
        Append(globals, "static ", g.constant ? "const " : "", types.Name(g.type), " ", GlobalName(m, i));
        auto next = g.data.data();
        if (g.constant) { globals += " = "; Data(globals, m, g.type, next); }
        globals += ";\n";
        if (m.types[g.type].kind == T_GROW) Append(globals, "static gs_stack ", GlobalName(m, i), "_stk;\n");
    }
    for (auto i : all.externals) {
        auto &f = m.functions[i];
        // Of what the runtime has, it says so itself. Its names begin like this.
        if (f.symbol.starts_with("gs_") && runtime.after.find(cat(" ", f.symbol, "(")) != string::npos) continue;
        vector<string> takes;
        for (auto v : f.params) takes.push_back(types.Name(f.values[v].type));
        Append(globals, f.pure && !f.results.empty() ? "GS_PURE " : "", f.results.empty() ? "void" : types.Name(f.results[0]), " ", f.symbol, "(", takes.empty() ? "void" : Whole::Joined(takes), ");\n");
    }
    for (auto to : all.channels) {
        auto &f = m.functions[to];
        for (size_t i = 0; i < f.results.size(); i++) {
            auto grows = m.types[f.results[i]].kind == T_GROW;
            Append(channels, "static GS_TLS ", grows ? "int64_t" : types.Name(f.results[i]), " gs_lret_", to + 1, "_", i, ";\n");
            if (grows) Append(channels, "static GS_TLS gs_stack *gs_fdst_", to + 1, "_", i, ";\nstatic GS_TLS uint8_t *gs_fval_", to + 1, "_", i, ";\n");
        }
    }
    string out = cat("/* Written by goose-ir. */\n", m.debug ? "#define GS_DEBUG 1\n" : "", runtime.before);
    // The runtime wants these. Everything in memory is packed.
    out += "#pragma pack(push, 1)\ntypedef struct { uint8_t *base; int64_t len; } gs_rhdr;\ntypedef struct { gs_rhdr *hdr; gs_stack *stk; } gs_rref;\n"
           "typedef struct { uint8_t *data; int64_t len; } sl_u8;\n";
    set<TypeId> declared;
    for (size_t i = 0; i < m.types.size(); i++)
        if (auto &t = m.types[i]; t.kind == T_SLICE && m.types[t.sub].kind == T_INT && m.types[t.sub].bits == 8 && !m.types[t.sub].sign) declared.insert((TypeId)i);
    // In the order of their names, since a module that was read back can have its types in another one.
    map<string, TypeId> named;
    for (auto t : all.types) named[types.Short(t)] = t;
    for (auto &[_, t] : named) types.Declare(out, declared, t);
    out += "#pragma pack(pop)\n\n";
    out += runtime.after;
    // The top of a stack is where the array ends that a call has built there.
    out += "\n#ifdef GS_CHECK_TOPS\n#define GS_TOP_AT(stack, end) do { if ((stack)->top != (end)) gs_panic(\"the top of a data stack is not where an array ends\"); } while (0)\n"
           "#else\n#define GS_TOP_AT(stack, end) ((void)(end))\n#endif\n\n";
    for (auto i : all.files) {
        Append(out, "static const char gs_file", i, "[] = ", StringText(m.files[i].name), ";\n");
    }
    for (auto &p : all.places) Append(out, "static const gs_loc gs_loc", p.file, "_", p.line, " = { gs_file", p.file, ", ", p.line, " };\n");
    map<string, string> texts;
    for (auto &s : all.texts) {
        if (!texts.try_emplace(NameOf(s), s).second) { why = "two texts have the same name"; return ""; }
        Append(out, "static const uint8_t ", NameOf(s), "[", max<size_t>(1, s.size()), "] = ", StringText(s), ";\n");
    }
    if (all.leaves) out += "static GS_TLS int32_t gs_rf;\n";
    Append(out, globals, channels, "\n");
    for (auto &p : pieces) Append(out, p.signature, ";\n");
    for (auto &p : pieces) Append(out, "\n", p.text);
    Entries entries { m, plan, types, header != nullptr, "", "" };
    entries.Print();
    out += entries.code;
    if (header) *header = std::move(entries.header);
    return out;
}

}  // namespace goose::hir
