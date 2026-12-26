// Goose IR — the interpreter: runs a module that the verifier accepts, by the
// rules of ir/README.md. It is there to say what a program must do, so where it
// can choose between fast and checked, it checks. A broken rule that the text
// of the program does not show, a mistake, ends the run with a message of its
// own.
//
// It does not use the native stack for the program's calls and blocks. They are
// on stacks of its own, so an exit is what the README says it is: it leaves one
// block after another, each of which first runs its defers.
#pragma once

#include "plan.h"

namespace goose::hir {

struct Outcome {
    enum How {
        ENDED,                  // It returned, or `exit` was reached.
        FAILED,                 // The message is that of the program's failure.
        MISTAKE,                // The message says where the HIR breaks a rule.
        STOPPED,                // It took too many steps, or too much memory.
    } how = ENDED;
    bool exited = false;        // By `exit`, so nothing of the program runs after this.
    int64_t code = 0;           // Of the process.
    string message;
};

struct Interpreter {
    const Module &m;
    function<void(const string &)> print;       // Takes each line, with its end.
    static constexpr int64_t LARGE = (int64_t)1 << 24;      // Cells.
    int64_t steps = INT64_MAX;                  // How many operations it may take, and block ends.
    size_t calls = (size_t)1 << 20;             // How many calls may be active.

    Interpreter(const Module &_m, function<void(const string &)> _print) : m(_m), print(std::move(_print)) {}
    virtual ~Interpreter() {}

    // ---- What memory holds ----

    struct Object;

    // A number, a bool, a reference or a slice.
    struct Cell {
        uint64_t bits = 0;      // As in an immediate. Of a reference or slice, which cell of `to` is its first.
        int64_t len = 0;        // Of a slice: how many elements.
        Object *to = nullptr;
        uint64_t when = 0;      // Of a reference or slice: the time when it was made.
    };
    using Cells = vector<Cell>;

    // A data stack: the cells of what has a place on it, one behind the other, and
    // behind those what is being built. The top is where that ends, in bytes as in C.
    // The text of a `print` has one to itself, and so has a result that was put aside: that is
    // `other`. `waits`: a result that is on its way goes there, and nothing else until then.
    struct Stack { Cells cells; int64_t top = 0; vector<Object *> on; const char *other = nullptr; bool waits = false; };

    // Storage. An array lies in it with all its elements' cells in a row, those
    // of arrays in arrays too.
    struct Object {
        string name;
        TypeId type = NOTYPE;
        bool there = false, filled = false;
        bool text = false;      // That is written in the program.
        int global = -1;        // Which one it is.
        uint64_t born = 0;
        Cells cells;            // Unless it is on a stack.
        Stack *stack = nullptr;
        size_t start = 0;       // Which cell there is its first,
        int64_t base = 0;       // and which byte.
        Stack alone;            // That of a T[>..] in HIR.
        vector<uint64_t> added; // Of a T[>..]: the time when each element came.
        int open = 0;           // How many regions that build in it are open,
        int assigning = 0;      // how many of those are a `build assign`,
        int behind = 0;         // and how many a `build append` that has begun to write.
        int assigned = 0;       // How often a `build assign` of it has ended.
        const Roots *roots = nullptr;   // Those of what it holds,
        size_t frame = 0;       // in the frame with this index.
        size_t placed = 0;      // The frame that has given it its place on a stack.
        size_t depth = 0;       // How many blocks were active when it began, that which it ends with included. 0: it never ends.
    };

    // Goes up whenever storage begins or elements are added. So a reference can
    // tell the element that it was made for from a later one in its place.
    uint64_t now = 0;
    deque<Object> objects;
    Object never;               // Where the elements of a fixed-size array refer to before they are stored.
    vector<Object *> unused;
    map<string, Object> texts;
    deque<Object> globals;      // Module::globals.

    struct Spot { Object *o; int64_t at; TypeId type; uint64_t when; };

    // The elements of an array or slice.
    struct View { Object *o; int64_t at, len; TypeId elem; uint64_t when; };

    // ---- What is running ----

    // What a region has built.
    struct Building {
        OpKind kind;
        Cells cells;
        string text;
        Object *to = nullptr;   // Of init, assign and append,
        int nth = 0;            // and which of those open there this one is.
        bool begun = false;     // An append: something was written.
        int assigned = 0;       // An assign: how often one had ended when this one began.
        // In MIR: what it builds of a T[>..] is not in `cells`, but at the top of this stack.
        Stack *stack = nullptr;
        bool raised = false;    // It has begun.
        size_t start = 0;       // Of a result and of what is appended: which cell of the stack is its first,
        int64_t base = 0;       // and which byte.
        int64_t end = 0;        // Where the stack ended when it last wrote, or began.
        bool dropped = false;   // It has been given up.
    };

    // What a return has built of one of its results, in `cells` or on a stack. `was`: where it
    // lay last on the stack that it goes to.
    struct Result { Cells cells; Stack *stack = nullptr; size_t start = 0; int64_t base = 0, end = 0; bool there = false; int64_t was = -1; };

    // Where each value lies in a frame.
    struct Layout { vector<int64_t> at; int64_t cells = -1; };

    struct Frame {
        const Function *f;
        const Layout *layout;
        const Op *call;         // In the frame before.
        size_t body;            // Its block's place in `active`.
        Cells values;
        vector<Object *> storage;
        vector<Building *> sinks;
        vector<pair<int, Object *>> classes;    // What the parameters of each class lead into.
        size_t stack;           // The first in `stacks` that it may use.
        vector<char> may;       // Of each global, whether this function and all that have called it say that they touch it. If anybody asks.
        vector<int64_t> tops;   // Of the stack of each result, where the top was. In HIR there is none.
    };

    // An exit on its way: what it gives, and the block that it leaves last.
    struct Exit {
        OpKind kind;
        size_t to;
        Cells values;
        vector<Result> results; // Those that are built. The others are empty.
    };

    struct Active {
        const Block *block;
        const Op *op;           // That it is a block of, or nullptr for a function's body.
        size_t next;
        vector<const Op *> defers;
        vector<int> locals;
        unique_ptr<Exit> leaving;
        int64_t round;          // Of a loop.
        Building building;      // Of a region.
        vector<Result> results; // Of a return.
        unique_ptr<Exit> pending;   // Of a left block: the exit, which goes on after it.
        vector<Stack *> aside;      // Those that have the results of a `return … from`, if it says so.
    };

    // Used up to the numbers given: what is behind them is kept, since each has
    // vectors that can be used again.
    deque<Frame> frames;
    deque<Active> active;
    size_t nframes = 0, nactive = 0;
    Frame *fr = nullptr;        // The last.
    deque<Stack> stacks;        // Those that MIR numbers.
    const Op *op = nullptr;     // The current.
    int64_t copied = 0;         // How many elements `copy` and `move` have copied, and results that were moved.
    int64_t held = 0;           // The cells of all active calls: their values and arrays of a fixed size.

    vector<int64_t> sizes;      // In cells, of each type,
    vector<int64_t> bytes;      // and in bytes, as Module::RoomOf has it.
    vector<Layout> layouts;     // Of each function that was called.

    // ---- Ends ----

    struct Stop { Outcome outcome; };

    [[noreturn]] void Mistake(const string &message) {
        auto &f = *Whose();
        Problem p { f.name, op ? op->id : -1, op ? op->pos : f.pos, op ? OpText(m, f, *op) : "", message };
        throw Stop { { Outcome::MISTAKE, false, 0, ProblemText(m, p) } };
    }

    // A failure in a library file is reported where the program called it.
    [[noreturn]] void Fail(const string &message, bool placed = true) {
        if (placed && !CanAbort(m, *Whose(), *op)) Mistake(cat("it ends the program", UNSAID));
        auto pos = op->pos;
        for (auto i = nframes; --i > 0 && !frames[i].f->Entry() && pos >= 0 && m.files[m.positions[pos].file].library;) pos = frames[i].call->pos;
        auto s = cat("goose runtime error: ", message);
        if (placed && pos >= 0) Append(s, " (", m.files[m.positions[pos].file].name, ":", m.positions[pos].line, ")");
        throw Stop { { Outcome::FAILED, true, 1, s } };
    }

    [[noreturn]] void Limit(const string &message) { throw Stop { { Outcome::STOPPED, false, 0, message } }; }

    // A call is its caller's, also when its own frame is there.
    bool enters = false;        // Its own frame is there, and it has not begun.
    const Function *Whose() const { return (enters ? frames[nframes - 2] : *fr).f; }

    // ---- What the table says ----

    // Everything that an operation does here has to be in the table of operations (does.h), since
    // whoever changes a function goes by that.
    static constexpr const char *UNSAID = ", which the table does not say";
    static constexpr int LEVELS = 8;
    const Object *went[LEVELS] = {};    // What storage the current operation's place led to, by how many references. None has two.
    int inside = 0;                     // How many references text has been followed through.
    unordered_map<const Op *, vector<Access>> accesses;
    const Op *asked = nullptr;
    const vector<Access> *says = nullptr;

    void Went(int level, const Object *o) { if (level < LEVELS) went[level] = o; }

    bool Said(const Object *o, const Building *b, uint8_t does) {
        if (asked != op) {
            auto [it, fresh] = accesses.try_emplace(op);
            if (fresh) Accesses(m, *Whose(), *op, [&](const Access &a) { it->second.push_back(a); });
            asked = op;
            says = &it->second;
        }
        for (auto &a : *says) {
            if (inside && a.does & DEEP && !(does & ~(READS | LENGTH))) return true;
            if ((a.does & does) != does) continue;
            auto &arg = op->args[a.arg];
            if (auto s = get_if<SinkRef>(&arg)) { if (b && fr->sinks[s->id] == b) return true; }
            else if (b) continue;
            else if (auto l = get_if<StorageRef>(&arg)) { if (fr->storage[l->id] == o) return true; }
            else if (auto v = get_if<Val>(&arg)) { if (Slot(v->id)->to == o) return true; }
            else if (a.level >= LEVELS || went[a.level] == o) return true;
        }
        return false;
    }
    void Saw(const Object &o, uint8_t does, const char *what) {
        if (!Said(&o, nullptr, does)) Mistake(cat(what, " ", o.name, UNSAID));
        if (o.global >= 0) {
            if (m.globals[o.global].constant && does & ~(READS | DEEP | LENGTH | REFERS)) Mistake(cat(o.name, " is a constant"));
            if (asks && !fr->may[o.global]) Mistake(cat("nobody says that it gets to ", o.name));
        }
        Touched(o, does);
    }
    void Saw(const Building &b, uint8_t does, const char *what) { if (!Said(nullptr, &b, does)) Mistake(cat(what, " what it builds", UNSAID)); }
    // It rests on something that is not so.
    [[noreturn]] void Claimed(const string &message) { Mistake(Claims(m, *fr->f, *op) ? message : cat(message, UNSAID)); }

    // ---- Values ----

    const Type &Ty(TypeId t) const { return m.types[t]; }
    TypeId TypeOf(const Val &v) const { return v.Immediate() ? v.type : fr->f->values[v.id].type; }
    // Without going there.
    TypeId TypeOf(const Place &p) const {
        auto t = p.onvalue ? fr->f->values[p.base].type : fr->f->storage[p.base].type;
        for (size_t i = 0; i < p.steps.size(); i++) t = Ty(t).sub;
        return t;
    }
    Cell *Slot(int value) { return fr->values.data() + fr->layout->at[value]; }
    int64_t Num(const Val &v) { return (int64_t)(v.Immediate() ? v.bits : Slot(v.id)->bits); }
    int64_t Num(const Operand &o) { return Num(get<Val>(o)); }
    // A length that a check is given.
    int64_t Below(const Operand &o) {
        auto n = Num(o);
        if (n < 0) Claimed(cat("it claims that ", n, " is a length"));
        return n;
    }

    void Alive(const Cell &c) {
        if (c.to && (!c.to->there || c.to->born > c.when)) Mistake("the storage that it refers to has ended");
    }

    // The value's cells. No reference in it may be to storage that has ended.
    Cells Read(const Val &v) {
        if (v.Immediate()) return { { v.bits } };
        auto c = Slot(v.id);
        Cells cells { c, c + sizes[TypeOf(v)] };
        for (auto &c : cells) Alive(c);
        return cells;
    }
    Cells Read(const Operand &o) { return Read(get<Val>(o)); }

    void Set(int value, const Cell *c) { copy_n(c, sizes[fr->f->values[value].type], Slot(value)); Came(value); }
    void Set(int value, const Cell &c) { *Slot(value) = c; Came(value); }
    void SetNum(int value, uint64_t bits) { *Slot(value) = { m.Immediate(fr->f->values[value].type, bits).bits }; }

    // For who watches (leads.h): an operation has given a value, or found a place, or
    // a loop goes on to an element.
    virtual void Came(int) {}
    virtual void Reached(const Spot &) {}
    virtual void Over(const Spot &) {}
    virtual void Touched(const Object &, uint8_t) {}

    // ---- Places ----

    // Where the cells of storage begin, and those that count: not what is being built
    // behind a T[>..].
    static const Cell *Start(const Object &o) { return o.stack ? o.stack->cells.data() + o.start : o.cells.data(); }
    static Cell *Start(Object &o) { return const_cast<Cell *>(Start(as_const(o))); }
    size_t Count(const Object &o) const {
        return Ty(o.type).kind == T_GROW ? o.added.size() * (size_t)sizes[Ty(o.type).sub] : o.stack ? (size_t)sizes[o.type] : o.cells.size();
    }

    // The cells at a place, which has to be there and to have contents.
    Cell *At(const Spot &p) {
        auto &o = *p.o;
        if (!o.there || o.born > p.when) Mistake("the storage that it refers to has ended");
        if (o.assigning) Mistake(cat(o.name, " is being assigned to"));
        if (o.open && !o.filled && Ty(o.type).kind == T_FIXED) Mistake(cat(o.name, " is being built"));
        if (Ty(o.type).kind == T_GROW && Ty(p.type).kind != T_GROW) {
            auto size = (size_t)sizes[Ty(o.type).sub], i = (size_t)p.at / size;
            if (i >= o.added.size() || o.added[i] > p.when) Mistake("the element that it refers to has been removed");
            if (o.base + (int64_t)(i + 1) * bytes[Ty(o.type).sub] > o.stack->top) Mistake(cat("the top of its stack is below this element of ", o.name));
        }
        return Start(o) + p.at;
    }

    // Those, to be read.
    const Cell *Read(const Spot &p) {
        auto c = At(p);
        Saw(*p.o, READS, "it reads");
        for (int64_t i = 0; i < sizes[p.type]; i++) {
            if (c[i].to == &never) Mistake(cat("this part of ", p.o->name, " was never stored"));
            Alive(c[i]);
        }
        return c;
    }

    Spot Through(const Cell &c, TypeId t) { return { c.to, (int64_t)c.bits, Ty(t).sub, c.when }; }

    // None may have been removed. That is so if the last is still there, since
    // elements come and go at the end.
    View Elements(const Cell &slice, TypeId t) {
        Alive(slice);
        View v { slice.to, (int64_t)slice.bits, slice.len, Ty(t).sub, slice.when };
        if (v.len) At(Element(v, v.len - 1));
        return v;
    }
    View Elements(const Spot &p) {
        auto &t = Ty(p.type);
        if (t.kind == T_SLICE) return Elements(*Read(p), p.type);
        At(p);
        if (t.kind == T_FIXED) return { p.o, p.at, t.count, t.sub, p.when };
        Saw(*p.o, LENGTH, "it goes by the length of");
        return { p.o, 0, (int64_t)p.o->added.size(), t.sub, now };
    }
    View Elements(const Operand &o, bool parts = false) {
        auto v = get_if<Val>(&o);
        if (v) return Elements(*Slot(v->id), TypeOf(*v));
        auto at = Find(o, parts);
        auto all = Elements(at);
        if (Ty(at.type).kind == T_SLICE) Went(level + 1, all.o);
        return all;
    }

    // That of a slice can be asked for even if its elements have been removed.
    int64_t Length(const Operand &o) {
        if (auto v = get_if<Val>(&o)) return Read(*v)[0].len;
        auto at = Find(o);
        return Ty(at.type).kind == T_SLICE ? Read(at)->len : Elements(at).len;
    }

    Spot Element(const View &v, int64_t i) const { return { v.o, v.at + i * sizes[v.elem], v.elem, v.when }; }

    // `parts`: storage without contents may be used, if it is of a fixed size.
    // Its elements may be in any case.
    int level = 0;              // How many references it went through.
    Spot Find(const Operand &o, bool parts = false) {
        auto &p = get<Place>(o);
        size_t i = 0;
        Spot at;
        auto Index = [&](const View &v) {
            auto index = Num(p.steps[i].index), limit = Num(p.steps[i].limit);
            if (index < 0 || index >= limit) Claimed(cat("it claims that ", index, " is an index below ", limit));
            if (index >= v.len) Claimed(cat("there is no element ", index, ": the length is ", v.len));
            at = Element(v, index);
        };
        fill(begin(went), end(went), nullptr);
        if (!p.onvalue) {
            auto &o = *fr->storage[p.base];
            if (!o.filled && (p.steps.empty() ? !parts : o.global >= 0 || Ty(o.type).kind != T_FIXED)) Mistake(cat(o.name, " has no contents yet"));
            at = { &o, 0, o.type, now };
            level = 0;
            Went(0, &o);
        } else {
            auto t = fr->f->values[p.base].type;
            level = 1;
            Went(1, Slot(p.base)->to);
            if (p.steps[i].kind == S_DEREF) at = Through(*Slot(p.base), t); else Index(Elements(*Slot(p.base), t));
            i++;
        }
        for (; i < p.steps.size(); i++) {
            auto &t = Ty(at.type);
            if (p.steps[i].kind == S_DEREF) at = Through(*Read(at), at.type); else Index(Elements(at));
            if (t.kind == T_REF || t.kind == T_SLICE) Went(++level, at.o);
        }
        Reached(at);
        return at;
    }

    // ---- Roots ----

    // All text is taken for one storage.
    static bool Same(const Object *a, const Object *b) { return a == b || (a->text && b->text); }

    // Where one of a frame's roots is.
    Object *Rooted(const Root &r, const Frame &f) {
        if (r.function == Root::GLOBAL) return &globals[r.storage];
        if (!r.cls) return f.storage[r.storage];
        for (auto &[cls, o] : f.classes) if (cls == r.cls) return o;
        return nullptr;
    }

    // Whether a reference or slice leads to where one of a frame's roots says.
    bool Leads(const Cell &c, const Root &r, const Frame &f) {
        if (r.how == Root::STATIC || r.how == Root::NOWHERE) return r.how == Root::STATIC && c.to->text;
        auto o = Rooted(r, f);
        // Storage that is not there now does not end later than what is. A class
        // that nothing leads into has none, but text outlives any.
        if (!o) return r.how == Root::OUTLIVES && (!r.cls || c.to->text);
        return r.how == Root::IN ? Same(c.to, o) : c.to->depth <= o->depth;
    }

    // Each of the `n` cells that is a reference or slice has to lead to one of the
    // roots. Those are the ones of a function whose frame has the index given.
    // `what` and `name` say of what: they are only joined for a mistake.
    virtual void Check(const Roots &roots, size_t frame, const Cell *cells, size_t n, const char *what, const string &name) {
        for (size_t i = 0; i < n && !roots.empty(); i++) {
            auto &c = cells[i];
            if (!c.to || c.to == &never) continue;
            auto Fine = [&](const Root &r) {
                if (r.function < 0) return Leads(c, r, frames[frame]);
                // Which call of the other function is meant, is not known.
                for (auto j = nframes; j-- > 0;)
                    if (frames[j].f == &m.functions[r.function] && Leads(c, r, frames[j])) return true;
                return false;
            };
            if (none_of(roots.begin(), roots.end(), Fine)) Mistake(cat(what, name, " leads into ", c.to->name, ", which its roots do not say"));
        }
    }
    void Check(const Object &o, const Cells &cells) {
        if (o.roots) Check(*o.roots, o.frame, cells.data(), cells.size(), "what goes into ", o.name);
    }

    // Finds what the classes of a call's parameters are, and whether the roots of
    // these are right. A parameter with a class for its only root says what that
    // is. A class that only bounds parameters is what ends first of all that they
    // lead to.
    virtual void Classes() {
        auto &f = *fr->f;
        auto Each = [&](auto &&Do) {
            for (auto v : f.params) Do(f.values[v].roots, Slot(v), (size_t)sizes[f.values[v].type], "%", f.values[v].name);
            for (auto l : f.with) Do(f.storage[l].given, Start(*fr->storage[l]), Count(*fr->storage[l]), "@", f.storage[l].name);
        };
        auto &classes = fr->classes;
        classes.clear();
        for (auto sure : { true, false }) {
            auto known = classes.size();
            Each([&](const Roots &roots, const Cell *cells, size_t n, const char *, const string &) {
                if (!NamesClass(roots) || (roots[0].how == Root::IN) != sure) return;
                size_t at = 0;
                while (at < classes.size() && classes[at].first != roots[0].cls) at++;
                if (at < known) return;
                for (size_t i = 0; i < n; i++) {
                    if (!cells[i].to || cells[i].to == &never) continue;
                    if (at == classes.size()) classes.push_back({ roots[0].cls, cells[i].to });
                    auto &o = classes[at].second;
                    if (sure && !Same(o, cells[i].to)) Mistake(cat("class #", roots[0].cls, " is both ", o->name, " and ", cells[i].to->name));
                    if (cells[i].to->depth > o->depth) o = cells[i].to;
                }
            });
        }
        auto Fits = [&](const Roots &roots, const Cell *cells, size_t n, const char *sigil, const string &name) { Check(roots, nframes - 1, cells, n, sigil, name); };
        Each(Fits);
        for (auto l : f.with) Fits(f.storage[l].roots, Start(*fr->storage[l]), Count(*fr->storage[l]), "@", f.storage[l].name);
        for (auto v : f.params) for (auto w : f.params) {
            auto &a = f.values[v], &b = f.values[w];
            if (a.known != Value::DISTINCT || b.known != Value::DISTINCT || a.roots[0].cls >= b.roots[0].cls) continue;
            if (Slot(v)->to != &never && Same(Slot(v)->to, Slot(w)->to)) Mistake(cat("%", a.name, " and %", b.name, " are not distinct: both lead into ", Slot(v)->to->name));
        }
    }

    // ---- Storage ----

    Object *Begin(const Storage &storage) {
        if (unused.empty()) unused.push_back(&objects.emplace_back());
        auto o = unused.back();
        unused.pop_back();
        o->name = "@" + storage.name;
        o->type = storage.type;
        o->there = true;
        o->born = ++now;
        o->roots = &storage.roots;
        o->frame = nframes - 1;
        o->depth = nactive;
        o->global = -1;
        if (sizes[o->type] >= LARGE) Limit(cat(o->name, " is too large"));
        if (Ty(o->type).kind == T_FIXED) {
            o->cells.assign((size_t)sizes[o->type], { 0, 0, &never });
            held += sizes[o->type];
        } else if (Ty(o->type).kind == T_GROW && !fr->f->mir) {
            o->stack = &o->alone;
        }
        return o;
    }
    void End(Object *o) {
        if (o->stack && (o->stack != &o->alone || fr->f->mir)) Mistake(cat(o->name, " still has its place on a stack"));
        if (Ty(o->type).kind == T_FIXED) held -= sizes[o->type];
        o->there = o->filled = false;
        o->cells.clear();
        o->alone.cells.clear();
        o->alone.top = 0;
        o->added.clear();
        o->stack = nullptr;
        o->start = 0;
        o->base = 0;
        unused.push_back(o);
    }

    // ---- Data stacks ----

    vector<Plan::Of> planned;   // If all of the program is MIR.
    int64_t most = 0;           // How many stacks it needs at once.

    // Where the elements of a T[>..] that count end, or the room of a T[n].
    int64_t EndOf(const Object &o) const { return o.base + (Ty(o.type).kind == T_GROW ? (int64_t)o.added.size() * bytes[Ty(o.type).sub] : bytes[o.type]); }

    // One that something takes.
    Stack &Free(size_t number) {
        auto at = fr->stack + number;
        // What the C and the interpreter go by has to be the same.
        if (!planned.empty() && (number >= (size_t)planned[fr->f - m.functions.data()].stacks || at >= (size_t)most)) Mistake("nobody planned that it needs this data stack");
        if (at > (size_t)LARGE) Limit("too many data stacks");
        while (stacks.size() <= at) stacks.emplace_back();
        auto &s = stacks[at];
        if (!s.on.empty()) Mistake(cat(s.on.back()->name, " has its place on this stack"));
        if (s.other) Mistake(cat(s.other, " is on this stack"));
        return s;
    }

    void Take(Object &o, Stack &s) {
        if (o.stack) Mistake(cat(o.name, " has its place already"));
        if (s.top % m.RoomOf(o.type).align) Mistake(cat(o.name, " would not be aligned"));
        o.stack = &s;
        o.placed = nframes - 1;
        o.start = s.cells.size();
        o.base = s.top;
        s.on.push_back(&o);
        Saw(o, EMPTIES, "it begins");
        if (Ty(o.type).kind != T_FIXED) return;
        if (s.cells.size() + sizes[o.type] > (size_t)LARGE) Limit("a data stack is too large");
        o.cells.clear();
        s.cells.resize(o.start + sizes[o.type], { 0, 0, &never, 0 });
        s.top += bytes[o.type];
    }
    // `keep`: what is in it stays where it is.
    void Give(Object &o, bool keep = false) {
        if (!o.stack) Mistake(cat(o.name, " has no place on a stack"));
        if (o.open && Ty(o.type).kind != T_FIXED) Mistake(cat(o.name, " is still being built"));
        auto &s = Behind(o, true);
        Saw(o, EMPTIES, "it ends");
        if (!keep) {
            s.cells.resize(o.start);
            s.top = o.base;
        }
        s.on.pop_back();
        o.stack = nullptr;
        o.born = ++now;             // What refers to it was made for what has ended.
        o.filled = false;
        o.added.clear();
    }

    // The stack of an array of which the end is to change. `whole`: nothing is being built
    // behind it.
    Stack &Behind(Object &o, bool whole) {
        if (!o.stack) Mistake(cat(o.name, " has no place on a stack"));
        auto &s = *o.stack;
        if (&s != &o.alone && s.on.back() != &o) Mistake(cat(s.on.back()->name, " lies behind ", o.name));
        if (s.top < EndOf(o)) Mistake(cat("the top of its stack is within ", o.name));
        if (whole && s.top > EndOf(o)) Mistake(cat("elements are being built behind ", o.name));
        return s;
    }

    // One of a fixed size that had its place on a stack has no cells after that.
    void Placed(const Object &o) {
        if (Ty(o.type).kind == T_FIXED && !o.stack && (int64_t)o.cells.size() != sizes[o.type]) Mistake(cat(o.name, " has no place on a stack"));
    }

    void Extend(Cells &to, const Cell *from, size_t n) {
        if (to.size() + n > (size_t)LARGE) Limit("an array is too large");
        to.insert(to.end(), from, from + n);
    }

    // Puts elements at the top.
    void Raise(Stack &s, TypeId elem, const Cells &cells) {
        if (s.waits && !cells.empty()) Mistake("a result that is on its way waits on this stack");
        Extend(s.cells, cells.data(), cells.size());
        s.top += (int64_t)cells.size() / sizes[elem] * bytes[elem];
    }
    // Those from the end of a T[>..] up to the top count from now on.
    void Publish(Object &o) {
        auto &s = Behind(o, false);
        auto elem = Ty(o.type).sub;
        if ((s.top - o.base) % bytes[elem]) Mistake(cat("the top is not at the end of an element of ", o.name));
        auto n = (size_t)((s.top - o.base) / bytes[elem]);
        if (o.start + n * (size_t)sizes[elem] != s.cells.size()) Mistake(cat("what lies behind ", o.name, " are not all elements of it"));
        Saw(o, LONGER, "it adds to");
        Check(o, Cells { Start(o) + Count(o), s.cells.data() + s.cells.size() });
        o.added.resize(n, ++now);
    }

    // Adds elements to a T[>..].
    void Add(Object &o, const Cells &cells) {
        Raise(Behind(o, true), Ty(o.type).sub, cells);
        Publish(o);
    }
    // Leaves only the first n.
    void Cut(Object &o, size_t n) {
        auto &s = Behind(o, true);
        Saw(o, SHORTER, "it takes elements from");
        o.added.resize(n);
        s.top = EndOf(o);
        s.cells.resize(o.start + Count(o));
    }

    // What is written in the program is there as long as it runs, once.
    Object *Written(const string &text, TypeId byte) {
        auto &o = texts[text];
        if (!o.there) {
            o.name = "text";
            o.type = byte;
            o.there = o.filled = o.text = true;
            for (auto c : text) o.cells.push_back({ (uint8_t)c });
        }
        return &o;
    }

    // The array at a place, whose length is to change.
    Object &Resized(const Operand &place) {
        auto p = Find(place);
        At(p);
        if (p.o->behind) Mistake(cat("elements are being built behind ", p.o->name));
        return *p.o;
    }

    // ---- Text ----

    static void Bytes(string &s, const string &bytes, bool quoted) {
        if (!quoted) { s += bytes; return; }
        s += '"';
        for (auto c : bytes) {
            switch (c) {
                case '"':  s += "\\\""; break;
                case '\\': s += "\\\\"; break;
                case '\n': s += "\\n"; break;
                case '\r': s += "\\r"; break;
                case '\t': s += "\\t"; break;
                default:   s += c;
            }
        }
        s += '"';
    }

    // `n` elements, of which `cell` gives the first cell of each.
    template<typename F> void Text(string &s, TypeId elem, int64_t n, bool inside, F cell) {
        if (Ty(elem).kind == T_INT && Ty(elem).bits == 8 && !Ty(elem).sign) {
            string bytes;
            for (int64_t i = 0; i < n; i++) bytes += (char)cell(i)->bits;
            Bytes(s, bytes, inside);
            return;
        }
        s += '[';
        for (int64_t i = 0; i < n; i++) {
            if (s.size() > (size_t)LARGE) Limit("a line of text is too long");
            if (i) s += ", ";
            Text(s, elem, cell(i), true);
        }
        s += ']';
    }
    void Text(string &s, const View &v, bool inside) {
        Text(s, v.elem, v.len, inside, [&](int64_t i) { return Read(Element(v, i)); });
    }
    void Text(string &s, const Spot &p, bool inside) {
        if (Ty(p.type).kind == T_GROW) Text(s, Elements(p), inside); else Text(s, p.type, Read(p), inside);
    }
    void Text(string &s, TypeId t, const Cell *c, bool inside) {
        auto &ty = Ty(t);
        switch (ty.kind) {
            case T_BOOL:  s += c->bits ? "true" : "false"; break;
            case T_INT:   if (ty.sign) Append(s, (int64_t)c->bits); else Append(s, c->bits); break;
            case T_FIXED: Text(s, ty.sub, ty.count, inside, [&](int64_t i) { return c + i * sizes[ty.sub]; }); break;
            case T_SLICE: this->inside++; Text(s, Elements(*c, t), inside); this->inside--; break;
            case T_REF:   this->inside++; Text(s, Through(*c, t), inside); this->inside--; break;
            case T_GROW:  break;
        }
    }
    string Number(int64_t bits, TypeId t) {
        string s;
        Cell c { (uint64_t)bits };
        Text(s, t, &c, false);
        return s;
    }

    // ---- Integers ----

    // The result of an operation that aborts if it overflows, in a debug build.
    void Overflows(const Op &o, uint64_t r, bool over) {
        if (over && m.debug) {
            auto t = TypeOf(get<Val>(o.args[0]));
            auto a = Number(Num(o.args[0]), t), type = TypeText(m, t);
            auto sign = o.kind == OP_ADD ? "+" : o.kind == OP_SUB ? "-" : o.kind == OP_MUL ? "*" : "/";
            Fail(o.kind == OP_NEG ? cat("integer overflow (debug): -(", a, ") at ", type)
                                  : cat("integer overflow (debug): ", a, " ", sign, " ", Number(Num(o.args[1]), t), " at ", type));
        }
        SetNum(o.results[0], r);
    }

    void Arithmetic(const Op &o) {
        auto t = TypeOf(get<Val>(o.args[0]));
        auto &ty = Ty(t);
        auto a = Num(o.args[0]), b = o.args.size() > 1 ? Num(o.args[1]) : 0;
        auto ua = (uint64_t)a, ub = (uint64_t)b;
        auto wide = ty.bits == 64;
        // In a narrower type the result is right in 64 bits, and only has to fit.
        auto Fits = [&](uint64_t r) { return m.Immediate(t, r).bits == r; };
        auto Signed = [&](uint64_t r, bool over) { Overflows(o, r, ty.sign && (wide ? over : !Fits(r))); };
        switch (o.kind) {
            case OP_ADD: {
                auto r = (int64_t)(ua + ub);
                Signed((uint64_t)r, ((a ^ r) & (b ^ r)) < 0);
                break;
            }
            case OP_SUB: {
                auto r = (int64_t)(ua - ub);
                Signed((uint64_t)r, ((a ^ b) & (a ^ r)) < 0);
                break;
            }
            case OP_NEG:
                Signed(0 - ua, a == INT64_MIN);
                break;
            case OP_MUL: {
                auto r = (int64_t)(ua * ub);
                Signed((uint64_t)r, a == -1 ? b == INT64_MIN : a && r / a != b);
                break;
            }
            case OP_DIV:
                if (!b) Claimed("it divides by 0");
                if (!ty.sign) SetNum(o.results[0], ua / ub);
                else if (wide && a == INT64_MIN && b == -1) Fail("integer overflow in division");
                else Signed((uint64_t)(a / b), false);
                break;
            case OP_MOD: {
                if (!b) Claimed("it divides by 0");
                if (!ty.sign) { SetNum(o.results[0], ua % ub); break; }
                auto r = b == -1 ? 0 : a % b;
                SetNum(o.results[0], r >= 0 ? (uint64_t)r : b < 0 ? (uint64_t)r - ub : (uint64_t)r + ub);
                break;
            }
            case OP_AND: SetNum(o.results[0], ua & ub); break;
            case OP_OR:  SetNum(o.results[0], ua | ub); break;
            case OP_XOR: SetNum(o.results[0], ua ^ ub); break;
            case OP_INV: SetNum(o.results[0], ~ua); break;
            case OP_NOT: SetNum(o.results[0], !a); break;
            case OP_SHL: SetNum(o.results[0], ua << (b & (ty.bits - 1))); break;
            case OP_SHR: b &= ty.bits - 1; SetNum(o.results[0], ty.sign ? (uint64_t)(a >> b) : ua >> b); break;
            case OP_LT:  SetNum(o.results[0], ty.sign ? a < b : ua < ub); break;
            case OP_LE:  SetNum(o.results[0], ty.sign ? a <= b : ua <= ub); break;
            case OP_GT:  SetNum(o.results[0], ty.sign ? a > b : ua > ub); break;
            case OP_GE:  SetNum(o.results[0], ty.sign ? a >= b : ua >= ub); break;
            case OP_CONV:
            case OP_WRAP: {
                auto r = m.Immediate(o.type, ua).bits;
                auto same = r == ua && (ty.sign == Ty(o.type).sign || a >= 0);
                if (o.kind == OP_CONV && m.debug && !same)
                    Fail(cat("as conversion out of range (debug): ", Number(a, t), " as ", TypeText(m, o.type)));
                SetNum(o.results[0], r);
                break;
            }
            default: break;
        }
    }

    // ---- Calls and blocks ----

    Active &Enter(const Block &b, const Op *of) {
        if (nactive == active.size()) active.emplace_back();
        auto &a = active[nactive++];
        a.block = &b;
        a.op = of;
        a.next = 0;
        a.round = 0;
        a.building.cells.clear();
        a.building.text.clear();
        a.building.to = nullptr;
        a.building.stack = nullptr;
        a.building.start = 0;
        a.building.base = 0;
        a.building.begun = a.building.raised = a.building.dropped = false;
        a.results.clear();
        a.pending.reset();
        a.aside.clear();
        if (b.sink >= 0) fr->sinks[b.sink] = &a.building;
        return a;
    }

    void Push(const Function &f, const Op *call) {
        // Recursion without end, or as good as that. A few large arrays are none.
        if (nframes == calls || (nframes > 1000 && held > 2 * LARGE)) Fail("native call stack overflow", false);
        auto &layout = layouts[&f - m.functions.data()];
        if (layout.cells < 0) {
            layout.cells = 0;
            for (auto &v : f.values) {
                layout.at.push_back(layout.cells);
                // Those that a pass has left behind may have any type.
                if (v.type >= 0 && (size_t)v.type < sizes.size()) layout.cells += sizes[v.type];
                if (layout.cells > LARGE) Limit(cat("the values of ", f.name, " are too large"));
            }
        }
        if (nframes == frames.size()) frames.emplace_back();
        fr = &frames[nframes++];
        fr->f = &f;
        fr->layout = &layout;
        fr->call = call;
        fr->body = nactive;
        fr->stack = nframes > 1 ? frames[nframes - 2].stack + (size_t)max(call->num, 0) : 0;
        fr->values.assign((size_t)layout.cells, {});
        held += layout.cells;
        fr->storage.assign(f.storage.size(), nullptr);
        fr->sinks.assign(f.sinks.size(), nullptr);
        if (globals.empty()) return;
        for (size_t i = 0; i < f.storage.size(); i++) if (f.storage[i].kind == L_GLOBAL) fr->storage[i] = &globals[f.storage[i].global];
        if (!asks) return;
        fr->may.assign(globals.size(), false);
        for (auto &s : f.storage) if (s.kind == L_GLOBAL) fr->may[s.global] = true;
        for (auto g : f.reaches) fr->may[g] = true;
        for (size_t i = 0; i < globals.size() && nframes > 1; i++) fr->may[i] &= frames[nframes - 2].may[i];
    }
    bool asks = false;          // Whether functions have to say which globals they get to. In a part of a program nobody knows.

    void Call(const Op &o) {
        auto &f = m.functions[o.callee];
        if (f.declared) Limit(cat("it calls ", f.name, f.external ? ", which is in C" : ", which has no body here"));
        vector<Cells> values;
        vector<Object *> storage;
        for (auto &a : o.args) {
            if (auto v = get_if<Val>(&a)) values.push_back(Read(*v));
            else if (auto l = get_if<StorageRef>(&a)) storage.push_back(fr->storage[l->id]);
            else Writes(get<SinkRef>(a));
        }
        for (size_t i = 0; i < storage.size(); i++) {
            auto &s = *storage[i];
            if (s.assigning) Mistake(cat(s.name, " is being assigned to"));
            if (f.storage[f.with[i]].kind != L_OWNED) continue;
            if (s.open) Mistake(cat(s.name, " is handed over in a region that builds in it"));
            Saw(s, EMPTIES, "it hands over");
            s.born = ++now;
            s.roots = &f.storage[f.with[i]].roots;
            s.frame = nframes;
            s.depth = nactive + 1;
        }
        vector<int64_t> tops;
        for (auto &a : o.args) if (auto s = get_if<SinkRef>(&a)) tops.push_back(fr->sinks[s->id]->stack ? fr->sinks[s->id]->stack->top : 0);
        Push(f, &o);
        enters = true;
        fr->tops = std::move(tops);
        for (size_t i = 0; i < values.size(); i++) copy(values[i].begin(), values[i].end(), Slot(f.params[i]));
        for (size_t i = 0; i < storage.size(); i++) fr->storage[f.with[i]] = storage[i];
        Classes();
        enters = false;
        Enter(f.body, nullptr);
    }

    // Whether a region can still give its target what it builds.
    void Replaced(const Building &b) {
        if (b.to) Placed(*b.to);
        if (b.kind == OP_BUILD_INIT && b.to->filled) Mistake(cat(b.to->name, " has contents already"));
        if (b.kind == OP_BUILD_ASSIGN && b.to->assigned != b.assigned) Mistake(cat("a region further in has assigned to ", b.to->name));
    }

    // The region that a sink belongs to, to be written to.
    Building &Writes(const SinkRef &sink) {
        auto &b = *fr->sinks[sink.id];
        Saw(b, LONGER, "it adds to");
        if (b.dropped) Mistake("what it builds has been given up");
        if (b.to && b.to->open != b.nth) Mistake(cat("a region further in builds in ", b.to->name));
        Replaced(b);
        if (b.kind == OP_BUILD_APPEND && !exchange(b.begun, true)) b.to->behind++;
        if (b.stack && b.to && !exchange(b.raised, true)) {
            auto &s = Behind(*b.to, true);
            b.start = s.cells.size();
            b.base = b.end = s.top;
        }
        return b;
    }
    // Nothing else may have changed the stack that a region writes to since it did so last.
    void Undisturbed(const Building &b) {
        if (b.stack && b.kind != OP_PRINT && (!b.to || b.raised) && b.stack->top != b.end) Mistake("its stack does not end any more where this region has written last");
    }
    void Put(Building &b, TypeId elem, const Cells &cells) {
        Undisturbed(b);
        if (!b.stack) { Extend(b.cells, cells.data(), cells.size()); return; }
        Raise(*b.stack, elem, cells);
        b.end = b.stack->top;
    }

    static bool Returns(const Op *o) { return o && (o->kind == OP_RETURN || o->kind == OP_RETURN_FROM); }

    // The return that a `build result` in this block, or in one before it, belongs to.
    Active &Returning(size_t i) {
        while (!Returns(active[i].op)) i--;
        return active[i];
    }
    Active &Returning() { return Returning(nactive - 1); }

    // Which of its results that grow this is.
    size_t Nth(const Function &f, int result) const {
        return (size_t)count_if(f.results.begin(), f.results.begin() + result, [&](auto t) { return Ty(t).kind == T_GROW; });
    }

    // The data stack on which the caller of a frame wants a result. There is none if that is HIR.
    Stack *Wanted(size_t frame, int result) {
        auto call = frames[frame].call;
        if (!call) return nullptr;
        auto &f = *frames[frame].f;
        return frames[frame - 1].sinks[get<SinkRef>(call->args[f.params.size() + f.with.size() + Nth(f, result)]).id]->stack;
    }
    // On the way there, an array of this function's own cannot be below it.
    Stack *Wanted(int result) {
        auto s = Wanted(nframes - 1, result);
        if (s && !s->on.empty() && s->on.back()->placed == nframes - 1) Mistake(cat(s->on.back()->name, " has its place on this stack"));
        return s;
    }

    // The frame of the function with this number that is called last.
    size_t Last(int function) const {
        auto i = nframes - 1;
        while (frames[i].f != &m.functions[function]) i--;
        return i;
    }
    // That which an exit goes to.
    size_t Last(const Exit &exit) const {
        auto i = nframes - 1;
        while (frames[i].body != exit.to) i--;
        return i;
    }

    // The return that a sink's region builds a result of, and which one.
    struct Builds { const Op *ret; int num; };
    map<const Function *, vector<Builds>> builders;
    Builds Builder(int sink) {
        auto &all = builders[fr->f];
        if (all.empty()) {
            all.assign(fr->f->sinks.size(), { nullptr, -1 });
            auto Walk = [&](auto &self, const Block &b, const Op *ret) -> void {
                for (auto &o : b.ops) {
                    if (o.kind == OP_BUILD_RESULT && ret) all[o.blocks[0].sink] = { ret, o.num };
                    for (auto &inner : o.blocks) self(self, inner, o.kind == OP_RETURN || o.kind == OP_RETURN_FROM ? &o : ret);
                }
            };
            Walk(Walk, fr->f->body, nullptr);
        }
        return all[sink];
    }

    static void Lower(Stack &s, size_t start, int64_t base) {
        s.cells.resize(start);
        s.top = base;
    }

    // Whether both build the same. Of a result, that is so if they are of the same return.
    static bool SameTarget(const Active &a, const Active &b) {
        return a.op && b.op && a.op->kind == b.op->kind && Info(a.op->kind).Has('R') && a.op->kind != OP_PRINT && a.op->num == b.op->num && a.building.to == b.building.to;
    }

    // Gives up what a region has built so far, or the result that it has built.
    void Drop(int sink) {
        for (auto i = nactive; i-- > fr->body;) {
            auto &a = active[i];
            if (a.block->sink != sink) continue;
            auto &b = a.building;
            Saw(b, SHORTER, "it gives up");
            if (b.dropped) Mistake("it has been given up already");
            for (auto j = i + 1; j < nactive && !(b.kind == OP_BUILD_RESULT && Returns(active[j].op)); j++)
                if (SameTarget(active[j], a) && !active[j].building.dropped) Mistake("a region in it has taken its place");
            if (b.to && Ty(b.to->type).kind == T_FIXED) Mistake("an array of a fixed size is not given up");
            // One of the others can have been replaced by one in it that has reached its end.
            if (b.kind == OP_BUILD_APPEND || b.kind == OP_BUILD_RESULT) Undisturbed(b);
            if (b.kind == OP_PRINT) b.stack->other = nullptr;
            else if (b.kind == OP_BUILD_APPEND) { if (b.raised) Lower(*b.stack, b.start, b.base); }
            else if (b.to) Lower(Behind(*b.to, false), b.to->start + Count(*b.to), EndOf(*b.to));
            else if (b.stack) Lower(*b.stack, b.start, b.base);
            Close(*a.op, b);
            b.dropped = true;
            return;
        }
        auto [ret, num] = Builder(sink);
        for (auto i = nactive; i-- > fr->body;) {
            if (!ret || active[i].op != ret) continue;
            auto r = exchange(active[i].results[num], {});
            if (!r.there) break;
            if (!(DoesTo(*op, 0) & SHORTER)) Mistake(cat("it gives up a result", UNSAID));
            if (!r.stack) return;
            if (r.end != r.stack->top) Mistake(cat("something lies behind result ", num));
            Lower(*r.stack, r.start, r.base);
            return;
        }
        Mistake("there is nothing to give up");
    }

    // What a region begins that takes the place of the ones around it, what these have built
    // behind the array is not needed any more. That is so only as long as no exit can give up
    // this region and go on in one of those.
    void Instead(Object &o) {
        if (!fr->f->mir || !o.open || Ty(o.type).kind != T_GROW) return;
        auto &s = Behind(o, false);
        auto i = nactive;
        while (i-- && !(active[i].building.to == &o && active[i].building.raised && !active[i].building.dropped)) {}
        if (s.top != (i < nactive ? active[i].building.end : EndOf(o))) Mistake(cat("something else lies behind ", o.name));
        s.top = EndOf(o);
        s.cells.resize(o.start + Count(o));
    }

    void Region(const Op &o) {
        Object *to = nullptr;
        if (o.kind == OP_BUILD_INIT) {
            to = fr->storage[get<StorageRef>(o.args[0]).id];
            Saw(*to, WRITES, "it changes");
            if (to->filled) Mistake(cat(to->name, " has contents already"));
            Instead(*to);
        } else if (o.kind == OP_BUILD_APPEND) {
            to = &Resized(o.args[0]);
        } else if (o.kind == OP_BUILD_ASSIGN) {
            // One further in is the only use that there may be of it.
            auto p = Find(o.args[0]);
            auto open = exchange(p.o->assigning, 0);
            to = &Resized(o.args[0]);
            Saw(*to, WRITES, "it changes");
            Instead(*to);
            Cut(*to, 0);
            to->assigning = open + 1;
        }
        auto &b = Enter(o.blocks[0], &o).building;
        b.kind = o.kind;
        b.to = to;
        if (o.kind == OP_PRINT && fr->f->mir) (b.stack = &Free((size_t)o.num))->other = "a line of text";
        if (o.kind == OP_BUILD_RESULT && fr->f->mir) {
            auto &ret = Returning();
            auto here = ret.op->kind == OP_RETURN;
            if (here) b.stack = Wanted(o.num);
            else if (ret.aside.empty()) b.stack = Wanted(Last(ret.op->callee), o.num);
            else b.stack = ret.aside[Nth(m.functions[ret.op->callee], o.num)];
            if (!b.stack) return;
            b.start = b.stack->cells.size();
            b.base = b.stack->top;
            // It takes the place of one around it here, too. But a return further out builds its
            // own in the same place, while that of a `return … from` is behind all others.
            auto found = false, further = false;
            for (auto i = nactive - 1; i-- > fr->body;) {
                auto &a = active[i];
                further |= &a == &ret;
                auto same = a.op && a.op->kind == o.kind && a.op->num == o.num && !a.building.dropped;
                if (!further) {
                    if (same && !exchange(found, true)) {
                        Undisturbed(a.building);
                        Lower(*b.stack, b.start = a.building.start, b.base = a.building.base);
                    }
                } else if (here && &a != &ret && (same ? Returning(i).op->kind == OP_RETURN : a.op && a.op->kind == OP_RETURN && a.results[o.num].there)) {
                    Mistake(cat("the return around it has not given up its result ", o.num));
                }
            }
            b.end = b.base;
        }
        if (!to) return;
        b.nth = ++to->open;
        b.assigned = to->assigned;
        if (fr->f->mir && Ty(to->type).kind == T_GROW) b.stack = &Behind(*to, true);
    }

    // The block that an exit goes to: that of the operation with the label.
    size_t Labelled(int label) const {
        auto i = nactive - 1;
        while (!active[i].op || active[i].op->label != label) i--;
        return i;
    }

    void Leave(OpKind kind, size_t to, Cells values, vector<Result> results = {}) {
        active[nactive - 1].leaving = make_unique<Exit>(Exit { kind, to, std::move(values), std::move(results) });
    }

    // The results of a `return … from` are on their way, and something is done first. That may
    // not need the room behind the tops of the stacks that they go to, unless they were put aside.
    void Wait(const Exit &exit, bool waits) {
        auto to = Last(exit);
        for (size_t i = 0; i < exit.results.size(); i++)
            if (exit.results[i].there) if (auto s = Wanted(to, (int)i)) s->waits = waits;
    }
    // Takes one off its stack.
    void Off(Result &r) {
        if (!r.stack) return;
        if (r.end != r.stack->top) Mistake("something lies behind a result");
        r.cells.assign(r.stack->cells.begin() + r.start, r.stack->cells.end());
        Lower(*r.stack, r.start, r.base);
        r.stack = nullptr;
    }
    // All that is to be done has been done. They are where their stacks end now.
    void Leave(Active &a) {
        if (!a.pending) Mistake("nothing is being left");
        Wait(*a.pending, false);
        auto to = Last(*a.pending);
        for (size_t i = 0; i < a.pending->results.size(); i++) {
            auto &r = a.pending->results[i];
            if (!r.there) continue;
            Off(r);
            auto s = Wanted(to, (int)i);
            if (s && r.was != s->top) copied += (int64_t)r.cells.size() / sizes[Ty(frames[to].f->results[i]).sub];
            r.was = s ? s->top : -1;
        }
        for (auto s : a.aside) s->other = nullptr;
        a.aside.clear();
        a.leaving = std::move(a.pending);
    }
    // Puts them there that a call has brought.
    void PutAside(Active &a, size_t first) {
        auto &f = a.pending ? *frames[Last(*a.pending)].f : m.functions[a.op->callee];
        for (size_t i = 0; i < f.results.size(); i++) {
            if (Ty(f.results[i]).kind != T_GROW) continue;
            auto &s = Free(first++);
            s.other = "a result that was put aside";
            a.aside.push_back(&s);
            if (!a.pending) continue;
            auto &r = a.pending->results[i];
            r.stack = &s;
            r.start = s.cells.size();
            r.base = s.top;
            r.was = -1;
            auto elem = Ty(f.results[i]).sub;
            copied += (int64_t)r.cells.size() / sizes[elem];
            Raise(s, elem, r.cells);
            r.end = s.top;
        }
        if (a.pending) Wait(*a.pending, false);
    }

    void Return(const Op &o, Cells values, vector<Result> results = {}, vector<Stack *> aside = {}) {
        auto i = o.kind == OP_RETURN_FROM ? Last(o.callee) : nframes - 1;
        auto &f = *frames[i].f;
        auto value = values.data();
        for (size_t j = 0; j < f.results.size(); j++) {
            if (Ty(f.results[j]).kind == T_GROW) {
                auto &r = results[j];
                if (!r.there) Mistake(cat("result ", j, " is not there"));
                auto &cells = r.stack ? r.stack->cells : r.cells;
                Check(f.resultroots[j], i, cells.data() + r.start, cells.size() - r.start, "result ", to_string(j));
            } else {
                Check(f.resultroots[j], i, value, (size_t)sizes[f.results[j]], "result ", to_string(j));
                value += sizes[f.results[j]];
            }
        }
        auto left = LeftBlock(o);
        if (!left) return Leave(OP_RETURN, frames[i].body, std::move(values), std::move(results));
        for (size_t j = 0; j < results.size() && aside.empty(); j++)
            if (auto &r = results[j]; r.stack) {
                r.was = r.base;
                Off(r);
            }
        auto &a = Enter(*left, &o);
        a.pending = make_unique<Exit>(Exit { OP_RETURN, frames[i].body, std::move(values), std::move(results) });
        a.aside = std::move(aside);
        if (a.aside.empty()) Wait(*a.pending, true);
    }

    Cells Given(const Op &o) {
        Cells all;
        for (auto &a : o.args) {
            auto c = Read(a);
            all.insert(all.end(), c.begin(), c.end());
        }
        return all;
    }
    void Give(const vector<int> &results, const Cells &given) {
        auto c = given.data();
        for (auto v : results) {
            Set(v, c);
            c += sizes[fr->f->values[v].type];
        }
    }

    // Begins the next iteration of a loop, or ends it.
    void Round(Active &a) {
        auto &o = *a.op;
        a.next = 0;
        auto &binders = a.block->binders;
        if (o.kind == OP_COUNT) {
            auto lo = Num(o.args[0]), hi = Num(o.args[1]);
            auto sign = Ty(TypeOf(get<Val>(o.args[0]))).sign;
            auto at = (int64_t)((uint64_t)lo + (uint64_t)a.round);
            if (sign ? at >= hi : (uint64_t)at >= (uint64_t)hi) { nactive--; return; }
            SetNum(binders[0], (uint64_t)at);
        } else if (o.kind != OP_LOOP) {
            // How long a T[k] is, its type says. The way there is taken before the first one, and not once more after the last.
            auto p = get_if<Place>(&o.args[0]);
            auto &t = Ty(p ? TypeOf(*p) : TypeOf(get<Val>(o.args[0])));
            if (a.round >= (t.kind == T_FIXED && a.round ? t.count : Length(o.args[0]))) { nactive--; return; }
            auto e = Element(Elements(o.args[0]), a.round);
            At(e);
            Over(e);
            if (o.kind == OP_FOR) {
                Set(binders[0], Read(e));
            } else {
                Saw(*e.o, REFERS, "it refers to");
                Set(binders[0], Cell { (uint64_t)e.at, 0, e.o, now });
            }
            if (binders.size() > 1) SetNum(binders[1], (uint64_t)a.round);
        }
        a.round++;
    }

    // A region ends, or is left.
    static void Close(const Op &o, const Building &b) {
        if (b.dropped) return;
        if (b.to) b.to->open--;
        if (o.kind == OP_BUILD_ASSIGN) b.to->assigning--;
        if (o.kind == OP_BUILD_APPEND && b.begun) b.to->behind--;
    }

    // A region has reached its end.
    virtual void Built(const Op &o, Building &b) {
        if (b.dropped) Mistake("its end is reached, though it has been given up");
        Undisturbed(b);
        Close(o, b);
        if (o.kind == OP_PRINT) {
            if (!Flagged(o, 'O')) Mistake(cat("it writes to the output", UNSAID));
            print(b.text += '\n');
            if (b.stack) b.stack->other = nullptr;
            return;
        }
        if (o.kind == OP_BUILD_RESULT) {
            Returning().results[o.num] = { std::move(b.cells), b.stack, b.start, b.base, b.stack ? b.stack->top : 0, true };
            // There is nothing any more of what those around it have built of this result.
            for (auto i = nactive; fr->f->mir && !Returns(active[--i].op);)
                if (auto r = active[i].op; r && r->kind == o.kind && r->num == o.num) active[i].building.dropped = true;
            return;
        }
        auto &to = *b.to;
        auto &t = Ty(to.type);
        fill(begin(went), end(went), &to);
        Replaced(b);
        if (o.kind == OP_BUILD_INIT) {
            to.filled = true;
            if (t.kind == T_FIXED) {
                if ((int64_t)b.cells.size() != sizes[to.type])
                    Claimed(cat("it builds ", (int64_t)b.cells.size() / sizes[t.sub], " elements, not ", t.count));
                Check(to, b.cells);
                copy(b.cells.begin(), b.cells.end(), Start(to));
                return;
            }
        }
        if (o.kind == OP_BUILD_ASSIGN) to.assigned++;
        if (!b.stack) Add(to, b.cells);
        else if (b.raised) Publish(to);
        else Behind(to, true);
    }

    // The last block has run, or is being left, and its defers have run. Its
    // storage ends, and then it is up to the operation that it belongs to.
    void Finish() {
        auto here = nactive - 1;
        auto &a = active[here];
        auto exit = std::move(a.leaving);
        auto through = exit && exit->to < here;
        op = a.op;
        if (through && op) {
            if (fr->f->mir) Left(*op, a);
            for (auto s : a.aside) s->other = nullptr;
            Close(*op, a.building);
        }
        for (auto id : a.locals) { End(fr->storage[id]); fr->storage[id] = nullptr; }
        a.locals.clear();
        if (!through && op && Loops(*op) && (!exit || exit->kind == OP_CONTINUE)) { Round(a); return; }
        nactive--;
        if (!op) {
            for (auto id : fr->f->with) if (fr->f->storage[id].kind == L_OWNED) fr->storage[id]->there = false;
            op = fr->call;
            held -= fr->layout->cells;
            if (!--nframes) { given = exit ? std::move(exit->values) : Cells {}; return; }
            fr = &frames[nframes - 1];
            if (!through) Returned(*exit);
            else if (!op->blocks.empty()) {
                Wait(*exit, true);
                Enter(op->blocks[0], op).pending = std::move(exit);
                return;
            }
        }
        if (through) active[nactive - 1].leaving = std::move(exit);
        if (through || !a.op) return;
        switch (op->kind) {
            case OP_RETURN:
            case OP_RETURN_FROM:
                Return(*op, exit ? std::move(exit->values) : Cells {}, std::move(a.results), std::move(a.aside));
                break;
            case OP_BUILD_INIT:
            case OP_BUILD_ASSIGN:
            case OP_BUILD_APPEND:
            case OP_BUILD_RESULT:
            case OP_PRINT:
                Built(*op, a.building);
                break;
            case OP_CALL:
                Mistake("it goes on after a call that was left");
            default:
                if (exit) Give(op->results, exit->values);
        }
    }

    // In MIR an exit gives up nothing by itself.
    void Left(const Op &o, const Active &a) {
        for (size_t i = 0; i < a.results.size(); i++) if (a.results[i].there && a.results[i].stack) Mistake(cat("result ", i, " is not given up"));
        auto &b = a.building;
        if (!Info(o.kind).Has('R') || b.dropped || !b.stack) return;
        Mistake("what it has built is not given up");
    }


    // The current operation is a call that has its results.
    virtual void Returned(const Exit &exit) {
        Give(op->results, exit.values);
        auto &f = m.functions[op->callee];
        auto into = f.params.size() + f.with.size(), first = into;
        for (size_t i = 0; i < f.results.size(); i++) {
            if (Ty(f.results[i]).kind != T_GROW) continue;
            auto &r = exit.results[i];
            auto top = frames[nframes].tops[into - first];
            auto &to = Writes(get<SinkRef>(op->args[into++]));
            if (to.stack && !r.stack && to.stack->top != top) Mistake(cat("something lies below result ", i, " on its stack"));
            if (!r.stack) {
                // Both have the elements where the caller builds, so that it has nothing to copy.
                // Of a function that is HIR, nobody can say where it has them.
                if (f.mir && to.stack && r.was != top) copied += (int64_t)r.cells.size() / sizes[Ty(f.results[i]).sub];
                Put(to, Ty(f.results[i]).sub, r.cells);
            }
            else if (r.stack != to.stack || r.end != r.stack->top) Mistake(cat("result ", i, " is not at the top of its stack"));
            else if (r.base != top || top != to.end) Mistake(cat("something lies below result ", i, " on its stack"));
            else to.end = r.end;
        }
    }

    virtual void Step(const Op &o) {
        auto &a = active[nactive - 1];
        switch (o.kind) {
            case OP_LOCAL: {
                auto id = get<StorageRef>(o.args[0]).id;
                fr->storage[id] = Begin(fr->f->storage[id]);
                Saw(*fr->storage[id], EMPTIES, "it begins");
                a.locals.push_back(id);
                break;
            }
            case OP_TAKE:
                Take(*fr->storage[get<StorageRef>(o.args[0]).id], Free((size_t)o.num));
                break;
            case OP_TAKE_RESULT: {
                // If there is no stack to build it on, it has one to itself.
                auto &to = *fr->storage[get<StorageRef>(o.args[0]).id];
                auto stack = Wanted(o.num);
                Take(to, stack ? *stack : to.alone);
                break;
            }
            case OP_KEEP_RESULT: {
                auto &from = *fr->storage[get<StorageRef>(o.args[0]).id];
                if (!from.stack || !from.filled) Mistake(cat(from.name, " has no contents"));
                Saw(from, READS | LENGTH, "it gives what is in");
                auto &to = Returning().results[o.num];
                to = { {}, from.stack, from.start, from.base, from.stack->top, true };
                Give(from, true);
                if (to.stack == &from.alone) to = { std::move(from.alone.cells), nullptr, 0, 0, 0, true };
                break;
            }
            case OP_GIVE:
                Give(*fr->storage[get<StorageRef>(o.args[0]).id]);
                break;
            case OP_ASIDE:
                PutAside(a, (size_t)o.num);
                break;
            case OP_DROP:
                Drop(get<SinkRef>(o.args[0]).id);
                break;
            case OP_LEAVE:
                Leave(a);
                break;
            case OP_LOAD:
                Set(o.results[0], Read(Find(o.args[0])));
                break;
            case OP_STORE:
            case OP_STORE_INIT: {
                auto p = Find(o.args[0], true);
                if (p.o->text) Mistake("text is never changed");
                auto value = Read(o.args[1]);
                auto &place = get<Place>(o.args[0]);
                if (o.kind == OP_STORE_INIT ? p.o->filled : p.o->global >= 0 && !p.o->filled) Mistake(cat(p.o->name, p.o->filled ? " has contents already" : " has no contents yet"));
                if (p.o->filled && !place.onvalue && place.steps.empty() && fr->f->storage[place.base].once)
                    Mistake(cat(p.o->name, " has a value already"));
                if (!p.o->filled && place.steps.empty()) {
                    p.o->filled = true;
                    if (!p.o->stack) p.o->cells.resize(value.size());
                }
                auto to = At(p);            // It may be there no more, and come before the roots.
                Saw(*p.o, WRITES, "it changes");
                Check(*p.o, value);
                copy(value.begin(), value.end(), to);
                break;
            }
            case OP_REF: {
                auto p = Find(o.args[0]);
                At(p);
                Saw(*p.o, REFERS, "it refers to");
                Set(o.results[0], Cell { (uint64_t)p.at, 0, p.o, now });
                break;
            }
            case OP_LEN:
                SetNum(o.results[0], (uint64_t)Length(o.args[0]));
                break;
            case OP_SLICE: {
                auto v = Elements(o.args[0], true);
                auto lo = Num(o.args[1]), hi = Num(o.args[2]), limit = Num(o.args[3]);
                if (lo < 0 || lo > hi || hi > limit) Claimed(cat("it claims that ", lo, " to ", hi, " are bounds up to ", limit));
                if (hi > v.len) Claimed(cat("there are no elements up to ", hi, ": the length is ", v.len));
                Saw(*v.o, REFERS, "it refers to");
                Set(o.results[0], Cell { (uint64_t)Element(v, lo).at, hi - lo, v.o, v.when });
                break;
            }
            case OP_TEXT: {
                auto to = Written(get<hir::Text>(o.args[0]).s, Ty(fr->f->values[o.results[0]].type).sub);
                Set(o.results[0], Cell { 0, (int64_t)to->cells.size(), to, now });
                break;
            }
            case OP_EQ:
            case OP_NE: {
                auto x = Read(o.args[0])[0], y = Read(o.args[1])[0];
                auto same = x.bits == y.bits && x.to == y.to && x.len == y.len;
                SetNum(o.results[0], same == (o.kind == OP_EQ));
                break;
            }
            case OP_CHECK_BOUNDS: {
                auto i = Num(o.args[0]), n = Below(o.args[1]);
                if (i < 0 || i >= n) Fail(cat("index ", i, " out of bounds (length ", n, ")"));
                break;
            }
            case OP_CHECK_SLICE: {
                auto lo = Num(o.args[0]), hi = Num(o.args[1]), n = Below(o.args[2]);
                if (lo < 0 || lo > hi || hi > n) Fail("slice bounds out of range");
                break;
            }
            case OP_CHECK_DIVISOR:
                if (!Num(o.args[0])) Fail("division by zero");
                break;
            case OP_CHECK_POP:
                if (!Below(o.args[0])) Fail("pop on empty array");
                break;
            case OP_CHECK_POP_N: {
                auto k = Num(o.args[0]), n = Below(o.args[1]);
                if (k < 0 || k > n) Fail("pop_n count negative or beyond the array's length");
                break;
            }
            case OP_CHECK_RESIZE:
                if (Num(o.args[0]) < 0) Fail("resize to a negative length");
                break;
            case OP_CHECK_SHRINK:
                if (auto n = Below(o.args[1]); Num(o.args[0]) > n) Fail("resize growth requires a fill value");
                break;
            case OP_CHECK_ASSERT:
                if (!Num(o.args[0])) Fail("assert failed");
                break;
            case OP_PUSH: {
                auto &to = Resized(o.args[0]);
                Add(to, Read(o.args[1]));
                auto size = sizes[Ty(to.type).sub];
                if (o.results.empty()) break;
                Saw(to, REFERS, "it refers to");
                Set(o.results[0], Cell { Count(to) - (size_t)size, 0, &to, now });
                break;
            }
            case OP_POP: {
                auto &from = Resized(o.args[0]);
                if (from.added.empty()) Claimed("the array is empty");
                auto elem = Ty(from.type).sub;
                auto rest = from.added.size() - 1;
                if (!o.results.empty()) Set(o.results[0], Read(Spot { &from, (int64_t)rest * sizes[elem], elem, now }));
                Cut(from, rest);
                break;
            }
            case OP_TRUNCATE: {
                auto &from = Resized(o.args[0]);
                auto n = Num(o.args[1]);
                if (n < 0 || n > (int64_t)from.added.size()) Claimed(cat("there is no length ", n, " in ", from.added.size(), " elements"));
                Cut(from, (size_t)n);
                break;
            }
            case OP_BUILD_INIT:
            case OP_BUILD_ASSIGN:
            case OP_BUILD_APPEND:
            case OP_BUILD_RESULT:
            case OP_PRINT:
                Region(o);
                break;
            case OP_WRITE: {
                auto value = Read(o.args[1]);
                Put(Writes(get<SinkRef>(o.args[0])), TypeOf(get<Val>(o.args[1])), value);
                break;
            }
            case OP_COPY:
            case OP_MOVE: {
                auto &to = Writes(get<SinkRef>(o.args[0]));
                auto v = Elements(o.args[1]);
                copied += v.len;
                // It can be of the same stack.
                for (int64_t i = 0; i < v.len; i++) {
                    auto c = Read(Element(v, i));
                    Put(to, v.elem, Cells { c, c + sizes[v.elem] });
                }
                break;
            }
            case OP_RENDER: {
                Saw(*fr->sinks[get<SinkRef>(o.args[0]).id], LONGER, "it adds to");
                auto &s = fr->sinks[get<SinkRef>(o.args[0]).id]->text;
                if (auto t = get_if<hir::Text>(&o.args[1])) s += t->s;
                else if (holds_alternative<Place>(o.args[1])) Text(s, Find(o.args[1]), false);
                else Text(s, TypeOf(get<Val>(o.args[1])), Read(o.args[1]).data(), false);
                break;
            }
            case OP_CALL:
                Call(o);
                break;
            case OP_IF:
                Enter(o.blocks[Num(o.args[0]) ? 0 : 1], &o);
                break;
            case OP_SCOPE:
            case OP_BLOCK:
                Enter(o.blocks[0], &o);
                break;
            case OP_LOOP:
            case OP_FOR:
            case OP_FOR_REF:
            case OP_COUNT:
                Round(Enter(o.blocks[0], &o));
                break;
            case OP_DEFER:
                a.defers.push_back(&o);
                break;
            case OP_PRODUCE:
                Leave(o.kind, nactive - 1, Given(o));
                break;
            case OP_BREAK:
            case OP_CONTINUE:
                Leave(o.kind, Labelled(o.label), Given(o));
                break;
            case OP_RETURN:
            case OP_RETURN_FROM:
                if (o.blocks.empty()) Return(o, Given(o));
                else Enter(o.blocks[0], &o).results.resize(m.functions[o.kind == OP_RETURN ? fr->f - m.functions.data() : o.callee].results.size());
                break;
            case OP_ABORT:
                if (auto t = get_if<hir::Text>(&o.args[0])) {
                    Fail(t->s);
                } else {
                    string s;
                    Text(s, TypeOf(get<Val>(o.args[0])), Read(o.args[0]).data(), false);
                    Fail(s);
                }
            case OP_EXIT:
                throw Stop { { Outcome::ENDED, true, Num(o.args[0]), "" } };
            case OP_UNREACHABLE:
                Claimed("it is reached");
            default:
                Arithmetic(o);
                break;
        }
    }

    // Runs what the program does before main, and main. The module has to be one that Verify has nothing against.
    Outcome Run() try {
        for (auto &t : m.types) {
            auto size = t.kind == T_FIXED ? sizes[t.sub] * min(t.count, LARGE) : 1;
            sizes.push_back(min(size, LARGE));
        }
        for (size_t i = 0; i < m.types.size(); i++) bytes.push_back(m.RoomOf((TypeId)i).size);
        layouts.resize(m.functions.size());
        auto Stopped = [](const string &why) { return Outcome { Outcome::STOPPED, false, 0, why }; };
        if (m.lacksstart) return Stopped("what the program does before main is not in the module");
        auto main = m.FindFunction("main");
        if (main < 0 && m.lacksfunctions) return Stopped("main is not in the module");
        if (main < 0 && m.Entries().empty() && any_of(m.functions.begin(), m.functions.end(), [](auto &f) { return f.exported; }))
            return Stopped("there is no main, and nothing else that can be called from here");
        if (main < 0 && m.Entries().empty()) return { Outcome::MISTAKE, false, 0, "there is no main" };
        if (main >= 0 && m.functions[main].declared) return Stopped("main has no body here");
        if (all_of(m.functions.begin(), m.functions.end(), [](auto &f) { return f.mir || f.external; }))
            if (Plan plan(m); plan.wrong.empty()) {
                most = plan.all;
                planned = std::move(plan.of);
            }
        asks = !m.globals.empty() && m.Lacks().empty();
        for (auto &g : m.globals) {
            auto &o = globals.emplace_back();
            o.name = "@" + g.name;
            o.type = g.type;
            o.there = true;
            o.born = ++now;
            o.roots = &g.roots;
            o.global = (int)globals.size() - 1;
            o.filled = g.constant;
            if (sizes[g.type] >= LARGE) return Stopped(cat(o.name, " is too large"));
            for (auto bits : g.data) o.cells.push_back({ bits });
            if (Ty(g.type).kind == T_FIXED) o.cells.resize((size_t)sizes[g.type], { 0, 0, &never });
            if (Ty(g.type).kind == T_GROW) o.stack = &o.alone;
        }
        Outcome end;
        for (auto i : { m.Start(), main }) if (i >= 0 && end.how == Outcome::ENDED && !end.exited) end = Enter(i, {});
        return end;
    } catch (const bad_alloc &) {
        return { Outcome::STOPPED, false, 0, "there is not enough memory" };
    }

    // Calls a function from outside, once everything before that has returned. What it gives is in `given`.
    Cells given;
    Outcome Enter(int function, const vector<uint64_t> &args) {
        auto &f = m.functions[function];
        op = nullptr;
        try {
            Push(f, nullptr);
            for (size_t i = 0; i < args.size(); i++) SetNum(f.params[i], args[i]);
            Classes();
            Enter(f.body, nullptr);
            while (nactive) {
                auto &a = active[nactive - 1];
                if (!steps--) Limit("it takes too many steps");
                if (!a.leaving && a.next < a.block->ops.size()) {
                    op = &a.block->ops[a.next++];
                    Step(*op);
                } else if (!a.defers.empty()) {
                    auto d = a.defers.back();
                    a.defers.pop_back();
                    Enter(d->blocks[0], d);
                } else {
                    Finish();
                }
            }
        } catch (const Stop &stop) {
            return stop.outcome;
        } catch (const bad_alloc &) {
            return { Outcome::STOPPED, false, 0, "there is not enough memory" };
        }
        return {};
    }
};

}  // namespace goose::hir
