// Tests of the verifier with modules that cannot be written as text, as a
// mistake in a pass would make them. Run by run.py:
//
//   goose-ir-shape                 damages a module in one way at a time, and
//                                  checks what the verifier says
//   goose-ir-shape N FILE.hir…     damages the programs at random, N times each;
//                                  the verifier, the printer and the
//                                  interpreter must cope
#include "../../src/includes.h"
#include "../../src/utils.h"
#include "../hir.h"
#include "../hir_text.h"
#include "../flow.h"
#include "../verify.h"
#include "../lower.h"
#include "../interp.h"
#include "../leads.h"

#include <random>

using namespace goose;
using namespace goose::hir;

static const char *source = R"(
module debug
file 0 "a.goose"

fn g(%p: i64) with @w: i64 -> i64, i64[>..] !1 {
    return !2 {
        build result 1 as $r {
            write $r, 1:i64
        }
        produce %p
    }
}

fn f(%a: i64[:]) !3 {
    local @x: i64
    store @x, 5:i64
    local @y: i64[>..]
    build init @y as $y {
        %q = call g(1:i64) with @x into $y !4
    }
    loop :l {
        if true {
            break :l
        } else {
            continue :l
        }
    }
    for %e, %i in %a {
        %c = conv i32, %e !5
        %d = load %a[%i < %i]
    }
    count %n = 0:i64, 3:i64 {
    }
    build append @y as $more {
    }
    abort "a" !6
}
)";

static Op &Building(Module &m) { return m.functions[0].body.ops[0].blocks[0].ops[0]; }

struct Damage {
    const char *message;                    // What it must say, among others.
    function<void(Module &, Function &)> make;  // Of the module and its f.
};

// The operations of f above, by their order in its body.
enum { LOCAL_X, STORE_X, LOCAL_Y, INIT_Y, LOOP, FOR, COUNT, APPEND_Y, ABORT };

static Op &At(Function &f, int i) { return f.body.ops[i]; }
static Op &TheCall(Function &f) { return At(f, INIT_Y).blocks[0].ops[0]; }
static Op &TheIf(Function &f) { return At(f, LOOP).blocks[0].ops[0]; }
static Op &TheConv(Function &f) { return At(f, FOR).blocks[0].ops[0]; }
static Op &TheLoad(Function &f) { return At(f, FOR).blocks[0].ops[1]; }

static const Damage damages[] = {
    // Types, positions, files and functions.
    { "type 0 is not one that there is", [](auto &m, auto &) { m.types[0].bits = 7; } },
    { "is not one that there is", [](auto &m, auto &) { m.types.push_back({ T_REF, false, 0, (TypeId)m.types.size() }); } },
    { "is not one that there is", [](auto &m, auto &) { m.types.push_back({ T_SLICE, false, 0, m.Grow(m.I64()) }); } },
    { "is not one that there is", [](auto &m, auto &) { m.Slice(m.Fixed(m.I64(), 0)); } },
    { "is not one that there is", [](auto &m, auto &) { m.types.push_back({ T_REF, false, 0, m.Ref(m.I64()) }); } },
    { "is not one that there is", [](auto &m, auto &) { m.types.push_back({ T_FIXED, false, 0, m.I64(), -1 }); } },
    { "is not one that there is", [](auto &m, auto &) { m.types.push_back({ (TypeKind)9 }); } },
    { "is not one that there is", [](auto &m, auto &) { m.types.push_back({ T_BOOL, false, 8 }); } },
    { "other means than Intern", [](auto &m, auto &) { m.types.push_back({ T_INT, true, 64 }); } },
    { "other means than Intern", [](auto &m, auto &) { m.types.push_back({ T_INT, false, 8 }); } },
    { "other means than Intern", [](auto &m, auto &) { m.Int(8, true); m.types.pop_back(); } },
    { "other means than Intern", [](auto &m, auto &) { m.types[m.Int(8, true)] = { T_INT, false, 8 }; } },
    { "is nested too deeply", [](auto &m, auto &) { for (auto t = m.I64(), n = 0; n <= MAXDEPTH; n++) t = m.Fixed(t, 1); } },
    { "position 0 is in no file", [](auto &m, auto &) { m.positions[0].file = 1; } },
    { "position 0 is in no file", [](auto &m, auto &) { m.positions[0].line = -1; } },
    { "in g, a.goose:3: there are two functions of this name", [](auto &, auto &f) { f.name = "g"; } },
    { "in 2, a.goose:3: not a name for a function", [](auto &, auto &f) { f.name = "2"; } },
    { "not a name for a function", [](auto &, auto &f) { f.name = "f..g"; } },
    { "in f: the function's position is out of range", [](auto &, auto &f) { f.pos = 99; } },
    { "a parameter that is no value", [](auto &, auto &f) { f.params[0] = 99; } },
    { "it is handed what is no storage", [](auto &m, auto &) { m.functions[0].with[0] = -1; } },
    { "it is handed @w, which is a local", [](auto &m, auto &) { m.functions[0].storage[0].kind = L_LOCAL; } },
    { "it is handed @w, which is a local", [](auto &m, auto &) { m.functions[0].storage[0].kind = (StorageKind)4; } },
    { "it is handed @w, which is a global", [](auto &m, auto &) { m.functions[0].storage[0].kind = L_GLOBAL; } },
    { "@w is no global", [](auto &m, auto &) { m.functions[0].storage[0].kind = L_GLOBAL; } },
    { "@w is a global, and is not", [](auto &m, auto &) { m.functions[0].storage[0].global = 0; } },
    { "only what is in C says that it is pure", [](auto &m, auto &) { m.functions[0].pure = true; } },
    { "@w has no type", [](auto &m, auto &) { m.functions[0].storage[0].type = 99; } },
    { "a result without a type", [](auto &m, auto &) { m.functions[0].results[1] = NOTYPE; } },
    { "it may return from another function, but has no return from", [](auto &, auto &f) { f.declared = true; f.body = {}; f.leaves = { 0 }; } },
    { "it may return from what is no other function", [](auto &, auto &f) { f.declared = f.returnsfrom = true; f.body = {}; f.leaves = { 99 }; } },
    { "it has a body, and says what that shows", [](auto &, auto &f) { f.returnsfrom = true; } },
    { "the function's body has binders or a sink", [](auto &, auto &f) { f.body.sink = 0; } },
    { "blocks nested too deeply", [](auto &, auto &f) {
        for (auto n = 0; n < MAXDEPTH - 2; n++) {
            Op scope { OP_SCOPE, f.nextop++ };
            scope.blocks.push_back({ f.nextblock++ });
            swap(scope.blocks[0].ops, f.body.ops);
            f.body.ops.push_back(std::move(scope));
        }
    } },
    // Roots.
    { "%a has a root of no kind", [](auto &, auto &f) { f.values[f.params[0]].roots = { { (Root::How)4 } }; } },
    { "%a has a root that is no storage", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::IN } }; } },
    { "%a has a root that is no storage", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::OUTLIVES, 99 } }; } },
    { "%a has a root that is no storage", [](auto &m, auto &f) { f.storage.push_back({ "gone", m.I64() }); f.values[f.params[0]].roots = { { Root::IN, (int)f.storage.size() - 1 } }; } },
    { "@x says what it was given, but is not handed over", [](auto &, auto &f) { f.storage[0].given = { Root {} }; } },
    { "%a has a root that is two", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::IN, 0, 1 } }; } },
    { "%a has a root in class #-1, which cannot be", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::IN, -1, -1 } }; } },
    { "%a has a root in no function", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::IN, 0, 0, 7 } }; } },
    { "%a has a root in this function, named as another", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::IN, 0, 0, 1 } }; } },
    { "%a has a root with more than it needs", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::STATIC, 0 } }; } },
    { "%a leads nowhere, but has other roots", [](auto &, auto &f) { f.values[f.params[0]].roots = { { Root::NOWHERE }, { Root::STATIC } }; } },
    { "%d has roots, but is no parameter", [](auto &, auto &f) { f.values[TheLoad(f).results[0]].roots = { Root {} }; } },
    { "%d has roots, but is no parameter", [](auto &, auto &f) { f.values[TheLoad(f).results[0]].known = Value::EXACT; } },
    { "%a is exact or distinct, but", [](auto &, auto &f) { f.values[f.params[0]] = { "a", f.values[f.params[0]].type, { { Root::IN, -1, 1 } }, (Value::Known)3 }; } },
    { "not as many roots of results as results", [](auto &m, auto &) { m.functions[0].resultroots.pop_back(); } },
    { "result 1 has roots, but leads nowhere", [](auto &m, auto &) { m.functions[0].resultroots[1] = { Root {} }; } },
    // What is defined, and its names.
    { "nothing defines %e", [](auto &, auto &f) { At(f, FOR).blocks[0].binders[0] = At(f, FOR).blocks[0].binders[1]; } },
    { "%a has no type", [](auto &, auto &f) { f.values[f.params[0]].type = 99; } },
    { "%a is an i64[>..], which cannot be a value", [](auto &m, auto &f) { f.values[f.params[0]].type = m.Grow(m.I64()); } },
    { "%c is defined 2 times", [](auto &, auto &f) { TheLoad(f).results = TheConv(f).results; } },
    { "there are two %c", [](auto &, auto &f) { f.values[TheLoad(f).results[0]].name = "c"; } },
    { "%c d is not a name", [](auto &, auto &f) { f.values[TheLoad(f).results[0]].name = "c d"; } },
    { "@x is defined 2 times", [](auto &, auto &f) { At(f, LOCAL_Y).args = At(f, LOCAL_X).args; } },
    { "there are two @x", [](auto &, auto &f) { f.storage[1].name = "x"; } },
    { "there are two @w", [](auto &m, auto &) {
        auto &g = m.functions[0];
        Op local { OP_LOCAL, g.nextop++ };
        local.args.push_back(StorageRef { 1 });
        g.storage.push_back({ "w", m.I64() });
        g.body.ops.insert(g.body.ops.begin(), local);
    } },
    { "a local that the function is handed", [](auto &, auto &f) { f.storage[0].kind = L_CAPTURED; } },
    { "@x has no type", [](auto &, auto &f) { f.storage[0].type = NOTYPE; } },
    { "a result or binder that is no value", [](auto &, auto &f) { At(f, COUNT).blocks[0].binders[0] = 99; } },
    { ": is not a name", [](auto &, auto &f) { f.labels[0] = ""; } },
    { ":l is defined 2 times", [](auto &, auto &f) { At(f, FOR).label = 0; } },
    { "$y is defined 2 times", [](auto &, auto &f) {
        auto again = At(f, INIT_Y);
        again.id = f.nextop++;
        again.blocks[0].id = f.nextblock++;
        again.blocks[0].ops.clear();
        f.body.ops.insert(f.body.ops.begin() + LOOP, again);
    } },
    // Numbers of operations and blocks.
    { "its own number 0 is taken", [](auto &, auto &f) { At(f, STORE_X).id = 0; } },
    { "its own number 99 is out of range", [](auto &, auto &f) { At(f, STORE_X).id = 99; } },
    { "is out of range", [](auto &, auto &f) { f.nextop = -5; } },
    { "its block's number 0 is taken", [](auto &, auto &f) { At(f, LOOP).blocks[0].id = 0; } },
    // Operations.
    { "no operation that there is", [](auto &, auto &f) { At(f, STORE_X).kind = OP_COUNT_; } },
    { "only a copy says whether the program asks for it", [](auto &, auto &f) { At(f, STORE_X).why = Op::UNASKED; } },
    { "no operation that there is", [](auto &, auto &f) { At(f, STORE_X).kind = (OpKind)200; } },
    { "its position is out of range", [](auto &, auto &f) { At(f, ABORT).pos = 99; } },
    { "something follows, though this ends its block", [](auto &, auto &f) { swap(At(f, COUNT), At(f, ABORT)); } },
    { "not the operands that it takes", [](auto &, auto &f) { At(f, STORE_X).args.pop_back(); } },
    { "not the operands that it takes", [](auto &, auto &f) { At(f, STORE_X).args.push_back(Val { f.params[0] }); } },
    { "not the operands that it takes", [](auto &, auto &f) { swap(At(f, STORE_X).args[0], At(f, STORE_X).args[1]); } },
    { "call g() into $y ? @x, $y, 1:i64", nullptr },      // Made below.
    { "not the operands that it takes", [](auto &, auto &f) { swap(TheCall(f).args[0], TheCall(f).args[2]); } },
    { "not the operands that it takes", [](auto &, auto &f) { TheCall(f).args[0] = Text { "a" }; } },
    { "not the operands that it takes", [](auto &, auto &f) { TheIf(f).blocks[0].ops[0].args.push_back(Text { "a" }); } },
    { "not as many results as it gives", [](auto &, auto &f) { TheLoad(f).results.clear(); } },
    { "not as many results as it gives", [](auto &, auto &f) { At(f, STORE_X).results.push_back(1); } },
    { "not as many blocks as it has", [](auto &, auto &f) { TheIf(f).blocks.pop_back(); } },
    { "not as many blocks as it has", [](auto &, auto &f) { At(f, INIT_Y).blocks.clear(); } },
    { "not as many binders as it has", [](auto &, auto &f) { At(f, FOR).blocks[0].binders.clear(); } },
    { "not as many binders as it has", [](auto &, auto &f) { swap(At(f, FOR).blocks[0].binders, At(f, COUNT).blocks[0].binders); } },
    { "not as many binders as it has", [](auto &, auto &f) { swap(At(f, LOOP).blocks[0].binders, At(f, COUNT).blocks[0].binders); } },
    { "a sink, though it builds nothing", [](auto &, auto &f) { At(f, LOOP).blocks[0].sink = 0; } },
    { "it builds what is no sink", [](auto &, auto &f) { At(f, INIT_Y).blocks[0].sink = -1; } },
    { "$y has no type", [](auto &, auto &f) { f.sinks[0].type = NOTYPE; } },
    { "not the type that it takes", [](auto &, auto &f) { TheConv(f).type = 99; } },
    { "not the type that it takes", [](auto &m, auto &f) { TheLoad(f).type = m.I64(); } },
    { "not the number that it takes", [](auto &m, auto &) { Building(m).num = -1; } },
    { "not the number that it takes", [](auto &, auto &f) { TheLoad(f).num = 0; } },
    { "not the function that it takes", [](auto &, auto &f) { TheCall(f).callee = 2; } },
    { "not the function that it takes", [](auto &, auto &f) { TheLoad(f).callee = 0; } },
    { "not the label that it takes", [](auto &, auto &f) { TheIf(f).blocks[0].ops[0].label = -1; } },
    { "not the label that it takes", [](auto &, auto &f) { At(f, FOR).label = 7; } },
    { "not the label that it takes", [](auto &, auto &f) { At(f, STORE_X).label = 0; } },
    // Operands.
    { "an operand that is no value", [](auto &, auto &f) { TheConv(f).args[0] = Val { 99 }; } },
    { "an operand that is no storage", [](auto &, auto &f) { At(f, LOCAL_X).args[0] = StorageRef { 99 }; } },
    { "an operand that is no sink", [](auto &, auto &f) { TheCall(f).args[2] = SinkRef { -1 }; } },
    { "a constant without a type that has any", [](auto &, auto &f) { TheConv(f).args[0] = Val {}; } },
    { "a constant without a type that has any", [](auto &m, auto &f) { TheConv(f).args[0] = Val { -1, m.Ref(m.I64()), 1 }; } },
    { "a constant that is no i8", [](auto &m, auto &f) { TheConv(f).args[0] = Val { -1, m.Int(8, true), 200 }; } },
    { "a constant that is no u8", [](auto &m, auto &f) { TheConv(f).args[0] = Val { -1, m.Int(8, false), (uint64_t)-1 }; } },
    { "a constant that is no bool", [](auto &m, auto &f) { TheConv(f).args[0] = Val { -1, m.Bool(), 2 }; } },
    { "a place that starts nowhere", [](auto &, auto &f) { get<Place>(TheLoad(f).args[0]).base = 99; } },
    { "a place that starts nowhere", [](auto &, auto &f) { get<Place>(At(f, STORE_X).args[0]).base = -1; } },
    { "a place that is a value", [](auto &, auto &f) { get<Place>(TheLoad(f).args[0]).steps.clear(); } },
    { "a value with what only a constant has", [](auto &m, auto &f) { get<Val>(TheConv(f).args[0]).type = m.I64(); } },
    { "a step through a reference that has an index", [](auto &, auto &f) { get<Place>(TheLoad(f).args[0]).steps[0].kind = S_DEREF; } },
    { "a step that there is not", [](auto &, auto &f) { get<Place>(TheLoad(f).args[0]).steps[0].kind = (StepKind)2; } },
    { "an operand that is no value", [](auto &, auto &f) { get<Place>(TheLoad(f).args[0]).steps[0].limit.id = 99; } },
    // Types that text cannot get wrong, since it does not say them.
    { "an i64 is not built", [](auto &m, auto &f) { f.storage[1].type = m.I64(); } },
    { "%d is a bool, not an i64", [](auto &m, auto &f) { f.values[TheLoad(f).results[0]].type = m.Bool(); } },
    { "%i is an i32, not an i64", [](auto &m, auto &f) { f.values[At(f, FOR).blocks[0].binders[1]].type = m.Int(32, true); } },
    { "$y takes a bool, not an i64", [](auto &m, auto &f) { f.sinks[0].type = m.Bool(); } },
    { "$more takes a bool, not an i64", [](auto &m, auto &f) { f.sinks[1].type = m.Bool(); } },
    { ".* of an i64[:], which is no reference", [](auto &, auto &f) { get<Place>(TheLoad(f).args[0]).steps[0] = { S_DEREF }; } },
    { "an index into an i64, which has no elements", [](auto &, auto &f) {
        auto &p = get<Place>(TheLoad(f).args[0]);
        p.steps.push_back(p.steps[0]);
    } },
    { "an i64 has no elements", [](auto &m, auto &f) { At(f, FOR).args[0] = m.Immediate(m.I64(), 1); } },
    { "g has no result 2", [](auto &m, auto &) { Building(m).num = 2; } },
    { "result 0 of g is a value, which is not built", [](auto &m, auto &) { Building(m).num = 0; } },
    { "there is no return around it", [](auto &m, auto &) {
        auto &g = m.functions[0];
        auto building = Building(m);
        g.body.ops[0].blocks[0].ops.erase(g.body.ops[0].blocks[0].ops.begin());
        g.body.ops.insert(g.body.ops.begin(), building);
    } },
    { "its values belong in the block's produce", [](auto &m, auto &) {
        m.functions[0].body.ops[0].args.push_back(Val { m.functions[0].params[0] });
    } },
    { "g gives 1 values, not 0", [](auto &, auto &f) { TheCall(f).results.clear(); } },
};

static const char *sharing = R"(
module debug
file 0 "a.goose"
global @::g: i64
const @::c: i8[2] = [1, 2]
global @::r: i64& in @::g
start fn start() uses @::g, @::c, @::r { store init @::g, 1:i64 %r = ref @::g store init @::r, %r return }
export "f" fn f(%x: i64) -> i64 uses @::g { %g = load @::g call h(%g) !1 return %g }
fn g(%r: i64&) reaches @::g { store %r.*, 1:i64 return }
extern fn h(%x: i64) = "h"
fn i() -> i64[2] { exit 0:i64 }
)";
enum { START, F, G, H, I };
// The start says of @::r what the module does.
static void Again(Module &m) { m.functions[START].storage[2].roots = m.globals[2].roots; }
static const Damage shared[] = {
    { "@g is no name for a global", [](auto &m, auto &) { m.globals[0].name = "g"; } },
    { "@a::b.c is no name for a global", [](auto &m, auto &) { m.globals[0].name = "a::b.c"; } },
    { "there are two @::g", [](auto &m, auto &) { m.globals[1].name = "::g"; } },
    { "@::g has no type", [](auto &m, auto &) { m.globals[0].type = 99; } },
    { "@::g has contents from the beginning, but is no constant", [](auto &m, auto &) { m.globals[0].data.push_back(1); } },
    { "@::c is a constant, which has neither roots nor a let", [](auto &m, auto &) { m.globals[1].let = true; } },
    { "@::c is a constant, which has neither roots nor a let", [](auto &m, auto &) { m.globals[1].roots.push_back({}); } },
    { "@::r is an i64&, which is no constant", [](auto &m, auto &) { m.globals[2].constant = true; } },
    { "@::c has 1 integers, not 2", [](auto &m, auto &) { m.globals[1].data.pop_back(); } },
    { "@::c has what is no i8", [](auto &m, auto &) { m.globals[1].data[0] = 128; } },
    { "@::r has a root that is no global", [](auto &m, auto &) { m.globals[2].roots[0].storage = 3; Again(m); } },
    { "@::r has a root that is no global", [](auto &m, auto &) { m.globals[2].roots[0].cls = 1; Again(m); } },
    { "@::r has a root in a function", [](auto &m, auto &) { m.globals[2].roots[0].function = -1; Again(m); } },
    { "@::r has a root in a function", [](auto &m, auto &) { m.globals[2].roots[0].function = F; Again(m); } },
    { "@::r has a root of no kind", [](auto &m, auto &) { m.globals[2].roots[0].how = (Root::How)9; Again(m); } },
    { "what it says of @::g is not what the module says", [](auto &m, auto &f) { f.storage[0].type = m.Bool(); } },
    { "what it says of @::g is not what the module says", [](auto &, auto &f) { f.storage[0].name = "::h"; } },
    { "what it says of @::g is not what the module says", [](auto &, auto &f) { f.storage[0].once = true; } },
    { "what it says of @::g is not what the module says", [](auto &, auto &f) { f.storage[0].given.push_back({}); } },
    { "what it says of @::r is not what the module says", [](auto &m, auto &) { m.functions[START].storage[2].roots.clear(); } },
    { "@::g is no global", [](auto &, auto &f) { f.storage[0].global = 3; } },
    { "it uses @::g twice", [](auto &, auto &f) { f.storage.push_back(f.storage[0]); } },
    { "what it reaches are no globals, in order, that it does not use", [](auto &, auto &f) { f.reaches = { 3 }; } },
    { "what it reaches are no globals, in order, that it does not use", [](auto &, auto &f) { f.reaches = { 2, 1 }; } },
    { "what it reaches are no globals, in order, that it does not use", [](auto &, auto &f) { f.reaches = { 1, 1 }; } },
    { "what it reaches are no globals, in order, that it does not use", [](auto &, auto &f) { f.reaches = { 0 }; } },
    { "a local that is a global", [](auto &, auto &f) { Op o; o.kind = OP_LOCAL; o.id = f.nextop++; o.args = { StorageRef { 0 } }; f.body.ops.insert(f.body.ops.begin(), o); } },
    { "it is in C, and so has no body here, and is not exported", [](auto &m, auto &) { m.functions[H].declared = false; } },
    { "it is in C, and so has no body here, and is not exported", [](auto &m, auto &) { m.functions[H].exported = true; } },
    { "it has a name in C, but is not exported, or not here", [](auto &, auto &f) { f.exported = false; } },
    { "it has a name in C, but is not exported, or not here", [](auto &, auto &f) { f.declared = true; } },
    { "its name in C is not one that it can have", [](auto &m, auto &) { m.functions[H].symbol.clear(); } },
    { "C takes and gives integers and booleans, and gives at most one", [](auto &m, auto &) { m.functions[H].returnsfrom = true; } },
    { "C takes and gives integers and booleans, and gives at most one", [](auto &m, auto &) { m.functions[I].exported = true; m.functions[I].symbol = "i"; } },
    { "what the program does before main has a body", [](auto &m, auto &) { m.functions[START].exported = true; } },
};

static string Said(Module &m) {
    string s;
    for (auto &p : Verify(m)) Append(s, ProblemText(m, p), "\n");
    return s;
}

// Where references lead, and answers about that which are damaged, with what is said
// when it runs.
static const char *leading = R"(
module release
file 0 "a.goose"

fn main() {
    local @x: i64[1]
    build init @x as $x { write $x, 1:i64 }
    %x = slice @x, 0:i64, 1:i64, 1:i64
    local @r: i64[:]
    store @r, %x
    for %e in @r { }
    call f(%x) with @x, @r !1
    return
}

fn f(%p: i64[:]) with @x: i64[1], @r: i64[:] {
    local @y: i64[1]
    build init @y as $y { write $y, 2:i64 }
    %y = slice @y, 0:i64, 1:i64, 1:i64
    local @h: i64[:][2]
    build init @h as $h { write $h, %p write $h, %p }
    store @h[0:i64 < 2:i64], %y
    local @l: i64[:][>..]
    build init @l as $l { write $l, %y }
    push @l, %p
    %v = load %p[0:i64 < 1:i64]
    %r = ref @r
    call g(%r, %p) with @r !2
    return
}

fn g(%r: i64[:]&, %p: i64[:]) with @r: i64[:] {
    store %r.*, %p
    call h(%r, %p) !3
    return
}

fn h(%r: i64[:]&, %p: i64[:]) {
    store %r.*, %p
    return
}
)";
// The names in both: text, storage from 1, then what is led to when the function begins.
constexpr int X = 1, L = 5, P = 6, TheLoop = 6;
struct Missing { const char *message; function<void(vector<LeadsTo::Known> &)> make; };
static void Lose(vector<Places> &from, int name) { for (auto &p : from) erase(p.all, name); }
static void Lose(vector<vector<Places>> &from, int name) { for (auto &all : from) Lose(all, name); }
// What is in the storage of the caller by the name that it has through a parameter,
// after the first or second operation that writes to it.
static void LoseThrough(LeadsTo::Known &k, int which) {
    for (auto &all : k.holds) {
        if (all.empty() || which--) continue;
        for (size_t i = 0; i < all.size(); i++) if (k.names[k.holding[i]].level) all[i] = {};
    }
}
static const Missing missing[] = {
    { "", [](auto &) {} },
    { "in main: %x = slice @x, 0:i64, 1:i64, 1:i64: %x leads into @x, which was not found", [](auto &k) { Lose(k[0].values, X); } },
    { "in main: store @r, %x: what is in @r leads into @x, which was not found", [](auto &k) { Lose(k[0].holds, X); } },
    { "in main: for %e in @r: it goes over @x, which was not found", [](auto &k) { Lose(k[0].over, X); } },
    { "in main: for %e in @r: it is in @r, which was not found", [](auto &k) { k[0].reached[TheLoop].all.clear(); } },
    { "in main, a.goose:1: call f(%x) with @x, @r !1: what is in @r leads into @x, which was not found", [](auto &k) { Lose(k[0].holds[TheLoop + 1], X); } },
    { "in main, a.goose:1: call f(%x) with @x, @r !1: it ends, which was not found", [](auto &k) { k[0].holds[TheLoop + 1].clear(); } },
    { "in main, a.goose:1: call f(%x) with @x, @r !1: it is called, which was not found", [](auto &k) { k[1].called = false; } },
    { "in main, a.goose:1: call f(%x) with @x, @r !1: two of its names are @x, which was not found", [](auto &k) { k[1].same.clear(); } },
    { "in main, a.goose:1: call f(%x) with @x, @r !1: %p leads into @x, which was not found", [](auto &k) { k[1].values[0].all.clear(); } },
    { "in f: build init @h as $h: what is in @h leads into @x, which was not found", [](auto &k) { Lose(k[1].holds, P); } },
    // What was there before and stays is compared as well.
    { "in f: store @h[0:i64 < 2:i64], %y: what is in @h leads into @x, which was not found", [](auto &k) { for (auto &all : k[1].holds) for (auto &p : all) if (p.all.size() > 1) erase(p.all, P); } },
    { "in f: push @l, %p: what is in @l leads into @x, which was not found", [](auto &k) { for (auto &all : k[1].holds) for (size_t i = 0; i < all.size(); i++) if (k[1].holding[i] == L) erase(all[i].all, P); } },
    // @r is also *%r in g. Its other name is right.
    { "in g: store %r.*, %p: what is in @r leads into @x, which was not found", [](auto &k) { LoseThrough(k[2], 0); } },
    { "in g, a.goose:3: call h(%r, %p) !3: what is in @r leads into @x, which was not found", [](auto &k) { LoseThrough(k[2], 1); } },
    { "in f: %v = load %p[0:i64 < 1:i64]: it is in @x, which was not found", [](auto &k) { Lose(k[1].reached, P); } },
};

static string Watched(const Module &module, const function<void(vector<LeadsTo::Known> &)> &make, int64_t steps) {
    vector<Problem> none;
    auto m = Hosted(module);
    LeadsTo to { m, none };
    to.keeps = true;
    to.Find();
    make(to.known);
    Watcher in { m, [](const string &) {}, to };
    in.steps = steps;
    in.calls = 2000;
    return in.Run().message;
}

// The interpreter finds what is wrong with places on data stacks by itself. The verifier
// would not have let it come to that.
static const struct { const char *message, *text; } unverified[] = {
    { "something lies below result 0 on its stack", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "local @b: i64[>..] take result 0, @b build init @b as $b { write $b, 1:i64 } return { keep result 0, @b build result 0 as $r { write $r, 2:i64 } }" },
    { "take result 0, @c: @b has its place on this stack", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "local @b: i64[>..] take result 0, @b local @c: i64[>..] take result 0, @c build init @c as $c { } return { keep result 0, @c give @b }" },
    { "@b has its place on this stack", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "local @b: i64[>..] take result 0, @b return { build result 0 as $r { } give @b }" },
    // Of an array that it hands over, too.
    { "take result 0, @c: @b has its place on this stack", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "local @b: i64[>..] take result 0, @b build init @b as $b { } call k() with @b free 0 local @c: i64[>..] take result 0, @c build init @c as $c { } return { keep result 0, @c give @b } } fn k() with own @x: i64[>..] { return" },
    // What was built has to go before it is left, whether a region around the call builds it, or one that has ended.
    { "build result 0 as $r: what it has built is not given up", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "return { build result 0 as $r { write $r, 1:i64 call k() free 0 left { leave } } } } fn k() { return from h { build result 0 as $r { write $r, 2:i64 } }" },
    { "result 0 is not given up", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "return { build result 0 as $r { write $r, 1:i64 } call k() free 0 left { leave } } } fn k() { return from h { build result 0 as $r { write $r, 2:i64 } }" },
    { "drop $r: there is nothing to give up", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "return { build result 0 as $r { write $r, 1:i64 } drop $r drop $r exit 0:i64 }" },
    { "drop $r: something lies behind result 0", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "local @b: i64[>..] return { build result 0 as $r { write $r, 1:i64 } take result 0, @b build init @b as $b { write $b, 1:i64 } drop $r exit 0:i64 }" },
    { "result 0 is not there", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "return { build result 0 as $r { write $r, 1:i64 } drop $r }" },
    { "it goes on after a call that was left", "call h() free 0 return } mir fn h() { call k() free 0 left { } return } fn k() { return from h" },
    { "nothing is being left", "leave" },
    { "@a has no place on a stack", "local @a: i64[>..] build init @a as $a { } return" },
    { "@a has no place on a stack", "local @a: i64[>..] give @a return" },
    { "@a has no place on a stack", "local @a: i64[2] build init @a as $a { write $a, 1:i64 write $a, 1:i64 } give @a return" },
    { "@a still has its place on a stack", "scope { local @a: i64[>..] take 0, @a } return" },
    { "@a has its place on this stack", "local @a: i64[>..] take 0, @a local @b: i64[>..] take 0, @b give @b give @a return" },
    { "@a has its place on this stack", "local @a: i64[>..] take 2, @a call g() free 1 give @a return" },
    { "@a has its place already", "local @a: i64[>..] take 0, @a take 1, @a return" },
    { "@a is still being built", "local @a: i64[>..] take 0, @a build init @a as $a { give @a } return" },
    // An exit gives up what was built only if it says so, and then only once.
    { "build append @a as $b: what it has built is not given up", "local @a: i64[>..] take 0, @a build init @a as $a { write $a, 1:i64 } "
      "block :b { build append @a as $b { write $b, 2:i64 break :b } } give @a return" },
    { "print 0 as $t: what it has built is not given up", "block :b { print 0 as $t { break :b } } return" },
    { "it has been given up already", "block :b { print 0 as $t { drop $t drop $t break :b } } return" },
    { "what it builds has been given up", "local @a: i64[>..] take 0, @a build init @a as $a { drop $a write $a, 1:i64 } give @a return" },
    { "its end is reached, though it has been given up", "local @a: i64[>..] take 0, @a build init @a as $a { drop $a } give @a return" },
    { "an array of a fixed size is not given up", "local @a: i64[2] block :b { build init @a as $a { drop $a break :b } } return" },
    // The text of a print has a stack to itself, even while there is none of it yet.
    { "@a has its place on this stack", "local @a: i64[>..] take 0, @a print 0 as $t { } give @a return" },
    { "a line of text is on this stack", "print 0 as $t { local @a: i64[>..] take 0, @a give @a } return" },
    { "a line of text is on this stack", "print 0 as $t { print 0 as $u { } } return" },
    { "a line of text is on this stack", "print 1 as $t { call g() free 0 } return" },
    // So does a result that was put aside, until it goes on.
    { "a result that was put aside is on this stack", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "call k() free 0 left { leave } exit 0:i64 } mir fn k() { return from h { aside 0 build result 0 as $r { write $r, 1:i64 } } left { print 0 as $t { } leave }" },
    { "a result that was put aside is on this stack", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "call k() free 0 left { aside 1 call g() free 0 leave } exit 0:i64 } mir fn k() { return from h { build result 0 as $r { write $r, 1:i64 } } left { leave }" },
    // And a return in one that has a result already.
    { "the return around it has not given up its result 0", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "return { build result 0 as $r { write $r, 1:i64 } return { build result 0 as $s { write $s, 2:i64 } } }" },
    { "the return around it has not given up its result 0", "local @a: i64[>..] take 0, @a build init @a as $a { call h() into $a free 1 } give @a return } mir fn h() -> i64[>..] { "
      "return { build result 0 as $r { write $r, 1:i64 return { build result 0 as $s { write $s, 2:i64 } } } }" },
    { "@a has no contents yet", "local @a: i64[2] take 0, @a build init @a as $a { write $a, 1:i64 write $a, 1:i64 } give @a %x = load @a return" },
};

// What a module prints, and how it ends.
static string Ran(const Module &m, Outcome::How *how = nullptr) {
    string s;
    Interpreter in { m, [&](const string &line) { s += line; } };
    in.steps = 20000;
    in.calls = 2000;
    auto end = in.Run();
    if (how) *how = end.how;
    return cat(s, (int)end.how, " ", end.code, " ", end.message, "\n");
}

static int Known() {
    auto good = ReadModule(source);
    auto failed = 0;
    if (auto s = Said(good); !s.empty()) { printf("FAIL the undamaged module:\n%s", s.c_str()); return 1; }
    for (auto &d : damages) {
        auto m = good;
        auto &f = m.functions[1];
        // The printer must show operands that are out of order.
        if (!d.make) TheCall(f).args = { SinkRef { 0 }, StorageRef { 0 }, SinkRef { 0 }, m.Immediate(m.I64(), 1) };
        else d.make(m, f);
        auto s = Said(m);
        PrintModule(m, true);
        if (s.find(d.message) == string::npos) {
            failed++;
            printf("FAIL damage\n     expected: %s\n     got: %s", d.message, s.empty() ? "nothing\n" : s.c_str());
        }
    }
    auto both = ReadModule(sharing);
    if (auto s = Said(both); !s.empty()) { printf("FAIL the undamaged module with globals:\n%s", s.c_str()); return 1; }
    for (auto &d : shared) {
        auto m = both;
        d.make(m, m.functions[F]);
        auto s = Said(m);
        PrintModule(m, true);
        if (s.find(d.message) != string::npos) continue;
        failed++;
        printf("FAIL damage\n     expected: %s\n     got: %s", d.message, s.empty() ? "nothing\n" : s.c_str());
    }
    for (auto &u : unverified) {
        auto m = ReadModule(cat("module debug mir fn main() { ", u.text, " } mir fn g() { local @b: i64[>..] take 1, @b give @b return }"));
        if (auto s = Ran(m); Said(m).empty() || s.find(u.message) == string::npos) {
            failed++;
            printf("FAIL %s\n     expected: %s\n     got: %s", u.text, u.message, s.c_str());
        }
    }
    // What runs for ever can be stopped, even if it has no operation to count.
    auto endless = ReadModule("module debug fn main() { loop { } unreachable }");
    Interpreter in { endless, [](const string &) {} };
    in.steps = 1000;
    if (auto end = in.Run(); end.how != Outcome::STOPPED) { failed++; printf("FAIL an endless loop is not stopped\n"); }
    // Values and storage that a pass has left behind may have a type, and roots, that there are not.
    auto left = ReadModule("module debug fn main() { return } fn f() { return }");
    left.functions[0].values.push_back({ "old", 9999, { { Root::IN, 99 } }, Value::EXACT });
    left.functions[0].storage.push_back({ "old", 9999, L_LOCAL, { { Root::IN, 99 } }, { { Root::IN, 99 } } });
    if (auto end = Interpreter { left, [](const string &) {} }.Run(); !Said(left).empty() || end.how != Outcome::ENDED) { failed++; printf("FAIL a value left behind\n"); }
    left.functions[1].values.push_back({ "older", 9999, { { Root::IN, 99, 0, 0 } }, Value::NOTHING });
    Lower(left);
    if (!Said(left).empty()) { failed++; printf("FAIL a value left behind, in MIR\n"); }
    auto leads = ReadModule(leading);
    for (auto &d : missing)
        if (auto s = Watched(leads, d.make, INT64_MAX); s != d.message) { failed++; printf("FAIL damage\n     expected: %s\n     got: %s\n", d.message, s.c_str()); }
    printf("%d passed, %d failed\n", (int)(size(damages) + size(shared) + size(missing) + size(unverified)) + 3 - failed, failed);
    return failed ? 1 : 0;
}

// ---- At random --------------------------------------------------------------

struct Random {
    mt19937 gen;
    int Below(size_t n) { return n ? (int)(gen() % n) : 0; }
    // An index into something with n entries, or just outside it.
    int Index(size_t n) { return Below(n + 2) - 1; }

    void Collect(Block &b, vector<Block *> &blocks, vector<Op *> &ops) {
        blocks.push_back(&b);
        for (auto &o : b.ops) {
            ops.push_back(&o);
            for (auto &sub : o.blocks) Collect(sub, blocks, ops);
        }
    }

    Val AnyVal(Module &m, Function &f) {
        if (Below(2)) return { Index(f.values.size()) };
        return { -1, Index(m.types.size()), gen() % 3 };
    }
    Operand Any(Module &m, Function &f) {
        switch (Below(5)) {
            case 0:  return AnyVal(m, f);
            case 1:  return StorageRef { Index(f.storage.size()) };
            case 2:  return SinkRef { Index(f.sinks.size()) };
            case 3:  return Text { "x" };
            default: {
                Place p { Below(2) != 0, 0 };
                p.base = Index(p.onvalue ? f.values.size() : f.storage.size());
                for (auto n = Below(3); n-- > 0;) p.steps.push_back({ (StepKind)Below(3), AnyVal(m, f), AnyVal(m, f) });
                return p;
            }
        }
    }

    // Often one that can be right.
    Root AnyRoot(const Module &m, const Function &f) {
        Root r { (Root::How)Below(4) };
        if (r.how == Root::STATIC || r.how == Root::NOWHERE) return r;
        if (!m.globals.empty() && Below(2)) { r.function = Root::GLOBAL; r.storage = Index(m.globals.size()); return r; }
        if (!Below(3)) r.function = Index(m.functions.size());
        if (Below(2)) r.cls = Below(3) + 1; else r.storage = Index(f.storage.size());
        return r;
    }

    void Global(Module &m, Function &f) {
        auto g = Index(m.globals.size());
        auto &any = m.globals[Below(m.globals.size())];
        switch (Below(16)) {
            case 0:  f.storage.push_back(InRange(m.globals, g) ? m.StorageOf(g) : Storage { "::none", 0, L_GLOBAL, {}, {}, false, g }); break;
            case 1:  if (!f.storage.empty()) f.storage[Below(f.storage.size())].global = g; break;
            case 2:  if (!f.storage.empty()) f.storage[Below(f.storage.size())].kind = L_GLOBAL; break;
            case 3:  f.reaches.push_back(g); break;
            case 4:  if (!f.reaches.empty()) f.reaches.pop_back(); break;
            case 5:  any.let = !any.let; break;
            case 6:  any.constant = !any.constant; break;
            case 7:  any.type = Index(m.types.size()); break;
            case 8:  any.roots.push_back(AnyRoot(m, f)); break;
            case 9:  if (!any.data.empty()) any.data[Below(any.data.size())] = Below(2) ? gen() : 0; break;
            case 10: if (any.data.empty()) any.data.push_back(0); else any.data.pop_back(); break;
            case 11: m.globals.pop_back(); break;
            case 12: if (InRange(m.globals, g)) swap(any, m.globals[g]); break;
            case 13: f.starts = !f.starts; break;
            case 14: f.symbol = f.symbol.empty() ? "c" : ""; break;
            default: (Below(2) ? f.external : f.pure) = Below(2) != 0; break;
        }
    }

    void Damage(Module &m) {
        auto &f = m.functions[Below(m.functions.size())];
        vector<Block *> blocks;
        vector<Op *> ops;
        Collect(f.body, blocks, ops);
        auto &b = *blocks[Below(blocks.size())];
        Op none;
        auto &o = ops.empty() ? none : *ops[Below(ops.size())];
        auto Arg = [&]() -> Operand & {
            if (o.args.empty()) o.args.push_back(Any(m, f));
            return o.args[Below(o.args.size())];
        };
        // What has to do with globals, for as long as there are any.
        if (!m.globals.empty() && !Below(4)) return Global(m, f);
        switch (Below(36)) {
            case 0:  o.kind = (OpKind)Below(OP_COUNT_ + 1); break;
            case 1:  Arg() = Any(m, f); break;
            case 2:  o.args.push_back(Any(m, f)); break;
            case 3:  if (!o.args.empty()) o.args.pop_back(); break;
            case 4:  if (!b.ops.empty()) b.ops.erase(b.ops.begin() + Below(b.ops.size())); break;
            case 5:  if (b.ops.size() > 1) swap(b.ops[Below(b.ops.size())], b.ops[Below(b.ops.size())]); break;
            case 6:  { auto copy = o; b.ops.insert(b.ops.begin() + Below(b.ops.size() + 1), copy); break; }
            case 7:  o.label = Index(f.labels.size()); break;
            case 8:  o.callee = Index(m.functions.size()); break;
            case 9:  o.type = Index(m.types.size()); break;
            case 10: o.num = Index(3); break;
            case 11: o.blocks.push_back({}); break;
            case 12: if (!o.blocks.empty()) o.blocks.pop_back(); break;
            case 13: b.sink = Index(f.sinks.size()); break;
            case 14: b.binders.push_back(Index(f.values.size())); break;
            case 15: o.results.push_back(Index(f.values.size())); break;
            case 16: if (!f.values.empty()) f.values[Below(f.values.size())].type = Index(m.types.size()); break;
            case 17: if (!f.storage.empty()) f.storage[Below(f.storage.size())] = { "s", Index(m.types.size()), (StorageKind)Below(3) }; break;
            case 18: f.results.push_back(Index(m.types.size())); if (Below(4)) f.resultroots.emplace_back(); break;
            case 19: f.params.push_back(Index(f.values.size())); break;
            case 20: f.with.push_back(Index(f.storage.size())); break;
            case 21: if (!m.types.empty()) m.types[Below(m.types.size())] = { (TypeKind)Below(7), Below(2) != 0, 8, Index(m.types.size()), Below(3) }; break;
            case 22: if (!m.positions.empty()) m.positions[Below(m.positions.size())] = { Below(2), Below(3) - 1 }; break;
            case 23: if (!m.types.empty()) m.types.pop_back(); break;
            case 24: m.Slice(Below(m.types.size())); break;
            case 25: if (!f.storage.empty()) f.storage[Below(f.storage.size())].kind = (StorageKind)Below(5); break;
            case 26: if (!f.values.empty()) f.values.pop_back(); if (!f.storage.empty()) f.storage.pop_back(); break;
            case 27: {
                // A block goes into another function, or around one that it was in.
                auto moved = b;
                vector<Block *> into;
                Collect(m.functions[Below(m.functions.size())].body, into, ops);
                *into[Below(into.size())] = std::move(moved);
                break;
            }
            case 28:
                if (auto v = f.params.empty() ? -1 : f.params[Below(f.params.size())]; v >= 0 && v < (int)f.values.size()) {
                    f.values[v].roots = { AnyRoot(m, f) };
                    f.values[v].known = (Value::Known)Below(3);
                }
                break;
            case 29: if (!f.storage.empty()) (Below(2) ? f.storage[Below(f.storage.size())].roots : f.storage[Below(f.storage.size())].given).push_back(AnyRoot(m, f)); break;
            case 30: if (!f.resultroots.empty()) f.resultroots[Below(f.resultroots.size())].push_back(AnyRoot(m, f)); break;
            case 31: { auto &said = Below(3) ? Below(2) ? f.declared : f.returnsfrom : f.exported; said = !said; break; }
            case 33: f.mir = !f.mir; break;
            case 34: f.cycle = Below(4) - 1; break;
            case 32: f.leaves.push_back(Index(m.functions.size())); break;
            default: o.id = Index((size_t)f.nextop); break;
        }
    }
};

int main(int argc, char **argv) {
    if (argc < 3) return Known();
    auto fine = 0, all = 0;
    for (auto i = 2; i < argc; i++) {
        string text;
        if (!LoadFile(argv[i], text)) { fprintf(stderr, "cannot read %s\n", argv[i]); return 1; }
        auto good = ReadModule(text);
        for (auto n = 0; n < atoi(argv[1]); n++) {
            Random r { mt19937((unsigned)n) };
            auto m = good;
            for (auto k = r.Below(3); k >= 0; k--) r.Damage(m);
            auto s = Said(m);
            // What is right can be printed and read, is still right, and does
            // the same.
            if (s.empty()) {
                fine++;
                auto again = ReadModule(PrintModule(m));
                if (auto t = Said(again); !t.empty()) { printf("FAIL %s, seed %d:\n%s", argv[i], n, t.c_str()); return 1; }
                if (auto a = Ran(m), b = Ran(again); a != b) { printf("FAIL %s, seed %d:\n%sand\n%s", argv[i], n, a.c_str(), b.c_str()); return 1; }
                // Made into MIR it is right, too, and does the same, if it does not take too long.
                auto lowered = m;
                Lower(lowered);
                if (auto t = Said(lowered); !t.empty()) { printf("FAIL %s, seed %d, as MIR:\n%s", argv[i], n, t.c_str()); return 1; }
                Outcome::How how[2];
                auto Mask = [](string s) {
                    for (size_t at; (at = s.find(" free ")) != string::npos;) s.erase(at, s.find_first_not_of("0123456789", at + 6) - at);
                    for (size_t at; (at = s.find(" left !")) != string::npos;) s.erase(at, 5);
                    return s;
                };
                if (auto a = Ran(m, &how[0]), b = Ran(lowered, &how[1]); how[0] != Outcome::STOPPED && how[1] != Outcome::STOPPED && Mask(a) != Mask(b)) {
                    printf("FAIL %s, seed %d:\n%sand as MIR\n%s", argv[i], n, a.c_str(), b.c_str());
                    return 1;
                }
                // And references lead only where they were found to.
                if (auto a = Watched(m, [](auto &) {}, 20000); a.find("not found") != string::npos) { printf("FAIL %s, seed %d:\n%s\n", argv[i], n, a.c_str()); return 1; }
            }
            PrintModule(m, true);
            all++;
        }
    }
    printf("%d damaged, %d of them still right\n", all, fine);
}
