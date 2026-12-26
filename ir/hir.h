// Goose IR — HIR, the form a program takes right after type checking. This file
// is its data structures and the few facts every user of them needs: what each
// operation looks like, and which type it gives. What the operations mean is in
// ir/README.md, and why they are as they are in docs/design/ir.md.
//
// Nothing here knows the compiler: HIR stands alone, and never points into the
// syntax tree. A module is made of values and indices, so copying one copies
// the program, and two versions of it can be run and compared.
#pragma once

#include <climits>
#include <variant>

namespace goose::hir {

// ---- Types ------------------------------------------------------------------

// An index into Module::types, which holds each type once: equal types have
// equal indices.
using TypeId = int;
constexpr TypeId NOTYPE = -1;

// What reads, prints or walks a module calls itself for the blocks in a block. So
// they and types may be nested this deep, and the verifier refuses more.
constexpr int MAXDEPTH = 1000;

enum TypeKind : uint8_t {
    T_BOOL,
    T_INT,
    T_FIXED,    // T[4]: a value, copied whole.
    T_GROW,     // T[>..]: only ever storage, or a destination.
    T_SLICE,    // T[:]
    T_REF,      // T&
};

struct Type {
    TypeKind kind = T_BOOL;
    bool sign = false;          // T_INT.
    uint8_t bits = 0;           // T_INT: 8, 16, 32 or 64.
    TypeId sub = NOTYPE;        // The element or pointee.
    int64_t count = 0;          // T_FIXED.
    auto operator<=>(const Type &) const = default;
};

// ---- Operands ---------------------------------------------------------------

// A value: one that an operation, parameter or binder of the function gives
// (an index into Function::values), or an immediate of the type given.
struct Val {
    int id = -1;
    TypeId type = NOTYPE;       // Immediates only.
    uint64_t bits = 0;          // The same, as Module::Immediate gives them.
    bool Immediate() const { return id < 0; }
    bool operator==(const Val &) const = default;
};

// One step of a place. An index carries the length it was checked against,
// which is a claim that the interpreter verifies and not a check.
enum StepKind : uint8_t { S_DEREF, S_INDEX };
struct Step {
    StepKind kind = S_DEREF;
    Val index, limit;           // S_INDEX.
    bool operator==(const Step &) const = default;
};

// Where something is: storage, or what a reference or slice value leads to,
// and the steps from there. From a value there is at least one; a value alone
// is a Val.
struct Place {
    bool onvalue = false;       // base is a value; else storage.
    int base = -1;
    vector<Step> steps;
    bool operator==(const Place &) const = default;
};

struct StorageRef { int id = -1; bool operator==(const StorageRef &) const = default; };
struct SinkRef { int id = -1; bool operator==(const SinkRef &) const = default; };
struct Text { string s; bool operator==(const Text &) const = default; };
using Operand = variant<Val, Place, StorageRef, SinkRef, Text>;

// ---- Operations -------------------------------------------------------------

// Every operation: its kind, its name in the text form, its operands, its
// results, its flags, what it does to storage and where references go.
//
// Operands, a letter each:
//   v  a value or immediate          @  storage, whole
//   p  a place                       $  a sink
//   a  a place or a slice value      t  text
//   s  text, or a slice of bytes
//   x  a value, a place or text      T  a type (Op::type, before the others)
//   N  a number (Op::num): of a result, or of a data stack
// Results: 0 none, 1 one, ? none or one, * as many as a callee or nothing.
// Flags: R has a region which is written to through a sink, S has a syntax of
// its own in the text form, E ends its block, H is only in HIR, M only in MIR.
// A can end the program with a message, I can if its integers are signed, V if
// the new type lacks some of the numbers. T claims something that it does not
// test, so it may not run before what makes that true. O writes to the output.
//
// What it does, some letters for each operand but N and T, with a blank between
// them. They are about the storage that a place ends in, that a slice or reference
// leads into, or that a sink builds. does.h is what answers.
//   .  nothing                       r  what is in it is read
//   n  how long it is, is read       R  both, and that of all that leads on from there
//   w  what is in it changes         0  it has no contents any more
//   +  it may get longer, at its end -  it may get shorter, if only for a while
// Only what writes all of it and needs nothing of it has w alone.
//
// Where references go, from and to with a > between them. From: 1 the value that
// the operand of this number is, &0 the place that it is, *0 what is in that,
// [0 its elements, *[0 what is in those, t text. To: % the result, or the first
// that a round of a loop is entered with, or the place or sink of this number.
// What a region, a call, a `return`, a `keep result`, a `produce` and a `break` bring
// somewhere is not said here, but by who follows them.
#define GOOSE_HIR_OPS(X) \
    /* Storage and memory. */ \
    X(LOCAL,         "local",          "@",     '0', "S",    "0",        "") \
    X(TAKE,          "take",           "N@",    '0', "M",    "0",        "") \
    X(TAKE_RESULT,   "take result",    "N@",    '0', "M",    "0",        "") \
    X(GIVE,          "give",           "@",     '0', "M",    "0",        "") \
    X(KEEP_RESULT,   "keep result",    "N@",    '0', "M",    "rn0",      "") \
    X(LOAD,          "load",           "p",     '1', "",     "r",        "*0>%") \
    X(STORE,         "store",          "pv",    '0', "",     "w .",      "1>0") \
    X(STORE_INIT,    "store init",     "pv",    '0', "",     "w .",      "1>0") \
    X(REF,           "ref",            "p",     '1', "",     ".",        "&0>%") \
    X(LEN,           "len",            "a",     '1', "",     "n",        "") \
    X(SLICE,         "slice",          "avvv",  '1', "T",    "n . . .",  "[0>%") \
    X(TEXT,          "text",           "t",     '1', "",     ".",        "t>%") \
    /* Integers and booleans. */ \
    X(ADD,           "add",            "vv",    '1', "I",    ". .",      "") \
    X(SUB,           "sub",            "vv",    '1', "I",    ". .",      "") \
    X(MUL,           "mul",            "vv",    '1', "I",    ". .",      "") \
    X(DIV,           "div",            "vv",    '1', "IT",   ". .",      "") \
    X(MOD,           "mod",            "vv",    '1', "T",    ". .",      "") \
    X(AND,           "and",            "vv",    '1', "",     ". .",      "") \
    X(OR,            "or",             "vv",    '1', "",     ". .",      "") \
    X(XOR,           "xor",            "vv",    '1', "",     ". .",      "") \
    X(SHL,           "shl",            "vv",    '1', "",     ". .",      "") \
    X(SHR,           "shr",            "vv",    '1', "",     ". .",      "") \
    X(NEG,           "neg",            "v",     '1', "I",    ".",        "") \
    X(INV,           "inv",            "v",     '1', "",     ".",        "") \
    X(NOT,           "not",            "v",     '1', "",     ".",        "") \
    X(EQ,            "eq",             "vv",    '1', "",     ". .",      "") \
    X(NE,            "ne",             "vv",    '1', "",     ". .",      "") \
    X(LT,            "lt",             "vv",    '1', "",     ". .",      "") \
    X(LE,            "le",             "vv",    '1', "",     ". .",      "") \
    X(GT,            "gt",             "vv",    '1', "",     ". .",      "") \
    X(GE,            "ge",             "vv",    '1', "",     ". .",      "") \
    X(CONV,          "conv",           "Tv",    '1', "V",    ".",        "") \
    X(WRAP,          "wrap",           "Tv",    '1', "",     ".",        "") \
    /* Checks: each aborts, or does nothing. */ \
    X(CHECK_BOUNDS,  "check.bounds",   "vv",    '0', "AT",   ". .",      "") \
    X(CHECK_SLICE,   "check.slice",    "vvv",   '0', "AT",   ". . .",    "") \
    X(CHECK_DIVISOR, "check.divisor",  "v",     '0', "A",    ".",        "") \
    X(CHECK_POP,     "check.pop",      "v",     '0', "AT",   ".",        "") \
    X(CHECK_POP_N,   "check.pop_n",    "vv",    '0', "AT",   ". .",      "") \
    X(CHECK_RESIZE,  "check.resize",   "v",     '0', "A",    ".",        "") \
    X(CHECK_SHRINK,  "check.shrink",   "vv",    '0', "AT",   ". .",      "") \
    X(CHECK_ASSERT,  "check.assert",   "v",     '0', "A",    ".",        "") \
    /* Arrays that grow. */ \
    X(PUSH,          "push",           "pv",    '?', "",     "+ .",      "1>0 &0>%") \
    X(POP,           "pop",            "p",     '?', "T",    "r-",       "*0>%") \
    X(TRUNCATE,      "truncate",       "pv",    '0', "T",    "- .",      "") \
    /* Building what is too large, or too long, to be a value. */ \
    X(BUILD_INIT,    "build init",     "@",     '0', "R",    "w+",       "") \
    X(BUILD_ASSIGN,  "build assign",   "p",     '0', "R",    "w+-",      "") \
    X(BUILD_APPEND,  "build append",   "p",     '0', "R",    "+",        "") \
    X(BUILD_RESULT,  "build result",   "N",     '0', "R",    "",         "") \
    X(WRITE,         "write",          "$v",    '0', "",     "+ .",      "1>0") \
    X(COPY,          "copy",           "$a",    '0', "",     "+ rn",     "*[1>0") \
    X(MOVE,          "move",           "$p",    '0', "H",    "+ rn",     "*[1>0") \
    X(DROP,          "drop",           "$",     '0', "M",    "-",        "") \
    X(ASIDE,         "aside",          "N",     '0', "M",    "",         "") \
    X(PRINT,         "print",          "",      '0', "RO",   "",         "") \
    X(RENDER,        "render",         "$x",    '0', "",     "+ R",      "") \
    /* Control. */ \
    X(CALL,          "call",           "",      '*', "S",    "",         "") \
    X(IF,            "if",             "v",     '?', "S",    ".",        "") \
    X(SCOPE,         "scope",          "",      '0', "S",    "",         "") \
    X(BLOCK,         "block",          "",      '?', "S",    "",         "") \
    X(LOOP,          "loop",           "",      '?', "S",    "",         "") \
    X(FOR,           "for",            "a",     '0', "S",    "rn",       "*[0>%") \
    X(FOR_REF,       "for ref",        "a",     '0', "S",    "n",        "[0>%") \
    X(COUNT,         "count",          "vv",    '0', "S",    ". .",      "") \
    X(DEFER,         "defer",          "",      '0', "SH",   "",         "") \
    X(PRODUCE,       "produce",        "",      '0', "SE",   "",         "") \
    X(BREAK,         "break",          "",      '0', "SE",   "",         "") \
    X(CONTINUE,      "continue",       "",      '0', "SE",   "",         "") \
    X(RETURN,        "return",         "",      '0', "SE",   "",         "") \
    X(RETURN_FROM,   "return from",    "",      '0', "SE",   "",         "") \
    X(LEAVE,         "leave",          "",      '0', "ME",   "",         "") \
    X(ABORT,         "abort",          "s",     '0', "EA",   "r",        "") \
    X(EXIT,          "exit",           "v",     '0', "E",    ".",        "") \
    X(UNREACHABLE,   "unreachable",    "",      '0', "ET",   "",         "")

enum OpKind : uint8_t {
#define X(kind, name, args, results, flags, does, routes) OP_##kind,
    GOOSE_HIR_OPS(X)
#undef X
    OP_COUNT_
};

struct OpInfo {
    const char *name, *args;
    char results;
    const char *flags, *does, *routes;
    bool Has(char flag) const { return strchr(flags, flag) != nullptr; }
};

inline const OpInfo &Info(OpKind kind) {
    static const OpInfo infos[] = {
#define X(kind, name, args, results, flags, does, routes) { name, args, results, flags, does, routes },
        GOOSE_HIR_OPS(X)
#undef X
    };
    return infos[kind];
}

template<typename T, typename U> bool InRange(const T &table, U id) { return id >= 0 && (size_t)id < table.size(); }

struct Op;

// A list of operations, and the scope of the storage and defers in it. Its
// binders are the values it is entered with (a loop's element and index), and
// its sink what it builds.
struct Block {
    int id = -1;                // Unique in the function, never reused.
    vector<int> binders;        // Values.
    int sink = -1;
    vector<Op> ops;
};

struct Op {
    OpKind kind = OP_COUNT_;
    int id = -1;                // Unique in the function, never reused.
    int pos = -1;               // Module::positions.
    vector<int> results;        // Values.
    vector<Operand> args;       // A call's: values, then storage, then sinks.
    vector<Block> blocks;
    TypeId type = NOTYPE;       // conv and wrap: the type to convert to.
    int num = -1;               // build, take and keep result: which one, from 0. take, aside: the stack.
                                // print, in MIR: the stack that its text is on.
                                // call, in MIR: the first of the function's stacks that the callee may use.
    int label = -1;             // block and loops: its name, or -1. break, continue: its target.
    int callee = -1;            // call: Module::functions. return from: the function it leaves.
    // Of a copy: whether the program says that there is one. If not, it is of a temporary that something new was
    // built in, or, in MIR, it was a `move`.
    enum Why : uint8_t { ASKED, UNASKED, MOVED } why = ASKED;
};

// What is done when a call is left, or when a `return … from` that brings arrays leaves the
// function. nullptr: it does not say.
inline const Block *LeftBlock(const Op &o) {
    if (o.kind == OP_CALL && !o.blocks.empty()) return &o.blocks[0];
    return o.kind == OP_RETURN_FROM && o.blocks.size() == 2 ? &o.blocks[1] : nullptr;
}

inline bool Loops(const Op &o) { return o.kind == OP_LOOP || o.kind == OP_COUNT || o.kind == OP_FOR || o.kind == OP_FOR_REF; }

// ---- Functions and modules --------------------------------------------------

// One of the places that a reference or slice may lead to: text, some storage, or
// what lasts at least as long as that storage. Which storage, is said by its
// index, or by the class of the parameters that all lead into it. Several are
// those that it may be, and none at all say nothing. NOWHERE, alone, is for what
// holds references or slices, but has none in it. A global is one by its index in
// the module, also where the function does not name it.
struct Root {
    enum How : uint8_t { STATIC, IN, OUTLIVES, NOWHERE } how = STATIC;
    int storage = -1;           // Function::storage, or Module::globals, or
    int cls = 0;                // a class, from 1.
    int function = -1;          // Whose it is: Module::functions, or -1 for this function's.
    static constexpr int GLOBAL = -2;       // It is no function's.
    bool operator==(const Root &) const = default;
};
using Roots = vector<Root>;

// Whether a parameter that has these roots says what a class is: the one that is
// its only root.
inline bool NamesClass(const Roots &roots) { return roots.size() == 1 && roots[0].cls && roots[0].function == -1; }

// `roots`, `known`: only of a parameter. Known is what is so in every call, if the
// value leads into a class. EXACT: the caller has a root for it that is `in`, not
// only a bound. DISTINCT: that too, and another class with a DISTINCT parameter is
// other storage.
struct Value {
    string name;
    TypeId type = NOTYPE;
    Roots roots;
    enum Known : uint8_t { NOTHING, EXACT, DISTINCT } known = NOTHING;
};

// Where storage comes from. A nested function's captured variables and arrays
// passed by value are storage that the caller hands over; an owned one is the
// function's alone. A global is the program's, which no caller hands over: the entry
// has its name, type and roots from the module.
enum StorageKind : uint8_t { L_LOCAL, L_CAPTURED, L_OWNED, L_GLOBAL };

// `given`: only of an owned one. The roots of what is in it when the function
// begins, while `roots` are those of all that is ever in it.
//
// `once`: it is a `let` that was declared without a value. It gets one by name only
// once each time its `local` runs, also where it is captured. What is stored through
// a reference to it does not count.
struct Storage {
    string name;
    TypeId type = NOTYPE;
    StorageKind kind = L_LOCAL;
    Roots roots, given;
    bool once = false;
    int global = -1;            // Module::globals.
};

// What a region writes to: the elements of an array of the type given, or text.
struct Sink { string name; TypeId type = NOTYPE; };

// `declared`: only what is said here is in the module, and its body is not. Then
// `returnsfrom` is whether there is a `return from` in it or in what it calls, and
// `leaves` has the functions that those may leave, but for itself. -1 is for any that
// are not in the module.
//
// `exported`: what is not in the module may call it, too.
//
// `mir`: it has been lowered (lower.h).
//
// `cycle`: those that can call each other have the same number, from 1. 0 says nothing.
//
// Its storage has an entry for each global that it names, or that something it calls names.
// `reaches`: those that it, or something it calls, only gets to through references. uses.h
// works both out.
//
// `starts`: it is what the program does before main, and gives each global its contents.
//
// `external`: it is C, or like it, and so `declared`. `pure`: it does nothing but to give
// its result, so a call may be left out, or made one with an equal one. `symbol` is what it is
// called in C, or if it is not external, as what C can call it. Then it is `exported`, too.
struct Function {
    string name;                // Unique in the module: one per specialization.
    int pos = -1;
    vector<int> params;         // Values.
    vector<int> with;           // Storage it is handed.
    vector<TypeId> results;
    vector<Roots> resultroots;  // Of each result.
    vector<Value> values;
    vector<Storage> storage;
    vector<Sink> sinks;
    vector<string> labels;
    Block body;
    int nextop = 0, nextblock = 0;
    bool exported = false, declared = false, returnsfrom = false, mir = false;
    bool checkfree = false;     // The program says that no check of an index or a slice is left in it.
    bool starts = false, external = false, pure = false;
    string symbol;
    int cycle = 0;
    vector<int> reaches;        // Module::globals.
    vector<int> leaves;         // Module::functions, or -1.

    // Whether the program can be entered here, and not only by a call in it.
    bool Entry() const { return starts || name == "main" || (!external && !symbol.empty()); }
};

// A failure in a library file is reported where the program called it (spec
// §9.3).
struct File { string name; bool library = false; };
struct Pos {
    int file = 0, line = 0;
    auto operator<=>(const Pos &) const = default;
};

// Storage that a running program has from its beginning to its end. In a constant is `data`
// from the beginning, all integers in it in order, and nothing changes it. Any other gets its
// contents from the function that `starts`, in the order in which they are here. `let`: it
// gets none by name again.
struct Global {
    string name;                // With a :: in it.
    TypeId type = NOTYPE;
    Roots roots;
    bool let = false, constant = false;
    vector<uint64_t> data;
};

struct Module {
    bool debug = false;         // Overflow, and conversions that lose bits, abort.
    // What of the program is not in here: what it does before main, or some of the
    // functions that it can get to.
    bool lacksstart = false, lacksfunctions = false;
    vector<File> files;
    vector<Pos> positions;
    deque<Type> types;          // Adding one leaves references to the others valid.
    vector<Global> globals;
    vector<Function> functions;

    TypeId Intern(const Type &t) {
        auto [it, fresh] = typeids.try_emplace(t, (TypeId)types.size());
        if (fresh) types.push_back(t);
        return it->second;
    }
    // Whether the table is as Intern made it. To drop a type, or to change one,
    // is to make a new module.
    bool Interned() const {
        if (types.size() != typeids.size()) return false;
        for (auto &[t, id] : typeids) if ((size_t)id >= types.size() || types[id] != t) return false;
        return true;
    }
    TypeId Bool() { return Intern({ T_BOOL }); }
    TypeId Int(int bits, bool sign) { return Intern({ T_INT, sign, (uint8_t)bits }); }
    TypeId I64() { return Int(64, true); }
    TypeId Fixed(TypeId sub, int64_t count) { return Intern({ T_FIXED, false, 0, sub, count }); }
    TypeId Grow(TypeId sub) { return Intern({ T_GROW, false, 0, sub }); }
    TypeId Slice(TypeId sub) { return Intern({ T_SLICE, false, 0, sub }); }
    TypeId Ref(TypeId sub) { return Intern({ T_REF, false, 0, sub }); }

    // Whether storage of type t can have what a reference or slice of type `to` leads to in it.
    bool HasRoom(TypeId t, TypeId to) const {
        auto elements = types[to].kind == T_SLICE;
        for (to = types[to].sub;; t = types[t].sub) {
            auto array = types[t].kind == T_FIXED || types[t].kind == T_GROW;
            if (elements ? array && types[t].sub == to : t == to) return true;
            if (!array) return false;
        }
    }

    // The low bits of `v` as an immediate: sign-extended from the type's width
    // for a signed type, zero-extended for others.
    Val Immediate(TypeId t, uint64_t v) const {
        auto &ty = types[t];
        auto unused = ty.kind == T_BOOL ? 63 : 64 - ty.bits;
        v <<= unused;
        return { -1, t, ty.sign ? (uint64_t)((int64_t)v >> unused) : v >> unused };
    }

    // How many bytes a type takes in C, and what the address has to be a multiple of. Those of a
    // T[>..] are its elements', which lie elsewhere. (A T[0] has room for one element there,
    // which is not counted here.)
    struct Room { int64_t size, align; };
    Room RoomOf(TypeId t) const {
        auto &i = types[t];
        switch (i.kind) {
            case T_BOOL:  return { 1, 1 };
            case T_INT:   return { i.bits / 8, i.bits / 8 };
            case T_REF:   return { types[i.sub].kind == T_GROW ? 16 : 8, 8 };
            case T_SLICE: return { 16, 8 };
            case T_GROW:  return { 0, RoomOf(i.sub).align };
            case T_FIXED: break;
        }
        auto [size, align] = RoomOf(i.sub);
        return { i.count && size > INT64_MAX / i.count ? INT64_MAX : size * i.count, align };
    }

    int AddPos(Pos p) {
        auto [it, fresh] = posids.try_emplace(p, (int)positions.size());
        if (fresh) positions.push_back(p);
        return it->second;
    }

    int FindFunction(string_view name) const {
        for (size_t i = 0; i < functions.size(); i++)
            if (functions[i].name == name) return (int)i;
        return -1;
    }

    // What a function has of a global.
    Storage StorageOf(int global) const {
        auto &g = globals[global];
        Storage s;
        s.name = g.name;
        s.type = g.type;
        s.kind = L_GLOBAL;
        s.roots = g.roots;
        s.global = global;
        return s;
    }
    int Start() const {
        for (size_t i = 0; i < functions.size(); i++) if (functions[i].starts) return (int)i;
        return -1;
    }
    // Where the program can be entered: first what it does before main, then main, then what C can call.
    vector<int> Entries() const {
        vector<int> all;
        if (auto start = Start(); start >= 0) all.push_back(start);
        if (auto main = FindFunction("main"); main >= 0) all.push_back(main);
        for (size_t i = 0; i < functions.size(); i++) if (functions[i].Entry() && !functions[i].starts && functions[i].name != "main") all.push_back((int)i);
        return all;
    }
    // Why nothing can be said of all that the program does, or "": something is not here, or, if `calls`, may be called
    // in ways that are not here. What is in C is not missing: it gets integers, and does nothing to what the program has.
    string Lacks(bool calls = true) const {
        if (lacksstart) return "what the program does before main is not in the module";
        for (auto &f : functions) if (f.declared && !f.external) return cat(f.name, " has no body here");
        if (lacksfunctions) return "some of the program's functions are not in the module";
        for (auto &f : functions) if (calls && f.exported && f.symbol.empty()) return cat(f.name, " is exported");
        return "";
    }
    // How many integers and booleans are in a value of the type. -1 if there is something else in it.
    int64_t Scalars(TypeId t) const {
        int64_t n = 1;
        // An element's type comes before the array's, unless the table is wrong.
        for (auto end = (TypeId)types.size();; end = t, t = types[t].sub) {
            if (t < 0 || t >= end) return -1;
            if (types[t].kind != T_FIXED) break;
            if (types[t].count && n > INT64_MAX / types[t].count) return -1;
            n *= types[t].count;
        }
        return types[t].kind == T_INT || types[t].kind == T_BOOL ? n : -1;
    }

private:
    map<Type, TypeId> typeids;
    map<Pos, int> posids;
};

// Any number will do. One that is no type is a ?, and so is an element that was
// not there before its type, as Intern has it.
inline void TypeText(string &s, const Module &m, TypeId id) {
    vector<const Type *> around;
    for (;;) {
        auto t = id >= 0 && (size_t)id < m.types.size() ? &m.types[id] : nullptr;
        if (t && t->kind >= T_FIXED && t->kind <= T_REF) {
            around.push_back(t);
            id = t->sub < id ? t->sub : NOTYPE;
            continue;
        }
        if (t && t->kind == T_BOOL) s += "bool";
        else if (t && t->kind == T_INT) Append(s, t->sign ? "i" : "u", (int)t->bits);
        else s += "?";
        break;
    }
    for (; !around.empty(); around.pop_back()) {
        auto &t = *around.back();
        if (t.kind == T_FIXED) Append(s, "[", t.count, "]");
        else s += t.kind == T_GROW ? "[>..]" : t.kind == T_SLICE ? "[:]" : "&";
    }
}
inline string TypeText(const Module &m, TypeId id) {
    string s;
    TypeText(s, m, id);
    return s;
}

// ---- What follows from the operands -----------------------------------------

// The types that operands and operations have. The text form writes none of
// them: the reader, the verifier and every pass ask here. Each gives NOTYPE,
// and says why in `err`, where there is no such type. Asking may add a type to
// the module.
struct Typing {
    Module &m;
    const Function &f;
    string err;

    TypeId Fail(const string &why) {
        if (err.empty()) err = why;
        return NOTYPE;
    }

    TypeId Of(const Val &v) { return v.Immediate() ? v.type : f.values[v.id].type; }

    TypeId Of(const Place &p) {
        auto t = p.onvalue ? f.values[p.base].type : f.storage[p.base].type;
        for (auto &s : p.steps) {
            if (t < 0) return NOTYPE;
            auto &ty = m.types[t];
            if (s.kind == S_DEREF) {
                if (ty.kind != T_REF) return Fail(cat(".* of ", TypeText(m, t), ", which is no reference"));
            } else if (ty.kind != T_FIXED && ty.kind != T_GROW && ty.kind != T_SLICE) {
                return Fail(cat("index into ", TypeText(m, t), ", which has no elements"));
            }
            t = ty.sub;
        }
        return t;
    }

    TypeId Of(const Operand &o) {
        if (auto v = get_if<Val>(&o)) return Of(*v);
        if (auto p = get_if<Place>(&o)) return Of(*p);
        if (auto l = get_if<StorageRef>(&o)) return f.storage[l->id].type;
        if (auto d = get_if<SinkRef>(&o)) return f.sinks[d->id].type;
        return NOTYPE;
    }

    // The elements of the array or slice an operand is.
    TypeId ElemOf(const Operand &o) {
        auto t = Of(o);
        if (t < 0) return NOTYPE;
        auto &ty = m.types[t];
        if (ty.kind == T_FIXED || ty.kind == T_GROW || ty.kind == T_SLICE) return ty.sub;
        return Fail(cat(TypeText(m, t), " has no elements"));
    }

    TypeId RefTo(TypeId t) {
        if (t < 0) return NOTYPE;
        if (m.types[t].kind == T_REF)
            return Fail(cat("a reference to ", TypeText(m, t), ": there are no references to references"));
        return m.Ref(t);
    }

    // What binder i of a loop is.
    TypeId Binder(const Op &op, size_t i) {
        if (op.kind == OP_COUNT) return Of(op.args[0]);
        if (i) return m.I64();
        auto elem = ElemOf(op.args[0]);
        return op.kind == OP_FOR_REF ? RefTo(elem) : elem;
    }

    // What the operation's result i is. A construct's value (if, block, loop)
    // is not known from its operands, and is written.
    TypeId Result(const Op &op, size_t i) {
        switch (op.kind) {
            case OP_LOAD:
            case OP_NEG: case OP_INV: case OP_NOT:
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
            case OP_AND: case OP_OR: case OP_XOR: case OP_SHL: case OP_SHR:
                return Of(op.args[0]);
            case OP_EQ: case OP_NE: case OP_LT: case OP_LE: case OP_GT: case OP_GE:
                return m.Bool();
            case OP_CONV: case OP_WRAP:
                return op.type;
            case OP_LEN:
                return ElemOf(op.args[0]) < 0 ? NOTYPE : m.I64();
            case OP_REF:
                return RefTo(Of(op.args[0]));
            case OP_SLICE: {
                auto elem = ElemOf(op.args[0]);
                return elem < 0 ? NOTYPE : m.Slice(elem);
            }
            case OP_TEXT:
                return m.Slice(m.Int(8, false));
            case OP_PUSH:
                return RefTo(ElemOf(op.args[0]));
            case OP_POP:
                return ElemOf(op.args[0]);
            case OP_CALL:
                for (auto r : m.functions[op.callee].results)
                    if (m.types[r].kind != T_GROW && i-- == 0) return r;
                return Fail(cat(m.functions[op.callee].name, " does not give so many values"));
            default:
                return Fail(cat(Info(op.kind).name, " gives no value"));
        }
    }
};

}  // namespace goose::hir
