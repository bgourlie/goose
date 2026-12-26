// Goose IR — HIR's text form: the printer, and the reader that takes it back.
// ir/README.md describes the form. The two follow the table in hir.h, and write
// out by hand only the operations with a syntax of their own (flag S).
//
// Reading what was printed gives the same program, down to its names, and
// printing that gives the same text. It numbers operations and blocks afresh,
// though, so what a pass has kept about them by number does not survive.
#pragma once

namespace goose::hir {

// ---- Names ------------------------------------------------------------------

// A name starts with a letter or _, and goes on with those, digits and #. Parts
// of a function's, or an operation's, are joined by dots. A global's has a :: in
// it, and no other storage has: @::count, @image::pool.
inline bool NameStart(char c) { return isalpha((uint8_t)c) || c == '_'; }
inline bool NameChar(char c) { return NameStart(c) || isdigit((uint8_t)c) || c == '#'; }

inline bool ValidName(string_view name, bool dots) {
    for (size_t i = 0; i < name.size(); i++) {
        auto start = !i || (dots && name[i - 1] == '.');
        if (start ? !NameStart(name[i]) : !NameChar(name[i]) && !(dots && name[i] == '.')) return false;
    }
    return !name.empty() && name.back() != '.';
}

inline bool ValidGlobal(string_view name) {
    auto at = name.find("::");
    return at != string_view::npos && (!at || ValidName(name.substr(0, at), false)) && ValidName(name.substr(at + 2), false);
}

// What C can call something, or something in C: a word of C is one, too, which c.h refuses.
inline bool ValidSymbol(string_view name) { return ValidName(name, false) && name.find('#') == string_view::npos; }

// ---- Printing ---------------------------------------------------------------

inline void QuotedText(string &s, string_view v) {
    s += '"';
    for (auto c : v) {
        switch (c) {
            case '\n': s += "\\n"; break;
            case '\t': s += "\\t"; break;
            case '\r': s += "\\r"; break;
            case '\\': s += "\\\\"; break;
            case '"':  s += "\\\""; break;
            default:
                if ((uint8_t)c < 32 || (uint8_t)c >= 127) {
                    char buf[8];
                    snprintf(buf, sizeof buf, "\\x%02x", (uint8_t)c);
                    s += buf;
                } else {
                    s += c;
                }
        }
    }
    s += '"';
}

// Prints any module, also one that the verifier is about to refuse: what is out
// of range is a ?.
struct Printer {
    const Module &m;
    const Function *f = nullptr;
    bool shallow = false;       // Leaves out what is in blocks.
    bool types = false;         // Adds comments: what is defined, with its type, and the
                                // numbers of operations and blocks.
    const vector<string> *why = nullptr;    // A comment for each function that has one.
    string s;

    template<typename T> static bool Has(const vector<T> &v, int i) { return i >= 0 && (size_t)i < v.size(); }

    void Name(char sigil, int id) {
        Append(s, sigil);
        auto &fn = *f;
        if (sigil == '%' && Has(fn.values, id)) s += fn.values[id].name;
        else if (sigil == '@' && Has(fn.storage, id)) s += fn.storage[id].name;
        else if (sigil == '$' && Has(fn.sinks, id)) s += fn.sinks[id].name;
        else if (sigil == ':' && Has(fn.labels, id)) s += fn.labels[id];
        else s += '?';
    }
    void Callee(int id) { s += Has(m.functions, id) ? m.functions[id].name : "?"; }

    void Print(const Val &v) {
        if (!v.Immediate()) { Name('%', v.id); return; }
        auto t = v.type >= 0 && (size_t)v.type < m.types.size() ? m.types[v.type] : Type { T_INT };
        if (t.kind == T_BOOL) { s += v.bits ? "true" : "false"; return; }
        if (t.sign) Append(s, (int64_t)v.bits); else Append(s, v.bits);
        s += ':';
        TypeText(s, m, v.type);
    }

    void Print(const Place &p) {
        Name(p.onvalue ? '%' : '@', p.base);
        for (auto &st : p.steps) {
            if (st.kind == S_DEREF) { s += ".*"; continue; }
            s += '[';
            Print(st.index);
            s += " < ";
            Print(st.limit);
            s += ']';
        }
    }

    void Print(const Operand &o) {
        if (auto v = get_if<Val>(&o)) Print(*v);
        else if (auto p = get_if<Place>(&o)) Print(*p);
        else if (auto l = get_if<StorageRef>(&o)) Name('@', l->id);
        else if (auto d = get_if<SinkRef>(&o)) Name('$', d->id);
        else QuotedText(s, get<Text>(o).s);
    }

    void Print(const Roots &roots) {
        for (size_t i = 0; i < roots.size(); i++) {
            auto &r = roots[i];
            s += i ? " | " : " ";
            if (r.how == Root::STATIC || r.how == Root::NOWHERE) { s += r.how == Root::STATIC ? "static" : "nowhere"; continue; }
            s += r.how == Root::IN ? "in " : "outlives ";
            auto owner = r.function < 0 ? f : Has(m.functions, r.function) ? &m.functions[r.function] : nullptr;
            if (r.function == Root::GLOBAL) { Append(s, "@", Has(m.globals, r.storage) ? m.globals[r.storage].name : "?"); continue; }
            if (r.cls) Append(s, "#", r.cls); else Append(s, "@", owner && Has(owner->storage, r.storage) ? owner->storage[r.storage].name : "?");
            if (r.function >= 0) { s += " of "; Callee(r.function); }
        }
    }

    void Position(int pos) {
        if (pos < 0) return;
        s += " !";
        if (!Has(m.positions, pos)) { s += '?'; return; }
        auto &p = m.positions[pos];
        if (p.file) Append(s, p.file, ":");
        Append(s, p.line);
    }

    void Label(const Op &op) {
        if (op.label < 0) return;
        s += ' ';
        Name(':', op.label);
    }

    void ValueList(const vector<int> &ids) {
        for (size_t i = 0; i < ids.size(); i++) {
            if (i) s += ", ";
            Name('%', ids[i]);
        }
    }

    // Operands from `from` on, after `lead` where there are any.
    void Operands(const Op &op, size_t from = 0, const char *lead = " ") {
        for (auto i = from; i < op.args.size(); i++) {
            s += i == from ? lead : ", ";
            Print(op.args[i]);
        }
    }

    // Not more than so far in, or deep nesting gives text without end.
    void Line(int ind) { s.append((size_t)min(ind, 40) * 4, ' '); }

    // The comment that ends a line, where it is wanted.
    void Note(const Op *op, const Block *b) {
        if (!types) return;
        s += "  //";
        if (op) Append(s, " op ", op->id);
        if (b) Append(s, " block ", b->id);
        auto sep = ": ";
        auto Typed = [&](char sigil, int id, TypeId t) {
            s += sep;
            sep = ", ";
            Name(sigil, id);
            s += ": ";
            if (sigil == '$' && t < 0) s += "text"; else TypeText(s, m, t);
        };
        if (op) for (auto v : op->results) Typed('%', v, Has(f->values, v) ? f->values[v].type : NOTYPE);
        if (b) for (auto v : b->binders) Typed('%', v, Has(f->values, v) ? f->values[v].type : NOTYPE);
        if (b && b->sink >= 0) Typed('$', b->sink, Has(f->sinks, b->sink) ? f->sinks[b->sink].type : NOTYPE);
    }

    void Body(const Block &b, int ind, const Op *op = nullptr) {
        s += " {";
        Note(op, &b);
        s += '\n';
        for (auto &o : b.ops) Print(o, ind + 1);
        Line(ind);
        s += '}';
    }

    void Call(const Op &op) {
        s += ' ';
        Callee(op.callee);
        s += '(';
        size_t i = 0;
        for (; i < op.args.size() && holds_alternative<Val>(op.args[i]); i++) {
            if (i) s += ", ";
            Print(op.args[i]);
        }
        s += ')';
        auto Group = [&]<typename T>(const char *lead) {
            for (; i < op.args.size() && holds_alternative<T>(op.args[i]); i++, lead = ", ") {
                s += lead;
                Print(op.args[i]);
            }
        };
        Group.template operator()<StorageRef>(" with ");
        Group.template operator()<SinkRef>(" into ");
        Operands(op, i, " ? ");     // Out of order.
        if (op.num >= 0) Append(s, " free ", op.num);
        if (!op.blocks.empty()) s += " left";
    }

    void Print(const Op &op, int ind) {
        Line(ind);
        if (!op.results.empty()) {
            ValueList(op.results);
            s += " = ";
        }
        auto region = op.blocks.empty() ? nullptr : &op.blocks[0];
        if (op.kind >= OP_COUNT_) { s += shallow ? "?" : "?\n"; return; }
        s += Info(op.kind).name;
        switch (op.kind) {
            case OP_LOCAL: {
                auto l = op.args.empty() ? nullptr : get_if<StorageRef>(&op.args[0]);
                if (l && Has(f->storage, l->id) && f->storage[l->id].once) s += " once";
                Operands(op);
                s += ": ";
                Stored(l ? l->id : -1);
                break;
            }
            case OP_CALL:
                Call(op);
                break;
            case OP_FOR:
            case OP_FOR_REF:
                s += ' ';
                if (region) ValueList(region->binders);
                Operands(op, 0, " in ");
                Label(op);
                break;
            case OP_COUNT:
                s += ' ';
                if (region) ValueList(region->binders);
                Operands(op, 0, " = ");
                Label(op);
                break;
            case OP_BREAK:
            case OP_CONTINUE:
                Label(op);
                Operands(op, 0, ", ");
                break;
            case OP_RETURN_FROM:
                s += ' ';
                Callee(op.callee);
                Operands(op, 0, ", ");
                break;
            default:
                if (op.type >= 0) { s += ' '; TypeText(s, m, op.type); }
                if (op.num >= 0) Append(s, " ", op.num);
                Operands(op, 0, op.type >= 0 || op.num >= 0 ? ", " : " ");
                if (op.why != Op::ASKED) s += op.why == Op::UNASKED ? " unasked" : " moved";
                Label(op);
        }
        // The value of an if, block or loop has the only type that is written.
        if ((op.kind == OP_IF || op.kind == OP_BLOCK || op.kind == OP_LOOP) && !op.results.empty()) {
            s += " -> ";
            TypeText(s, m, Has(f->values, op.results[0]) ? f->values[op.results[0]].type : NOTYPE);
        }
        if (Info(op.kind).Has('R')) {
            s += " as ";
            Name('$', region ? region->sink : -1);
        }
        Position(op.pos);
        if (shallow) return;
        for (size_t i = 0; i < op.blocks.size(); i++) {
            if (i && op.kind == OP_IF && op.blocks[i].ops.empty()) break;
            if (i) s += op.kind == OP_IF ? " else" : " left";
            Body(op.blocks[i], ind, i ? nullptr : &op);
        }
        if (!region) Note(&op, nullptr);
        s += '\n';
    }

    void Stored(int l) {
        TypeText(s, m, Has(f->storage, l) ? f->storage[l].type : NOTYPE);
        if (!Has(f->storage, l)) return;
        Print(f->storage[l].roots);
        if (!f->storage[l].given.empty()) s += " given";
        Print(f->storage[l].given);
    }

    void Print(const Function &fn) {
        f = &fn;
        s += fn.exported ? "export " : "";
        if (!fn.external && !fn.symbol.empty()) { QuotedText(s, fn.symbol); s += ' '; }
        Append(s, fn.external ? "extern " : fn.declared ? "declare " : "", fn.pure ? "pure " : "", fn.mir ? "mir " : "", fn.checkfree ? "checkfree " : "",
               fn.starts ? "start " : "", "fn ", fn.name, "(");
        for (size_t i = 0; i < fn.params.size(); i++) {
            auto v = fn.params[i];
            if (i) s += ", ";
            Name('%', v);
            s += ": ";
            TypeText(s, m, Has(fn.values, v) ? fn.values[v].type : NOTYPE);
            if (!Has(fn.values, v)) continue;
            Print(fn.values[v].roots);
            if (auto k = fn.values[v].known) s += k == Value::EXACT ? " exact" : " distinct";
        }
        s += ')';
        for (size_t i = 0; i < fn.with.size(); i++) {
            auto l = fn.with[i];
            s += i ? ", " : " with ";
            if (Has(fn.storage, l) && fn.storage[l].kind == L_OWNED) s += "own ";
            if (Has(fn.storage, l) && fn.storage[l].once) s += "once ";
            Name('@', l);
            s += ": ";
            Stored(l);
        }
        for (size_t i = 0; i < fn.results.size(); i++) {
            s += i ? ", " : " -> ";
            TypeText(s, m, fn.results[i]);
            if (i < fn.resultroots.size()) Print(fn.resultroots[i]);
        }
        if (fn.returnsfrom || !fn.leaves.empty()) {
            s += " return from {";
            for (auto &to : fn.leaves) Append(s, &to == &fn.leaves[0] ? " " : ", ", Has(m.functions, to) ? m.functions[to].name : "?");
            s += fn.leaves.empty() ? "}" : " }";
        }
        // In the module's order, whichever comes first here.
        vector<int> uses;
        for (auto &l : fn.storage) if (l.kind == L_GLOBAL) uses.push_back(l.global);
        sort(uses.begin(), uses.end());
        auto Globals = [&](const char *lead, const vector<int> &all) {
            for (auto &g : all) { Append(s, &g == &all[0] ? lead : ", ", "@", Has(m.globals, g) ? m.globals[g].name : "?"); }
        };
        Globals(" uses ", uses);
        Globals(" reaches ", fn.reaches);
        if (fn.cycle) Append(s, " cycle ", fn.cycle);
        if (fn.external) { s += " = "; QuotedText(s, fn.symbol); }
        Position(fn.pos);
        if (!fn.declared) Body(fn.body, 0);
        s += '\n';
    }

    void Data(TypeId t, const vector<uint64_t> &data, size_t &next) {
        auto &ty = m.types[t];
        if (ty.kind != T_FIXED) {
            if (next >= data.size()) s += '?';
            else if (ty.kind == T_BOOL) s += data[next] ? "true" : "false";
            else if (ty.sign) Append(s, (int64_t)data[next]);
            else Append(s, data[next]);
            next++;
            return;
        }
        s += '[';
        for (int64_t i = 0; i < ty.count && next <= data.size(); i++) {
            if (i) s += ", ";
            Data(ty.sub, data, next);
        }
        s += ']';
    }
    void Print(const Global &g) {
        Append(s, g.constant ? "const " : "global ", g.let ? "let " : "", "@", g.name, ": ");
        TypeText(s, m, g.type);
        Print(g.roots);
        if (g.constant) {
            s += " = ";
            size_t next = 0;
            if (m.Scalars(g.type) >= 0) Data(g.type, g.data, next); else s += '?';
        }
        s += '\n';
    }

    void Print() {
        Append(s, "module ", m.debug ? "debug" : "release", m.lacksstart || m.lacksfunctions ? " lacks" : "",
               m.lacksstart ? " start" : "", m.lacksfunctions ? " functions" : "", "\n");
        for (size_t i = 0; i < m.files.size(); i++) {
            Append(s, "file ", i, " ");
            QuotedText(s, m.files[i].name);
            Append(s, m.files[i].library ? " library" : "", "\n");
        }
        if (!m.globals.empty()) s += '\n';
        for (auto &g : m.globals) Print(g);
        for (auto &fn : m.functions) {
            s += '\n';
            if (why) if (auto &w = (*why)[&fn - m.functions.data()]; !w.empty()) Append(s, "// not lowered: ", w, "\n");
            Print(fn);
        }
    }
};

inline string PrintModule(const Module &m, bool types = false) {
    Printer p { m, nullptr, false, types };
    p.Print();
    return std::move(p.s);
}

// One operation, without what is in its blocks: for messages.
inline string OpText(const Module &m, const Function &f, const Op &op) {
    Printer p { m, &f, true };
    p.Print(op, 0);
    return std::move(p.s);
}

// ---- Reading ----------------------------------------------------------------

struct ReadError {
    int line;
    string message;
};

struct Reader {
    // A name includes the dots and numbers in it (check.bounds, f.g#2) only
    // where no sigil precedes it: %r.* is a value and a step.
    enum TokenKind { K_END, K_NAME, K_VALUE, K_STORAGE, K_SINK, K_NUMBER, K_TEXT, K_PUNCT };
    struct Token {
        TokenKind kind = K_END;
        string s;
        int line = 0;
    };

    string_view src;
    Module m;
    vector<Token> toks;
    size_t at = 0;
    Function *f = nullptr;
    unordered_map<string, int> values, storage, sinks, labels;
    // A root that names what may come later: which one of those in `where`, for the
    // value, storage or result with the index, in the function with the index.
    struct Named { int function; enum Where { VALUE, STORAGE, GIVEN, RESULT } where; int index; size_t nth; string name, of; int line; };
    vector<Named> named;
    // The same for a function that a `return from` in one without a body may leave.
    struct Left { int function; size_t nth; string name; int line; };
    vector<Left> left;

    [[noreturn]] void Fail(const string &message, int line = 0) {
        throw ReadError { line ? line : Cur().line, message };
    }

    // ---- Tokens ----

    bool NameAt(size_t i) const { return i < src.size() && NameStart(src[i]); }

    void Tokenize() {
        size_t i = 0;
        auto line = 1;
        auto Bad = [&](const string &why) { throw ReadError { line, why }; };
        while (i < src.size()) {
            auto c = src[i];
            if (c == '\n') { line++; i++; continue; }
            if (c == ' ' || c == '\t' || c == '\r') { i++; continue; }
            if (src.substr(i, 2) == "//") {
                while (i < src.size() && src[i] != '\n') i++;
                continue;
            }
            auto start = i;
            if (c == '%' || c == '@' || c == '$') {
                i++;
                auto Global = [&] { return c == '@' && src.substr(i).starts_with("::") && NameAt(i + 2); };
                if (!NameAt(i) && !Global()) Bad(cat("a name must follow ", c));
                while (i < src.size() && NameChar(src[i])) i++;
                if (Global()) for (i += 2; i < src.size() && NameChar(src[i]);) i++;
                toks.push_back({ c == '%' ? K_VALUE : c == '@' ? K_STORAGE : K_SINK,
                                 string(src.substr(start + 1, i - start - 1)), line });
            } else if (isdigit((uint8_t)c) || (c == '-' && i + 1 < src.size() && isdigit((uint8_t)src[i + 1]))) {
                for (i++; i < src.size() && isdigit((uint8_t)src[i]); i++) {}
                toks.push_back({ K_NUMBER, string(src.substr(start, i - start)), line });
            } else if (NameStart(c)) {
                while (i < src.size() && (NameChar(src[i]) || (src[i] == '.' && NameAt(i + 1)))) i++;
                toks.push_back({ K_NAME, string(src.substr(start, i - start)), line });
            } else if (c == '"') {
                toks.push_back({ K_TEXT, QuotedAt(i, Bad), line });
            } else {
                static const char *puncts[] = { "->", ".*", ">..", "{", "}", "(", ")", "[", "]", ",", "=", ":", "!", "&", "<", "|", "#", "?" };
                auto found = false;
                for (auto p : puncts)
                    if (src.substr(i).starts_with(p)) {
                        toks.push_back({ K_PUNCT, p, line });
                        i += strlen(p);
                        found = true;
                        break;
                    }
                if (!found) {
                    string shown;
                    QuotedText(shown, src.substr(i, 1));
                    Bad(cat("unexpected character ", shown));
                }
            }
        }
        toks.push_back({ K_END, "end of file", line });
    }

    template<typename F> string QuotedAt(size_t &i, F &&Bad) {
        string out;
        for (i++;; i++) {
            if (i >= src.size() || src[i] == '\n') Bad("text without an end");
            if (src[i] == '"') { i++; return out; }
            if (src[i] != '\\') { out += src[i]; continue; }
            if (++i >= src.size()) Bad("text without an end");
            switch (src[i]) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case '\\': case '"': out += src[i]; break;
                case 'x': {
                    auto digits = src.substr(i + 1, 2);
                    uint8_t v = 0;
                    auto end = digits.data() + digits.size();
                    if (digits.size() < 2 || from_chars(digits.data(), end, v, 16).ptr != end) Bad("\\x needs two hexadecimal digits");
                    out += (char)v;
                    i += 2;
                    break;
                }
                default: Bad(cat("unknown escape \\", src[i]));
            }
        }
    }

    const Token &Cur() const { return toks[at]; }
    bool Is(const char *p) const {
        return (Cur().kind == K_PUNCT || Cur().kind == K_NAME) && Cur().s == p;
    }
    bool Take(const char *p) {
        if (!Is(p)) return false;
        at++;
        return true;
    }
    static string Shown(const Token &t) {
        switch (t.kind) {
            case K_VALUE:   return "%" + t.s;
            case K_STORAGE: return "@" + t.s;
            case K_SINK:    return "$" + t.s;
            case K_TEXT:    return "text";
            default:        return t.s;
        }
    }
    // Operands missing at the end of a line are that line's mistake.
    size_t begun = 0;           // The operation or function being read.
    [[noreturn]] void Expected(const string &what) {
        auto ended = at > begun && toks[at - 1].line < Cur().line;
        Fail(cat("expected ", what, ", found ", ended && Cur().kind != K_END ? "the end of the line" : Shown(Cur())),
             ended ? toks[at - 1].line : 0);
    }
    void Expect(const char *p) {
        if (!Take(p)) Expected(cat("'", p, "'"));
    }
    string Name(TokenKind kind, const char *what) {
        if (Cur().kind != kind) Expected(what);
        return toks[at++].s;
    }
    static constexpr int64_t HIGHEST = 1 << 30;     // Of numbers that are added to others.
    int64_t Number(const char *what, int64_t hi = INT64_MAX) {
        auto s = Name(K_NUMBER, what);
        int64_t v = 0;
        auto r = from_chars(s.data(), s.data() + s.size(), v);
        if (r.ec != errc() || v < 0 || v > hi) Fail(cat(s, " is out of range for ", what), toks[at - 1].line);
        return v;
    }

    // ---- Types and operands ----

    TypeId ReadType() {
        auto s = Name(K_NAME, "a type");
        auto t = s == "bool" ? m.Bool() : NOTYPE;
        for (auto bits : { 8, 16, 32, 64 })
            for (auto sign : { false, true })
                if (s == cat(sign ? "i" : "u", bits)) t = m.Int(bits, sign);
        if (t < 0) Fail(cat("unknown type ", s), toks[at - 1].line);
        for (auto depth = 0;; depth++) {
            if (depth > MAXDEPTH) Fail("a type nested too deeply");
            if (Take("&")) {
                if (m.types[t].kind == T_REF) Fail("there are no references to references");
                t = m.Ref(t);
            } else if (Take("[")) {
                auto unfit = m.types[t].kind == T_GROW || (m.types[t].kind == T_FIXED && !m.types[t].count);
                if (Take(":")) t = m.Slice(t);
                else if (Take(">..")) t = m.Grow(t);
                else t = m.Fixed(t, Number("a length"));
                if (unfit) Fail(cat(TypeText(m, m.types[t].sub), " cannot be an element"));
                Expect("]");
            } else {
                return t;
            }
        }
    }

    int Use(const unordered_map<string, int> &names, const char *sigil) {
        auto it = names.find(Cur().s);
        if (it == names.end()) Fail(cat("unknown name ", sigil, Cur().s));
        at++;
        return it->second;
    }

    Val ReadVal() {
        if (Cur().kind == K_VALUE) return { Use(values, "%") };
        if (Take("true")) return m.Immediate(m.Bool(), 1);
        if (Take("false")) return m.Immediate(m.Bool(), 0);
        if (Cur().kind != K_NUMBER) Expected("a value");
        auto num = toks[at++];
        Expect(":");
        auto t = ReadType();
        return Literal(num, t);
    }
    Val Literal(const Token &num, TypeId t) {
        auto ty = m.types[t];
        if (ty.kind != T_INT) Fail(cat(num.s, " cannot be a ", TypeText(m, t)), num.line);
        auto OutOfRange = [&]() { Fail(cat(num.s, " does not fit in ", TypeText(m, t)), num.line); };
        auto b = num.s.data(), e = b + num.s.size();
        if (ty.sign) {
            int64_t v = 0;
            if (from_chars(b, e, v).ec != errc()) OutOfRange();
            if (ty.bits < 64 && (v < -(1LL << (ty.bits - 1)) || v >= 1LL << (ty.bits - 1))) OutOfRange();
            return m.Immediate(t, (uint64_t)v);
        }
        uint64_t v = 0;
        if (*b == '-' || from_chars(b, e, v).ec != errc()) OutOfRange();
        if (ty.bits < 64 && v >> ty.bits) OutOfRange();
        return m.Immediate(t, v);
    }

    void ReadSteps(Place &p) {
        for (;;) {
            if (Take(".*")) {
                p.steps.push_back({ S_DEREF });
            } else if (Take("[")) {
                Step s { S_INDEX, ReadVal() };
                Expect("<");
                s.limit = ReadVal();
                Expect("]");
                p.steps.push_back(s);
            } else {
                return;
            }
        }
    }

    // A place, or a value where nothing follows it that leads anywhere.
    Operand ReadPlaceOrVal() {
        if (Cur().kind == K_STORAGE) {
            Place p { false, Use(storage, "@") };
            ReadSteps(p);
            return p;
        }
        auto v = ReadVal();
        Place p { true, v.id };
        if (!v.Immediate()) ReadSteps(p);
        if (p.steps.empty()) return v;
        return p;
    }

    Operand ReadOperand(char kind) {
        switch (kind) {
            case 'v':
                return ReadVal();
            case 'p': {
                auto line = Cur().line;
                auto o = ReadPlaceOrVal();
                if (!holds_alternative<Place>(o)) Fail("expected a place, found a value", line);
                return o;
            }
            case 'a':
                return ReadPlaceOrVal();
            case 'x':
            case 's':
            case 't':
                if (Cur().kind == K_TEXT) return Text { toks[at++].s };
                if (kind == 't') Expected("text");
                if (kind == 's') return ReadVal();
                return ReadPlaceOrVal();
            case '@':
                if (Cur().kind != K_STORAGE) Expected("storage");
                return StorageRef { Use(storage, "@") };
            default:
                if (Cur().kind != K_SINK) Expected("a sink");
                return SinkRef { Use(sinks, "$") };
        }
    }

    int ReadPos() {
        if (!Take("!")) return -1;
        Pos p { 0, (int)Number("a line", INT_MAX) };
        if (Take(":")) {
            p.file = p.line;
            p.line = (int)Number("a line", INT_MAX);
        }
        if ((size_t)p.file >= m.files.size()) Fail(cat("there is no file ", p.file), toks[at - 1].line);
        return m.AddPos(p);
    }

    // ---- What a function names ----

    template<typename T>
    int Define(unordered_map<string, int> &names, vector<T> &table, const char *sigil, T entry, int line) {
        string name;
        if constexpr (is_same_v<T, string>) name = entry; else name = entry.name;
        if (!names.try_emplace(name, (int)table.size()).second)
            Fail(cat(sigil, name, " is already defined in ", f->name), line);
        table.push_back(std::move(entry));
        return (int)table.size() - 1;
    }
    int DefineValue(const Token &name, TypeId t) {
        if (m.types[t].kind == T_GROW) Fail(cat(TypeText(m, t), " cannot be a value"), name.line);
        return Define(values, f->values, "%", Value { name.s, t }, name.line);
    }
    // They come before all functions, but one can lead to another.
    unordered_map<string, int> globals;
    int Global(const string &name, int line) {
        auto it = globals.find(name);
        if (it == globals.end()) Fail(cat("there is no @", name), line);
        return it->second;
    }
    int Class() {
        Expect("#");
        auto n = (int)Number("a class", INT_MAX);
        if (!n) Fail("classes are numbered from 1", toks[at - 1].line);
        return n;
    }
    // For the value, storage or result that comes next.
    Roots ReadRoots(Named::Where where, size_t index) {
        Roots roots;
        if (Take("nowhere")) return { Root { Root::NOWHERE } };
        for (auto more = Is("static") || Is("in") || Is("outlives"); more; more = Take("|")) {
            auto &r = roots.emplace_back();
            if (Take("static")) continue;
            if (Take("outlives")) r.how = Root::OUTLIVES;
            else if (Take("in")) r.how = Root::IN;
            else Expected("static, in or outlives");
            if (Cur().kind == K_STORAGE && Cur().s.find("::") != string::npos) {
                r.function = Root::GLOBAL;
                r.storage = Global(Cur().s, Cur().line);
                at++;
                continue;
            }
            if (!f) Fail("a global leads to others, or to text, and to nothing of a function");
            Named n { (int)(f - m.functions.data()), where, (int)index, roots.size() - 1, "", "", Cur().line };
            if (Is("#")) r.cls = Class(); else n.name = Name(K_STORAGE, "storage or a class");
            if (Take("of")) n.of = Name(K_NAME, "a function's name");
            if (!r.cls || !n.of.empty()) named.push_back(n);
        }
        return roots;
    }
    void Resolve(const Named &n) {
        auto &fn = m.functions[n.function];
        auto &r = (n.where == Named::VALUE ? fn.values[n.index].roots : n.where == Named::STORAGE ? fn.storage[n.index].roots :
                    n.where == Named::GIVEN ? fn.storage[n.index].given : fn.resultroots[n.index])[n.nth];
        if (!n.of.empty() && (r.function = m.FindFunction(n.of)) < 0) Fail(cat("there is no function ", n.of), n.line);
        if (r.cls) return;
        auto &owner = r.function < 0 ? fn : m.functions[r.function];
        for (size_t i = 0; i < owner.storage.size(); i++) if (owner.storage[i].name == n.name) r.storage = (int)i;
        if (r.storage < 0) Fail(cat("there is no @", n.name, " in ", owner.name), n.line);
    }

    int DefineStorage(StorageKind kind) {
        auto once = Take("once");
        auto &name = Cur();
        if (name.kind != K_STORAGE) Expected("storage");
        if (name.s.find("::") != string::npos) Fail(cat("only a global has a :: in its name, as @", name.s, " has"));
        at++;
        Expect(":");
        auto t = ReadType();
        auto roots = ReadRoots(Named::STORAGE, f->storage.size());
        auto given = kind == L_OWNED && Take("given") ? ReadRoots(Named::GIVEN, f->storage.size()) : Roots {};
        return Define(storage, f->storage, "@", Storage { name.s, t, kind, std::move(roots), std::move(given), once }, name.line);
    }

    // ---- Operations ----

    Block ReadBlock() {
        Block b;
        ReadBlockInto(b);
        return b;
    }

    void ReadBlockInto(Block &b) {
        if (b.id < 0) b.id = f->nextblock++;
        Expect("{");
        while (!Take("}")) b.ops.push_back(ReadOp());
    }

    void Vals(Op &op) {
        do op.args.push_back(ReadVal()); while (Take(","));
    }

    // Whether what comes next is the results of another operation, which no
    // return has a use for.
    bool AtResults() const {
        auto i = at;
        while (toks[i].kind == K_VALUE && toks[i + 1].s == ",") i += 2;
        return toks[i].kind == K_VALUE && toks[i + 1].s == "=";
    }

    // A loop's or block's name. Its uses are inside it.
    void ReadLabel(Op &op) {
        if (!Take(":")) return;
        auto &name = Cur();
        if (name.kind != K_NAME || name.s.find('.') != string::npos) Expected("a label");
        at++;
        op.label = Define(labels, f->labels, ":", name.s, name.line);
    }
    void UseLabel(Op &op) {
        Expect(":");
        if (Cur().kind != K_NAME) Expected("a label");
        op.label = Use(labels, ":");
    }

    vector<Token> ReadBinders() {
        vector<Token> names;
        do {
            if (Cur().kind != K_VALUE) Expected("a value to bind");
            names.push_back(toks[at++]);
        } while (Take(","));
        return names;
    }

    int UseFunction() {
        auto name = Name(K_NAME, "a function");
        auto i = m.FindFunction(name);
        if (i < 0) Fail(cat("unknown function ", name), toks[at - 1].line);
        return i;
    }

    void LoopBlock(Op &op, const vector<Token> &binders, int line) {
        ReadLabel(op);
        op.pos = ReadPos();
        Block b;
        b.id = f->nextblock++;
        for (size_t i = 0; i < binders.size(); i++) {
            Typing ty { m, *f };
            auto t = ty.Binder(op, i);
            if (t < 0) Fail(cat(Info(op.kind).name, ": ", ty.err), line);
            b.binders.push_back(DefineValue(binders[i], t));
        }
        ReadBlockInto(b);
        op.blocks.push_back(std::move(b));
    }

    OpKind ReadKind() {
        static const auto kinds = [] {
            unordered_map<string, OpKind> k;
            for (int i = 0; i < OP_COUNT_; i++) k[Info((OpKind)i).name] = (OpKind)i;
            return k;
        }();
        auto line = Cur().line;
        auto name = Name(K_NAME, "an operation");
        if (Cur().kind == K_NAME && (name == "build" || (name == "for" && Is("ref")) || (name == "store" && Is("init")) || (name == "return" && Is("from")) || ((name == "take" || name == "keep") && Is("result"))))
            Append(name, " ", toks[at++].s);
        auto it = kinds.find(name);
        if (it == kinds.end()) Fail(cat("unknown operation ", name), line);
        return it->second;
    }

    Op ReadOp() {
        begun = at;
        auto line = Cur().line;
        vector<Token> names;
        if (Cur().kind == K_VALUE) {
            names = ReadBinders();
            Expect("=");
        }
        Op op;
        op.id = f->nextop++;
        op.kind = ReadKind();
        auto &info = Info(op.kind);
        auto valuetype = NOTYPE;    // Of an if, block or loop.
        auto done = true;           // Whether the position and blocks are read.
        switch (op.kind) {
            case OP_LOCAL:
                op.args.push_back(StorageRef { DefineStorage(L_LOCAL) });
                done = false;
                break;
            case OP_CALL:
                op.callee = UseFunction();
                Expect("(");
                if (!Take(")")) { Vals(op); Expect(")"); }
                if (Take("with")) do op.args.push_back(ReadOperand('@')); while (Take(","));
                if (Take("into")) do op.args.push_back(ReadOperand('$')); while (Take(","));
                if (Take("free")) op.num = (int)Number("a stack's number", HIGHEST);
                done = Take("left");
                if (!done) break;
                op.pos = ReadPos();
                op.blocks.push_back(ReadBlock());
                break;
            case OP_FOR:
            case OP_FOR_REF: {
                auto binders = ReadBinders();
                if (binders.size() > 2) Fail("a for binds an element and an index", line);
                Expect("in");
                op.args.push_back(ReadPlaceOrVal());
                LoopBlock(op, binders, line);
                break;
            }
            case OP_COUNT: {
                auto binders = ReadBinders();
                if (binders.size() > 1) Fail("a count binds one value", line);
                Expect("=");
                op.args.push_back(ReadVal());
                Expect(",");
                op.args.push_back(ReadVal());
                LoopBlock(op, binders, line);
                break;
            }
            case OP_BREAK:
                UseLabel(op);
                if (Take(",")) Vals(op);
                done = false;
                break;
            case OP_CONTINUE:
                UseLabel(op);
                done = false;
                break;
            case OP_PRODUCE:
                Vals(op);
                done = false;
                break;
            case OP_RETURN:
            case OP_RETURN_FROM: {
                auto from = op.kind == OP_RETURN_FROM;
                if (from) op.callee = UseFunction();
                if (from ? Take(",") : (Cur().kind == K_VALUE && !AtResults()) || Cur().kind == K_NUMBER || Is("true") || Is("false")) Vals(op);
                op.pos = ReadPos();
                if (op.args.empty() && Is("{")) {
                    returning.push_back(from ? op.callee : (int)(f - m.functions.data()));
                    op.blocks.push_back(ReadBlock());
                    returning.pop_back();
                    if (from && Take("left")) op.blocks.push_back(ReadBlock());
                }
                break;
            }
            case OP_IF:
                op.args.push_back(ReadVal());
                if (Take("->")) valuetype = ReadType();
                op.pos = ReadPos();
                op.blocks.push_back(ReadBlock());
                op.blocks.push_back(Take("else") ? ReadBlock() : Block { f->nextblock++ });
                break;
            case OP_SCOPE:
            case OP_DEFER:
            case OP_BLOCK:
            case OP_LOOP:
                if (op.kind == OP_BLOCK || op.kind == OP_LOOP) {
                    ReadLabel(op);
                    if (Take("->")) valuetype = ReadType();
                }
                op.pos = ReadPos();
                op.blocks.push_back(ReadBlock());
                break;
            default:
                for (auto a = info.args; *a; a++) {
                    if (a != info.args) Expect(",");
                    if (*a == 'T') op.type = ReadType();
                    else if (*a == 'N') op.num = (int)Number(op.kind == OP_TAKE || op.kind == OP_ASIDE ? "a stack's number" : "a result's number", HIGHEST);
                    else op.args.push_back(ReadOperand(*a));
                }
                if (op.kind == OP_COPY) op.why = Take("unasked") ? Op::UNASKED : Take("moved") ? Op::MOVED : Op::ASKED;
                if (op.kind == OP_PRINT && Cur().kind == K_NUMBER) op.num = (int)Number("a stack's number", HIGHEST);
                if (info.Has('R')) {
                    ReadRegion(op, line);
                    break;
                }
                done = false;
        }
        if (!done) op.pos = ReadPos();
        Results(op, names, valuetype, line);
        return op;
    }

    // `as $d { … }`: a region, and what it writes to.
    void ReadRegion(Op &op, int line) {
        Expect("as");
        auto &name = Cur();
        if (name.kind != K_SINK) Expected("a sink");
        at++;
        op.pos = ReadPos();
        auto elem = NOTYPE;
        if (op.kind != OP_PRINT) {
            Typing ty { m, *f };
            if (op.kind != OP_BUILD_RESULT) {
                elem = ty.ElemOf(op.args[0]);
            } else {
                elem = ResultElem(op.num, line);
            }
            if (elem < 0) Fail(cat(Info(op.kind).name, ": ", ty.err), line);
        }
        Block b;
        b.id = f->nextblock++;
        b.sink = Define(sinks, f->sinks, "$", Sink { name.s, elem }, name.line);
        ReadBlockInto(b);
        op.blocks.push_back(std::move(b));
    }

    // The function whose results the innermost open return gives.
    vector<int> returning;

    TypeId ResultElem(int num, int line) {
        if (returning.empty()) Fail("build result is outside a return", line);
        auto &target = m.functions[returning.back()];
        if ((size_t)num >= target.results.size()) Fail(cat(target.name, " has no result ", num), line);
        auto &t = m.types[target.results[num]];
        if (t.kind != T_GROW) Fail(cat("result ", num, " of ", target.name, " is a value, which is not built"), line);
        return t.sub;
    }

    void Results(Op &op, const vector<Token> &names, TypeId valuetype, int line) {
        auto n = names.size();
        auto &info = Info(op.kind);
        if (info.results == '0' && n) Fail(cat(info.name, " gives no value"), line);
        if (info.results == '1' && n != 1) Fail(cat(info.name, " gives one value"), line);
        if (info.results == '?' && n > 1) Fail(cat(info.name, " gives at most one value"), line);
        if (op.kind == OP_CALL) {
            auto &callee = m.functions[op.callee];
            auto gives = (size_t)count_if(callee.results.begin(), callee.results.end(),
                                          [&](TypeId t) { return m.types[t].kind != T_GROW; });
            if (n != gives) Fail(cat(callee.name, " gives ", gives, " values, not ", n), line);
        }
        auto construct = op.kind == OP_IF || op.kind == OP_BLOCK || op.kind == OP_LOOP;
        if (construct && (valuetype >= 0) != (n > 0))
            Fail(n ? cat(info.name, " needs the type of its value") : cat("the value of ", info.name, " has no name"), line);
        for (size_t i = 0; i < n; i++) {
            Typing ty { m, *f };
            auto t = construct ? valuetype : ty.Result(op, i);
            if (t < 0) Fail(cat(info.name, ": ", ty.err), line);
            op.results.push_back(DefineValue(names[i], t));
        }
    }

    // ---- Functions and modules ----

    void Signature(Function &fn) {
        f = &fn;
        values.clear();
        storage.clear();
        fn.name = Name(K_NAME, "a function's name");
        if (m.FindFunction(fn.name) != (int)m.functions.size() - 1) Fail(cat("function ", fn.name, " is already defined"), toks[at - 1].line);
        Expect("(");
        if (!Take(")")) {
            do {
                auto &name = Cur();
                if (name.kind != K_VALUE) Expected("a parameter");
                at++;
                Expect(":");
                fn.params.push_back(DefineValue(name, ReadType()));
                auto &v = fn.values.back();
                v.roots = ReadRoots(Named::VALUE, fn.values.size() - 1);
                v.known = Take("exact") ? Value::EXACT : Take("distinct") ? Value::DISTINCT : Value::NOTHING;
            } while (Take(","));
            Expect(")");
        }
        if (Take("with")) {
            do {
                auto own = Take("own");
                fn.with.push_back(DefineStorage(own ? L_OWNED : L_CAPTURED));
            } while (Take(","));
        }
        if (Take("->")) {
            do {
                fn.results.push_back(ReadType());
                fn.resultroots.push_back(ReadRoots(Named::RESULT, fn.resultroots.size()));
            } while (Take(","));
        }
        if (fn.declared && Take("return")) {
            Expect("from");
            Expect("{");
            fn.returnsfrom = true;
            if (!Take("}")) {
                do {
                    if (!Is("?")) left.push_back({ (int)m.functions.size() - 1, fn.leaves.size(), Name(K_NAME, "a function"), toks[at - 1].line });
                    else at++;
                    fn.leaves.push_back(-1);
                } while (Take(","));
                Expect("}");
            }
        }
        if (Take("uses"))
            for (auto g : Globals())
                Define(storage, fn.storage, "@", Storage { m.globals[g].name, m.globals[g].type, L_GLOBAL, m.globals[g].roots, {}, false, g }, toks[at - 1].line);
        if (Take("reaches")) fn.reaches = Globals();
        if (Take("cycle") && !(fn.cycle = (int)Number("a cycle's number", HIGHEST))) Fail("cycles are numbered from 1", toks[at - 1].line);
        if (fn.external) {
            Expect("=");
            fn.symbol = Name(K_TEXT, "what it is called in C");
        }
        fn.pos = ReadPos();
    }

    void SkipBody() {
        if (!Is("{")) Expected("'{'");
        auto line = Cur().line;
        auto depth = 0;
        do {
            if (Cur().kind == K_END) Fail("a '{' has no '}'", line);
            if (Is("{") && ++depth > MAXDEPTH) Fail("blocks nested too deeply");
            if (Is("}")) depth--;
            at++;
        } while (depth);
    }

    // All integers in a constant, in order.
    void ReadData(TypeId t, vector<uint64_t> &data) {
        auto ty = m.types[t];
        if (ty.kind == T_BOOL) {
            data.push_back(Is("true"));
            if (!Take("true") && !Take("false")) Expected("true or false");
        } else if (ty.kind == T_INT) {
            if (Cur().kind != K_NUMBER) Expected("a number");
            at++;
            data.push_back(Literal(toks[at - 1], t).bits);
        } else if (ty.kind == T_FIXED) {
            Expect("[");
            for (int64_t i = 0; i < ty.count; i++) {
                if (i) Expect(",");
                ReadData(ty.sub, data);
            }
            Expect("]");
        } else {
            Fail(cat("there is no constant of type ", TypeText(m, t)));
        }
    }
    bool AtGlobal() const { return Is("global") || Is("const"); }
    void ReadGlobals() {
        // One can lead to another that comes later.
        for (auto i = at; toks[i].kind != K_END && toks[i].s != "fn"; i++) {
            if (toks[i].kind != K_STORAGE || toks[i - 1].kind != K_NAME || (toks[i - 1].s != "global" && toks[i - 1].s != "const" && toks[i - 1].s != "let")) continue;
            if (toks[i].s.find("::") == string::npos) Fail(cat("the name of a global has a :: in it, and @", toks[i].s, " has none"), toks[i].line);
            if (!globals.try_emplace(toks[i].s, (int)globals.size()).second) Fail(cat("@", toks[i].s, " is already defined"), toks[i].line);
        }
        while (AtGlobal()) {
            begun = at;
            hir::Global g;
            if (!(g.constant = Take("const"))) Expect("global");
            g.let = Take("let");
            g.name = Name(K_STORAGE, "storage");
            Expect(":");
            g.type = ReadType();
            g.roots = ReadRoots(Named::STORAGE, 0);
            if (g.constant) {
                Expect("=");
                ReadData(g.type, g.data);
            }
            m.globals.push_back(std::move(g));
        }
    }

    vector<int> Globals() {
        vector<int> all;
        do {
            auto name = Name(K_STORAGE, "a global");
            all.push_back(Global(name, toks[at - 1].line));
        } while (Take(","));
        return all;
    }

    Module Read() {
        Tokenize();
        Expect("module");
        if (Take("debug")) m.debug = true;
        else if (!Take("release")) Expected("debug or release");
        if (Take("lacks")) {
            m.lacksstart = Take("start");
            m.lacksfunctions = Take("functions");
            if (!m.lacksstart && !m.lacksfunctions) Expected("start or functions");
        }
        while (Take("file")) {
            if (Number("a file's number") != (int64_t)m.files.size())
                Fail(cat("expected file ", m.files.size()), toks[at - 1].line);
            File file { Name(K_TEXT, "a file's name") };
            if (file.name.find('\0') != string::npos) Fail("a file's name has no zero byte", toks[at - 1].line);
            file.library = Take("library");
            m.files.push_back(std::move(file));
        }
        ReadGlobals();
        // The signatures first: a body may call what comes after it.
        vector<size_t> bodies;
        while (Cur().kind != K_END) {
            begun = at;
            auto &fn = m.functions.emplace_back();
            fn.exported = Take("export");
            if (fn.exported && Cur().kind == K_TEXT) {
                if (Cur().s.empty()) Fail("what it is called in C is not empty");
                fn.symbol = toks[at++].s;
            }
            fn.external = fn.symbol.empty() && Take("extern");
            fn.pure = fn.external && Take("pure");
            fn.declared = fn.external || Take("declare");
            fn.mir = Take("mir");
            fn.checkfree = Take("checkfree");
            fn.starts = Take("start");
            Expect("fn");
            Signature(fn);
            bodies.push_back(at);
            if (!fn.declared) SkipBody();
        }
        for (size_t i = 0; i < bodies.size(); i++) {
            at = bodies[i];
            f = &m.functions[i];
            if (f->declared) continue;
            values.clear();
            storage.clear();
            sinks.clear();
            labels.clear();
            for (auto v : f->params) values[f->values[v].name] = v;
            for (size_t l = 0; l < f->storage.size(); l++) storage[f->storage[l].name] = (int)l;
            f->body = ReadBlock();
        }
        for (auto &n : named) Resolve(n);
        for (auto &l : left)
            if ((m.functions[l.function].leaves[l.nth] = m.FindFunction(l.name)) < 0) Fail(cat("there is no function ", l.name), l.line);
        return std::move(m);
    }
};

// The module in the text, or a ReadError.
inline Module ReadModule(string_view text) {
    Reader r { text };
    return r.Read();
}

}  // namespace goose::hir
