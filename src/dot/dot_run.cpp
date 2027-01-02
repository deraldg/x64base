// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: compiling and running a checked Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_program.hpp"

#include "dot/dot_builtin.hpp"
#include "dot/dot_memo.hpp"
#include "dot/dot_minidb.hpp"
#include "dot/dot_query.hpp"
#include "dot/dot_table.hpp"
#include "dot/dot_syntax.hpp"
#include "dot/dot_transaction.hpp"
#include "dot/dot_tree.hpp"

#include "cli/command_output.hpp"
#include "cli/dot_program_header.hpp"
#include "cli/dotscript_frames.hpp"
#include "cli/dotscript_functions.hpp"
#include "xbase_error_codes.hpp"
#include "xbase_error_context.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace dottalk::dot {

namespace {

// The program becomes instructions for a small stack machine, so that a call
// uses the heap and not the C++ stack: 1,000 calls are safe on a 1 MB stack.
enum class Op {
    Constant, Nothing, Load, Store, Drop,
    Arithmetic, Negate, Check, Invert, Compare, IsNull, IsNotNull,
    Decide, Combine,          // AND and OR: a is 1 for OR
    Jump, Unless,
    MakeArray, Index, StoreElement, Member, StoreMember, CallMember, CallValue,
    Call, CallBuiltin, Return,
    This, New, SetData, Init, Super, OfClass,   // OfClass: a member of a class itself
    Find, All, NewRow, OwnRow,                  // a class over a table; OwnRow: SUPER.Save() and SUPER.Delete()
    Print, Throw,
    StartFor, TestFor, StepFor, StartEach, NextEach, StartWalk, NextWalk,
    Try, Query, Sql, Transaction, Using, UsingClass, UsingMinidb, OpenTable, Do,
    Commit,                   // the end of a TRANSACTION
    Leave                     // out of `a` blocks
};

struct Instruction {
    Op op;
    int a = 0, b = 0;
    int line = 0;
    Space space = Space::None;
};

struct Routine {
    std::string name;
    int parameters = 0;
    int slots = 0;
    std::string file;
    std::vector<Instruction> code;
};

// A class with the members of its parents in it. `at` is a slot of the object's
// data for DATA, else a routine.
struct Member { K kind = K::Data; int at = 0; };
struct Class {
    std::string name, title;   // STUDENT, Student
    int parent = -1;
    int maker = 0;             // the routine that fills a new object and runs its INIT
    int data = 0;
    bool workspace = false;            // it, or its first ancestor, inherits from Workspace
    std::vector<std::string> tables;   // opened with it, those of its parents first
    std::string table;                 // FOR TABLE
    std::optional<TreeShape> tree;
    std::map<std::string, Member> members;
};
inline const Member* find_member(const Class& c, const std::string& name)
{
    const auto found = c.members.find(name);
    return found == c.members.end() ? nullptr : &found->second;
}

struct WalkPlan { bool no_cycle = false, breadth = false; TreeOrder order; };

struct Program {
    std::vector<Routine> routines;      // the first is the top of the file
    std::vector<Value> constants;
    std::vector<std::string> names;
    std::vector<std::vector<std::string>> queries;
    std::vector<Class> classes;
    std::vector<WalkPlan> walks;
    int parameters = 0;                 // the first file slots
    int file_slots = 0, global_slots = 0;
};

class Compiler {
public:
    Program run(const Node& program, const Checked& checked, const std::vector<std::string>& files)
    {
        files_ = files;
        out_.file_slots = checked.file_slots;
        out_.global_slots = checked.global_slots;
        if (!program.kids.empty() && program.kids[0]->kind == K::Parameters)
            out_.parameters = static_cast<int>(program.kids[0]->names.size());
        out_.routines.resize(1);
        for (const auto& item : program.kids) {
            if (item->kind != K::Function) continue;
            index_[item->name] = new_routine();
        }
        for (const auto& item : program.kids) if (item->kind == K::Class) { nodes_[item->name] = item.get(); }
        for (const auto& [name, node] : nodes_) declare(*node);
        begin(0, program, "");
        for (const auto& item : program.kids) if (item->kind != K::Function) statement(*item);
        emit(Op::Nothing);
        emit(Op::Return);
        for (const auto& item : program.kids) {
            if (item->kind != K::Function) continue;
            begin(index_[item->name], *item, item->name);
            block(*item->kids[0]);
            emit(Op::Nothing);
            emit(Op::Return);
        }
        for (const auto& [name, node] : nodes_) define(*node, classes_[name]);
        return std::move(out_);
    }

private:
    struct Loop { std::vector<std::size_t> exits, continues; int blocks; };

    Program out_;
    std::vector<std::string> files_;
    std::map<std::string, int> index_, name_index_, classes_;
    std::map<std::string, const Node*> nodes_;   // the classes
    int owner_ = -1;                             // the class of the code being compiled
    Routine* now_ = nullptr;
    std::vector<Loop> loops_;
    int blocks_ = 0, line_ = 0;   // blocks_: the TRY and USING blocks around this place

    int new_routine() { out_.routines.emplace_back(); return static_cast<int>(out_.routines.size()) - 1; }

    // Gives a class its place, its parents first. The check has refused a loop.
    int declare(const Node& n)
    {
        if (const auto known = classes_.find(n.name); known != classes_.end()) return known->second;
        Class c;
        const auto parent = n.names.empty() ? nodes_.end() : nodes_.find(n.names[0]);
        if (parent != nodes_.end()) {
            const int at = declare(*parent->second);
            c = out_.classes[static_cast<std::size_t>(at)];
            c.parent = at;
        }
        else if (!n.names.empty()) c.workspace = true;   // the check lets only Workspace be no class here
        c.tables.insert(c.tables.end(), n.tables.begin(), n.tables.end());
        if (!n.text.empty()) c.table = n.text;
        if (const auto& t = n.tree; !t.empty())
            c.tree = TreeShape{t[0], t[1], t.size() > 2 ? t[2] : "", t.size() > 2 ? t[3] : "", t.size() > 4 ? t[4] : ""};
        c.name = c.title = n.name;
        for (std::size_t i = 1; i < c.title.size(); ++i)
            if (c.title[i] >= 'A' && c.title[i] <= 'Z') c.title[i] = static_cast<char>(c.title[i] - 'A' + 'a');
        for (const auto& member : n.kids) {
            if (member->kind != K::Data) c.members[member->name] = {member->kind, new_routine()};
            else if (!c.members.count(member->name)) c.members[member->name] = {K::Data, c.data++};
        }
        c.maker = new_routine();
        out_.classes.push_back(std::move(c));
        return classes_[n.name] = static_cast<int>(out_.classes.size()) - 1;
    }

    void define(const Node& n, int index)
    {
        const Class c = out_.classes[static_cast<std::size_t>(index)];
        for (const auto& member : n.kids) {
            if (member->kind == K::Data) continue;
            begin(c.members.at(member->name).at, *member, member->name);
            owner_ = index;
            if (member->kind == K::Method) { block(*member->kids[0]); emit(Op::Nothing); }
            else { line_ = member->line; value(*member->kids[0]); }
            emit(Op::Return);
        }
        // The maker: the starting values, those of the parents first, and then INIT.
        // Its locals are the arguments of INIT.
        begin(c.maker, n, c.name);
        std::vector<const Node*> family{&n};
        for (auto at = nodes_.end(); !family.back()->names.empty() && (at = nodes_.find(family.back()->names[0])) != nodes_.end();) family.push_back(at->second);
        const auto init = c.members.find("INIT");
        now_->parameters = now_->slots = init == c.members.end() ? 0 : init_parameters(family);
        for (auto at = family.rbegin(); at != family.rend(); ++at)
            for (const auto& member : (*at)->kids) {
                if (member->kind != K::Data) continue;
                line_ = member->line;
                now_->file = files_[static_cast<std::size_t>(member->file)];
                owner_ = classes_.at((*at)->name);
                if (member->kids.empty()) emit(Op::Nothing); else value(*member->kids[0]);
                emit(Op::SetData, c.members.at(member->name).at);
            }
        line_ = n.line;
        if (init != c.members.end()) emit(Op::Init, init->second.at, now_->parameters);
        emit(Op::This);
        emit(Op::Return);
    }
    static int init_parameters(const std::vector<const Node*>& family)
    {
        for (const Node* n : family)
            for (const auto& member : n->kids)
                if (member->kind == K::Method && member->name == "INIT") return static_cast<int>(member->names.size());
        return 0;
    }

    void begin(int index, const Node& n, const std::string& name)
    {
        now_ = &out_.routines[static_cast<std::size_t>(index)];
        now_->name = name;
        now_->parameters = static_cast<int>(n.names.size());
        now_->slots = n.slots;
        now_->file = files_[static_cast<std::size_t>(n.file)];
        loops_.clear();
        blocks_ = 0;
    }

    std::size_t emit(Op op, int a = 0, int b = 0, Space space = Space::None)
    {
        now_->code.push_back({op, a, b, line_, space});
        return now_->code.size() - 1;
    }
    int here() const { return static_cast<int>(now_->code.size()); }
    void aim(std::size_t jump) { now_->code[jump].b = here(); }
    int hidden(int count) { const int first = now_->slots; now_->slots += count; return first; }
    int name(const std::string& s)
    {
        const auto [at, fresh] = name_index_.emplace(s, static_cast<int>(out_.names.size()));
        if (fresh) out_.names.push_back(s);
        return at->second;
    }
    void constant(Value v)
    {
        out_.constants.push_back(std::move(v));
        emit(Op::Constant, static_cast<int>(out_.constants.size()) - 1);
    }

    void block(const Node& n) { for (const auto& kid : n.kids) statement(*kid); }
    void values(const Node& n, std::size_t from = 0) { for (std::size_t i = from; i < n.kids.size(); ++i) value(*n.kids[i]); }
    int count(const Node& n, std::size_t from = 0) const { return static_cast<int>(n.kids.size() - from); }

    void finish_loop(int again)
    {
        for (std::size_t at : loops_.back().continues) now_->code[at].b = again;
        for (std::size_t at : loops_.back().exits) aim(at);
        loops_.pop_back();
    }

    void statement(const Node& n)
    {
        line_ = n.line;
        switch (n.kind) {
        case K::Local: case K::Public:
            for (const auto& item : n.kids) {
                if (n.kind == K::Public && item->kids.empty()) continue;
                if (item->kids.empty()) emit(Op::Nothing); else value(*item->kids[0]);
                emit(Op::Store, item->slot, 0, item->space);
            }
            break;
        case K::Print: values(n); emit(Op::Print, count(n)); break;
        case K::If: {
            std::vector<std::size_t> done;
            std::size_t i = 0;
            for (; i + 1 < n.kids.size(); i += 2) {
                line_ = n.kids[i]->line;
                value(*n.kids[i]);
                const std::size_t skip = emit(Op::Unless, name("IF"));
                block(*n.kids[i + 1]);
                done.push_back(emit(Op::Jump));
                aim(skip);
            }
            if (i < n.kids.size()) block(*n.kids[i]);
            for (std::size_t at : done) aim(at);
            break;
        }
        case K::For: {
            values_before_block(n);
            if (n.kids.size() == 3) constant(number(1));
            const int slot = hidden(3);
            emit(Op::StartFor, slot);
            const int test = here();
            const std::size_t leave = emit(Op::TestFor, slot);
            emit(Op::Store, n.slot, 0, Space::Local);
            loop_body(n);
            const int step = here();
            line_ = n.line;
            emit(Op::StepFor, slot);
            emit(Op::Jump, 0, test);
            aim(leave);
            finish_loop(step);
            break;
        }
        case K::ForEach: {
            values_before_block(n);
            const int slot = hidden(2);
            emit(Op::StartEach, slot);
            const int test = here();
            const std::size_t leave = emit(Op::NextEach, slot);
            emit(Op::Store, n.slot, 0, Space::Local);
            loop_body(n);
            line_ = n.line;
            emit(Op::Jump, 0, test);
            aim(leave);
            finish_loop(test);
            break;
        }
        case K::Walk: {
            WalkPlan plan{n.text.find("NOCYCLE") != std::string::npos, n.text.find("BREADTH") != std::string::npos, {}};
            for (const auto& by : n.names) plan.order.emplace_back(by.substr(by[0] == '-'), by[0] == '-');
            out_.walks.push_back(std::move(plan));
            values_before_block(n);
            const int slot = hidden(1);
            emit(Op::StartWalk, slot, static_cast<int>(out_.walks.size()) - 1);
            const int test = here();
            const std::size_t leave = emit(Op::NextWalk, slot);
            emit(Op::Store, n.slot, 0, Space::Local);
            loop_body(n);
            line_ = n.line;
            emit(Op::Jump, 0, test);
            aim(leave);
            finish_loop(test);
            break;
        }
        case K::While: {
            const int test = here();
            value(*n.kids[0]);
            const std::size_t leave = emit(Op::Unless, name("WHILE"));
            loop_body(n);
            emit(Op::Jump, 0, test);
            aim(leave);
            finish_loop(test);
            break;
        }
        case K::Exit: case K::Continue: {
            Loop& loop = loops_.back();
            if (blocks_ > loop.blocks) emit(Op::Leave, blocks_ - loop.blocks);
            (n.kind == K::Exit ? loop.exits : loop.continues).push_back(emit(Op::Jump));
            break;
        }
        case K::Try: {
            const std::size_t handler = emit(Op::Try, n.slot);
            ++blocks_;
            block(*n.kids[0]);
            --blocks_;
            emit(Op::Leave, 1);
            const std::size_t done = emit(Op::Jump);
            aim(handler);
            block(*n.kids[1]);
            aim(done);
            break;
        }
        case K::Using:
            if (n.text == "=") {
                const Node& made = *n.kids[0];
                // Campus.From(db): the tables of a minidb, with the methods of the class.
                const bool from = made.kind == K::MethodCall && made.name == "FROM" && made.kids.size() == 2 && made.kids[0]->kind == K::Name;
                const std::string& title = from ? made.kids[0]->name : made.name;
                const auto c = from || made.kind == K::Call ? classes_.find(title) : classes_.end();
                const bool ok = c != classes_.end() && !index_.count(title) && out_.classes[static_cast<std::size_t>(c->second)].workspace;
                if (!ok || from) value(from && ok ? *made.kids[1] : made);   // the minidb
                else values(made);
                constant(Value{n.name});
                emit(!ok || from ? Op::UsingMinidb : Op::UsingClass, ok ? c->second : -1, ok && !from ? count(made) : 0);
                emit(Op::Store, n.slot, 0, Space::Local);
            } else {
                if (n.kids.size() > 1) value(*n.kids[0]);
                emit(Op::Using, n.slot, name(n.name), n.kids.size() > 1 ? Space::Local : Space::None);
            }
            ++blocks_;
            block(*n.kids.back());
            --blocks_;
            emit(Op::Leave, 1);
            break;
        case K::Transaction:
            emit(Op::Transaction);
            ++blocks_;
            block(*n.kids[0]);
            --blocks_;
            line_ = n.slot;
            emit(Op::Commit);
            break;
        case K::Sql:
            values(n);
            out_.queries.push_back(n.names);
            emit(Op::Sql, static_cast<int>(out_.queries.size()) - 1, count(n));
            break;
        case K::Open: for (const auto& table : n.names) emit(Op::OpenTable, name(table)); break;
        case K::Return:
            if (n.kids.empty()) emit(Op::Nothing); else value(*n.kids[0]);
            emit(Op::Return);
            break;
        case K::Throw: values(n); emit(Op::Throw, count(n)); break;
        case K::Do: values(n); emit(Op::Do, name(n.text), count(n)); break;
        case K::CallLine: value(*n.kids[0]); emit(Op::Drop); break;
        case K::Assign: {
            const Node& target = *n.kids[0];
            value(*n.kids[1]);
            if (target.kind == K::Name) { emit(Op::Store, target.slot, 0, target.space); break; }
            value(*target.kids[0]);
            if (target.kind == K::Member) { emit(Op::StoreMember, name(target.name)); break; }
            values(target, 1);
            emit(Op::StoreElement, count(target, 1));
            break;
        }
        default: break;   // the check refuses what this build does not run
        }
    }

    void values_before_block(const Node& n) { for (std::size_t i = 0; i + 1 < n.kids.size(); ++i) value(*n.kids[i]); }
    void loop_body(const Node& n)
    {
        loops_.push_back({{}, {}, blocks_});
        block(*n.kids.back());
    }

    // `n` is a member of a class itself, as Student.Find. The check has left its name without a place.
    bool of_class(const Node& n)
    {
        if (n.kids[0]->kind != K::Name || n.kids[0]->space != Space::None) return false;
        const int at = classes_.at(n.kids[0]->name);
        if (n.kind == K::MethodCall && !out_.classes[static_cast<std::size_t>(at)].table.empty() &&
            (n.name == "FIND" || n.name == "ALL" || n.name == "NEW")) {
            values(n, 1);
            emit(n.name == "FIND" ? Op::Find : n.name == "ALL" ? Op::All : Op::NewRow, at, count(n, 1));
            return true;
        }
        emit(Op::OfClass, at, name(n.name));
        return true;
    }

    void value(const Node& n)
    {
        switch (n.kind) {
        case K::Number: {
            Exact d;
            if (!dottalk::expr::parse_exact_decimal(n.text, d)) raise(Message::DotNumberRange, {}, n.line);
            constant(d);
            break;
        }
        case K::Text: constant(n.text); break;
        case K::Date: { Value d; parse_date(n.text, d); constant(d); break; }
        case K::True: constant(true); break;
        case K::False: constant(false); break;
        case K::Null: emit(Op::Nothing); break;
        case K::Name: emit(Op::Load, n.slot, 0, n.space); break;
        case K::Group: value(*n.kids[0]); break;
        case K::Or: case K::And: {
            const int is_or = n.kind == K::Or;
            std::vector<std::size_t> known;
            value(*n.kids[0]);
            for (std::size_t i = 1; i < n.kids.size(); ++i) {
                known.push_back(emit(Op::Decide, is_or));
                value(*n.kids[i]);
                emit(Op::Combine, is_or);
            }
            for (std::size_t at : known) aim(at);
            break;
        }
        case K::Not: value(*n.kids[0]); emit(Op::Invert); break;
        case K::IsNull: value(*n.kids[0]); emit(Op::IsNull); break;
        case K::IsNotNull: value(*n.kids[0]); emit(Op::IsNotNull); break;
        case K::Compare: values(n); emit(Op::Compare, name(n.name)); break;
        case K::Sum: case K::Product:
            value(*n.kids[0]);
            for (std::size_t i = 1; i < n.kids.size(); ++i) { value(*n.kids[i]); emit(Op::Arithmetic, n.text[i - 1]); }
            break;
        case K::Minus: value(*n.kids[0]); emit(Op::Negate); break;
        case K::Plus: value(*n.kids[0]); emit(Op::Check); break;
        case K::ArrayOf: values(n); emit(Op::MakeArray, count(n)); break;
        case K::Index: values(n); emit(Op::Index, count(n, 1)); break;
        case K::This: emit(Op::This); break;
        case K::Member:
            if (of_class(n)) break;
            value(*n.kids[0]); emit(Op::Member, name(n.name)); break;
        case K::MethodCall:
            if (of_class(n)) break;
            if (n.kids[0]->kind == K::Super) {
                const int parent = out_.classes[static_cast<std::size_t>(owner_)].parent;
                const Member* m = parent < 0 ? nullptr : find_member(out_.classes[static_cast<std::size_t>(parent)], n.name);
                if (!m && !out_.classes[static_cast<std::size_t>(owner_)].table.empty() && (n.name == "SAVE" || n.name == "DELETE")) {
                    values(n, 1);
                    emit(Op::OwnRow, name(n.name), count(n, 1));
                    break;
                }
                if (!m || m->kind != K::Method) { emit(Op::OfClass, parent < 0 ? owner_ : parent, name(n.name)); break; }
                values(n, 1);
                emit(Op::Super, m->at, count(n, 1));
                break;
            }
            values(n);
            emit(Op::CallMember, name(n.name), count(n, 1)); break;
        case K::CallValue: value(*n.kids[0]); emit(Op::CallValue); break;
        case K::Call: {
            values(n);
            const auto f = index_.find(n.name);
            if (f != index_.end()) emit(Op::Call, f->second, count(n));
            else if (const auto c = classes_.find(n.name); c != classes_.end()) emit(Op::New, c->second, count(n));
            else emit(Op::CallBuiltin, name(n.name), count(n));
            break;
        }
        case K::Query:
            values(n);
            out_.queries.push_back(n.names);
            emit(Op::Query, static_cast<int>(out_.queries.size()) - 1, count(n));
            break;
        default: break;
        }
    }
};

// What CATCH gives the program (DL49).
class CaughtError final : public Object {
public:
    explicit CaughtError(Error e) : error(std::move(e)) {}
    std::string title() const override { return "Error"; }
    Value get(const std::string& name) const override
    {
        if (name == "CODE") return error.code;
        if (name == "MESSAGE") return error.text;
        if (name == "LINE") return number(error.line);
        if (name == "FILE") return error.file;
        return Object::get(name);
    }
    const Error error;
};

// A program that runs, or has run: its objects keep it, so that their methods
// work in the program that got them through DO.
struct Module {
    explicit Module(Program p)
        : program(std::move(p)), file(static_cast<std::size_t>(program.file_slots)),
          globals(static_cast<std::size_t>(program.global_slots)) {}
    const Program program;
    std::vector<Value> file, globals;
};
using ModuleRef = std::shared_ptr<Module>;

// An object of a class that the program defines.
class Instance final : public Object {
public:
    Instance(ModuleRef m, const Class& c) : module(std::move(m)), type(c), data(static_cast<std::size_t>(c.data)) {}
    ~Instance() override { let_go(std::move(data)); }
    std::string title() const override { return type.title; }
    void hand_over(std::vector<Value>& out) override
    {
        for (Value& v : data) out.push_back(std::move(v));
        data.clear();
    }
    const Member* member(const std::string& name) const { return find_member(type, name); }
    [[noreturn]] void missing(const std::string& name) const { raise(Message::DotMember, {{"kind", type.title}, {"name", name}}); }

    const ModuleRef module;
    const Class& type;
    std::vector<Value> data;
    std::shared_ptr<WorkspaceObject> workspace;   // of a workspace class
    TableRowRef row;                              // of a class over a table
};
using InstanceRef = std::shared_ptr<Instance>;

// What All() gives. The machine makes an object of a row when it is asked for.
class RowSet final : public Object {
public:
    RowSet(ModuleRef m, const Class& c, std::shared_ptr<TableRows> r) : module(std::move(m)), type(c), rows(std::move(r)) {}
    std::string title() const override { return "Result"; }
    Value get(const std::string& name) const override
    {
        if (name == "COUNT") return number(static_cast<long long>(size()));
        if (name != "COLUMNS") return Object::get(name);
        auto names = std::make_shared<Array>();
        for (const auto& c : rows->layout->columns) names->items.push_back(c);
        return names;
    }
    bool is_list() const override { return true; }
    std::size_t size() const { return rows->rows.rows.size(); }

    const ModuleRef module;
    const Class& type;
    const std::shared_ptr<TableRows> rows;
};

// One use of a row in a WALK or in Children() (DL79). The machine makes the object of
// the row when a method or another member of the class is asked for.
class Visit final : public Object {
public:
    Visit(ModuleRef m, const Class& c, TreeNodeRef n, std::shared_ptr<Visit> a, Value q)
        : module(std::move(m)), type(c), depth(a ? a->depth + 1 : 0), quantity(std::move(q)), node(std::move(n)), above(std::move(a)) {}
    ~Visit() override
    {
        std::vector<Value> rest;
        hand_over(rest);
        let_go(std::move(rest));
    }
    std::string title() const override { return type.title; }
    static bool has(const std::string& name)
    {
        return name == "DEPTH" || name == "PATH" || name == "QUANTITY" || name == "PATHQUANTITY" || name == "LOOPSKIPPED" || name == "ROW";
    }
    static bool answers(const std::string& name) { return name == "PARENT" || name == "ROOT" || name == "CHILDREN"; }
    Value get(const std::string& name) const override
    {
        if (name == "DEPTH") return number(static_cast<long long>(depth));
        if (name == "PATH") return path();
        if (name == "QUANTITY") return quantity;
        if (name == "LOOPSKIPPED") return loop_skipped;
        if (name == "ROW") return node->object;
        if (name != "PATHQUANTITY") return Object::get(name);
        Value all = number(1);
        for (const Visit* at = this; at; at = at->above.get()) all = arithmetic('*', all, at->quantity);
        return all;
    }
    std::string path() const
    {
        std::vector<const Value*> keys;
        for (const Visit* at = this; at; at = at->above.get()) keys.push_back(&at->node->key);
        std::string out;
        for (auto at = keys.rbegin(); at != keys.rend(); ++at) out += (out.empty() ? "" : "/") + show(**at);
        return out;
    }
    void hand_over(std::vector<Value>& out) override
    {
        if (above) out.push_back(ObjectRef(std::move(above)));
        if (node && node.use_count() == 1 && node->object) out.push_back(std::move(node->object));
        above = nullptr;
        node = nullptr;
    }

    const ModuleRef module;
    const Class& type;
    const std::size_t depth;
    const Value quantity;
    TreeNodeRef node;
    std::shared_ptr<Visit> above;
    bool loop_skipped = false;
};
using VisitRef = std::shared_ptr<Visit>;

// A WALK that is going on.
class Walk final : public Object {
public:
    Walk(const WalkPlan& p, Tree t, VisitRef first) : plan(p), tree(std::move(t)), waiting{std::move(first)} {}
    std::string title() const override { return "Walk"; }

    // The next visit, or null. Its children are looked at first, so that LoopSkipped is known.
    VisitRef next()
    {
        constexpr std::size_t limit = dottalk::build::dot_max_tree_depth;
        if (too_deep) raise(Message::TreeDepth, {{"limit", std::to_string(limit)}});
        if (waiting.empty()) return nullptr;
        VisitRef visit = std::move(waiting.front());
        waiting.pop_front();
        std::vector<VisitRef> below;
        for (const TreeChild& child : tree.below(visit->node->key)) {
            bool loop = false;
            for (const Visit* at = visit.get(); at && !loop; at = at->above.get()) loop = same_key(at->node->key, child.node->key);
            if (loop && !plan.no_cycle) raise(Message::TreeLoop, {{"path", visit->path() + "/" + show(child.node->key)}});
            if (loop) visit->loop_skipped = true;
            else below.push_back(std::make_shared<Visit>(visit->module, visit->type, child.node, visit, child.quantity));
        }
        too_deep = !below.empty() && visit->depth >= limit;
        if (!too_deep) waiting.insert(plan.breadth ? waiting.end() : waiting.begin(), below.begin(), below.end());
        return visit;
    }

    const WalkPlan& plan;
    const Tree tree;
    std::deque<VisitRef> waiting;
    bool too_deep = false;
};

// The programs that run now, one inside the other, and the objects of them all.
// Not static members of Machine: MSVC warns (C5046) about those in an unnamed namespace.
class Machine;
thread_local std::vector<Machine*> running;
thread_local std::vector<std::weak_ptr<Instance>> born;
thread_local std::size_t look_at = 10000;   // so many call for drop_unreachable()

class Machine {
public:
    Machine(Program program, std::string file, std::vector<Value> values)
        : module_(std::make_shared<Module>(std::move(program))), given_(std::move(values))
    {
        const auto expected = static_cast<std::size_t>(module_->program.parameters);
        if (given_.size() != expected)
            raise(Message::FuncParamCount, {{"name", file}, {"expected", std::to_string(expected)},
                                            {"actual", std::to_string(given_.size())}}, 1);
        std::copy(given_.begin(), given_.end(), module_->file.begin());
        running.push_back(this);
    }

    ~Machine()
    {
        unwind(0);
        // Globals last as long as their program (DL104). An object may outlive it, if
        // the caller got it; its methods then find them NULL.
        frames_.clear();
        let_go(std::move(stack_));
        empty(*module_);
        for (auto at = opened_.rbegin(); at != opened_.rend(); ++at) transaction::close_table(at->first, at->second);
        running.erase(std::find(running.begin(), running.end(), this));
        if (running.empty()) drop_unreachable();
    }

    void run()
    {
        enter(module_, 0, 0);
        while (!frames_.empty()) {
            try {
                while (!frames_.empty()) step();
            } catch (Error& e) {
                if (e.line == 0) e.line = line_;
                if (e.file.empty()) e.file = frames_.back().routine->file;
                std::size_t keep = blocks_.size();
                while (keep > 0 && !blocks_[keep - 1].is_try()) --keep;
                unwind(keep);
                if (blocks_.empty()) throw;
                const Block h = blocks_.back();
                blocks_.pop_back();
                frames_.resize(h.frame + 1);
                stack_.resize(h.height);
                frames_.back().next = h.at;
                stack_[frames_.back().base + static_cast<std::size_t>(h.slot)] = std::make_shared<CaughtError>(std::move(e));
            }
        }
    }

private:
    // `fills`: the result of this call becomes the object of a row in a tree.
    struct Frame { const Routine* routine; std::size_t next, base, calls; ModuleRef module; InstanceRef self; TreeNodeRef fills = nullptr; };
    // An open TRY, USING or TRANSACTION block. For TRY: where CATCH starts, and its variable.
    // For a method of a workspace class that runs while another one is current: the way back.
    struct Block {
        std::size_t frame, height, at;
        int slot;
        std::shared_ptr<WorkspaceObject> workspace;
        std::optional<cli::temporary_workspace::Entered> back;
        bool transaction = false;
        bool is_try() const { return !workspace && !back && !transaction; }
    };

    const ModuleRef module_;
    const std::vector<Value> given_;      // what the caller handed over, and may see afterwards
    std::vector<Value> stack_;
    std::vector<Frame> frames_;
    std::vector<Block> blocks_;
    std::vector<std::pair<std::uint64_t, std::string>> opened_;   // tables that a class opened, and their workspaces
    int line_ = 0;

    // Leaves every block after the first `keep`, innermost first. A transaction among
    // them is rolled back before that, so the workspaces inside it can close.
    void leave_blocks(std::size_t keep)
    {
        if (std::any_of(blocks_.begin() + static_cast<std::ptrdiff_t>(keep), blocks_.end(), [](const Block& b) { return b.transaction; })) transaction::rollback();
        while (blocks_.size() > keep) {
            if (blocks_.back().workspace) blocks_.back().workspace->close();
            if (blocks_.back().back) cli::temporary_workspace::go_back(*blocks_.back().back);
            blocks_.pop_back();
        }
    }
    // The same after an error. A workspace with changes of a transaction further out
    // cannot stay, so that transaction is lost.
    void unwind(std::size_t keep)
    {
        try { leave_blocks(keep); } catch (const Error& e) {
            transaction::give_up(e);
            leave_blocks(keep);
        }
    }

    Value pop()
    {
        Value v = std::move(stack_.back());
        stack_.pop_back();
        return v;
    }
    std::vector<Value> pop(int count)
    {
        const auto from = stack_.end() - count;
        std::vector<Value> out(std::make_move_iterator(from), std::make_move_iterator(stack_.end()));
        stack_.erase(from, stack_.end());
        return out;
    }
    void push(Value v) { stack_.push_back(std::move(v)); }

    static void empty(Module& m)
    {
        let_go(std::exchange(m.file, std::vector<Value>(m.file.size())));
        let_go(std::exchange(m.globals, std::vector<Value>(m.globals.size())));
    }

    // Objects may point at each other in a circle, which counting references never
    // frees. This empties those that no running program can reach any more.
    static void drop_unreachable()
    {
        std::set<const void*> seen;
        std::vector<const Value*> rest;
        const auto all = [&](const std::vector<Value>& values) { for (const Value& v : values) rest.push_back(&v); };
        const auto module = [&](const ModuleRef& m) {
            if (m && seen.insert(m.get()).second) { all(m->file); all(m->globals); }
        };
        const auto instance = [&](const Instance* o) {
            if (o && seen.insert(o).second) { all(o->data); module(o->module); }
        };
        const auto node = [&](const TreeNodeRef& n) { instance(dynamic_cast<const Instance*>(n->object.get())); };
        const auto visit = [&](const Visit* at) {
            for (; at && seen.insert(at).second; at = at->above.get()) { node(at->node); module(at->module); }
        };
        for (const Machine* m : running) {
            module(m->module_);
            all(m->given_);
            all(m->stack_);
            for (const Frame& f : m->frames_) { module(f.module); instance(f.self.get()); }
        }
        while (!rest.empty()) {
            const Value* v = rest.back();
            rest.pop_back();
            if (auto* a = std::get_if<ArrayRef>(v)) { if (seen.insert(a->get()).second) all((*a)->items); }
            else if (auto* o = std::get_if<ObjectRef>(v)) {
                instance(dynamic_cast<const Instance*>(o->get()));
                visit(dynamic_cast<const Visit*>(o->get()));
                if (auto* walk = dynamic_cast<const Walk*>(o->get()); walk && seen.insert(walk).second) {
                    for (const auto& n : walk->tree.nodes()) node(n);
                    for (const auto& w : walk->waiting) visit(w.get());
                }
            }
        }
        std::vector<InstanceRef> lost;
        std::vector<std::weak_ptr<Instance>> kept;
        for (const auto& weak : born)
            if (InstanceRef o = weak.lock()) { if (seen.count(o.get())) kept.push_back(weak); else lost.push_back(std::move(o)); }
        born = std::move(kept);
        look_at = std::max<std::size_t>(10000, 2 * born.size());
        std::vector<Value> values;
        for (const auto& o : lost) {
            o->hand_over(values);
            if (!seen.count(o->module.get())) empty(*o->module);   // its program is over
        }
        let_go(std::move(values));
    }

    // The arguments are on the stack and become the first locals. `self` is THIS.
    void enter(ModuleRef module, int index, int arguments, InstanceRef self = nullptr, bool counts = true)
    {
        const Routine& r = module->program.routines[static_cast<std::size_t>(index)];
        if (r.parameters != arguments)
            raise(Message::FuncParamCount, {{"name", r.name}, {"expected", std::to_string(r.parameters)}, {"actual", std::to_string(arguments)}});
        // Calls of both languages count together (DL44). The top of the file is no call.
        const std::size_t calls = frames_.empty() ? 0 : frames_.back().calls + counts;
        if (calls + dottalk::dotscript::active_call_depth() > dottalk::dotscript::kDotScriptMaxCallDepth)
            raise(Message::FuncDepth, {{"name", r.name}, {"limit", std::to_string(dottalk::dotscript::kDotScriptMaxCallDepth)}});
        const std::size_t base = stack_.size() - static_cast<std::size_t>(arguments);
        stack_.resize(base + static_cast<std::size_t>(r.slots));
        frames_.push_back({&r, 0, base, calls, std::move(module), std::move(self), nullptr});
    }

    Value& place(const Instruction& i)
    {
        const auto slot = static_cast<std::size_t>(i.a);
        Module& m = *frames_.back().module;
        return i.space == Space::File ? m.file[slot] : i.space == Space::Global ? m.globals[slot] : local(i.a);
    }
    Value& local(int slot) { return stack_[frames_.back().base + static_cast<std::size_t>(slot)]; }
    const Program& program() const { return frames_.back().module->program; }
    const std::string& name(int at) const { return program().names[static_cast<std::size_t>(at)]; }

    // A new object of class `c`. The arguments of its INIT are on the stack.
    void make(const Class& c, int arguments, std::shared_ptr<WorkspaceObject> workspace)
    {
        auto o = std::make_shared<Instance>(frames_.back().module, c);
        o->workspace = std::move(workspace);
        born.push_back(o);
        enter(o->module, c.maker, arguments, o);
    }

    // A class over a table uses the one of the current workspace, and opens it there
    // for as long as the program runs (DL64).
    const std::string& table_of(const Class& c) { return opened(c.table); }
    const std::string& opened(const std::string& table)
    {
        namespace tw = cli::temporary_workspace;
        if (!tw::has_table(tw::current(), table)) {
            open_table(table);
            opened_.emplace_back(tw::current(), table);
        }
        return table;
    }

    // Puts the object of a row on the stack, or NULL.
    void push_row(const ModuleRef& module, const Class& c, TableRowRef row)
    {
        if (!row) { push({}); return; }
        InstanceRef o = object_of_row(module, c, std::move(row));
        if (c.data == 0) push(ObjectRef(std::move(o)));
        else enter(module, c.maker, 0, o);
    }
    InstanceRef object_of_row(const ModuleRef& module, const Class& c, TableRowRef row)
    {
        for (const auto& column : row->layout().columns)
            if (c.members.count(column)) raise(Message::DotFieldClash, {{"name", column}, {"table", c.table}});
        if (born.size() >= look_at) drop_unreachable();
        auto o = std::make_shared<Instance>(module, c);
        o->row = std::move(row);
        if (c.data != 0) born.push_back(o);
        return o;
    }

    // True when the row of `visit` has its object. Else its maker runs now, and the
    // instruction that asked comes again after it.
    bool has_object(const Visit& visit)
    {
        TreeNode& node = *visit.node;
        if (node.object) return true;
        InstanceRef o = object_of_row(visit.module, visit.type, node.row);
        if (visit.type.data == 0) { node.object = std::move(o); return true; }
        --frames_.back().next;
        enter(visit.module, visit.type.maker, 0, o);
        frames_.back().fills = visit.node;
        return false;
    }

    // What a program does with a visit, it does with the object of its row, except
    // for the members of the visit itself. False: the instruction comes again.
    enum class Use { Read, Write, Call };
    bool settle(Value& target, const std::string& member, Use use)
    {
        const auto* o = std::get_if<ObjectRef>(&target);
        const auto* visit = o ? dynamic_cast<const Visit*>(o->get()) : nullptr;
        if (!visit) return true;
        const bool own = use == Use::Call ? Visit::answers(member) : Visit::has(member);
        if (own && !(member == "ROW" && use == Use::Read)) return true;
        if (!has_object(*visit)) return false;
        if (!own) target = Value(ObjectRef(visit->node->object));
        return true;
    }

    Tree read_tree(const Class& c, const TreeNodeRef& top, const TreeOrder& order, std::size_t levels)
    {
        if (!c.tree->link.empty()) opened(c.tree->link);
        return Tree(table_of(c), *c.tree, order, top, levels);
    }

    // The visit of a row that the program has: the top of a WALK, or above what Children() gives.
    VisitRef top_visit(const ObjectRef& object)
    {
        const auto o = std::dynamic_pointer_cast<Instance>(object);
        if (!o || !o->row || !o->type.tree) return nullptr;
        TreeNodeRef node = tree_node(*o->type.tree, o->row);
        node->object = object;
        return std::make_shared<Visit>(o->module, o->type, std::move(node), nullptr, number(1));
    }
    Value children(const VisitRef& visit)
    {
        const Tree tree = read_tree(visit->type, visit->node, {}, 1);
        auto out = std::make_shared<Array>();
        for (const TreeChild& child : tree.below(visit->node->key))
            out->items.push_back(ObjectRef(std::make_shared<Visit>(visit->module, visit->type, child.node, visit, child.quantity)));
        return out;
    }

    static void no_arguments(const std::string& name, int given)
    {
        if (given != 0) raise(Message::FuncParamCount, {{"name", name}, {"expected", "0"}, {"actual", std::to_string(given)}});
    }

    // Save() and Delete() of a row. The arguments are on the stack.
    void own_row(const InstanceRef& o, const std::string& name, int arguments)
    {
        no_arguments(name, arguments);
        (void)table_of(o->type);
        if (name == "SAVE") o->row->save(); else o->row->remove();
        push({});
    }

    // Runs a member of `o`, found as `m`. The arguments are on the stack.
    void run_member(const InstanceRef& o, const Member& m, int arguments)
    {
        cli::temporary_workspace::Entered back;
        if (o->workspace && o->workspace->visit(back)) blocks_.push_back({frames_.size(), stack_.size(), 0, 0, nullptr, back});
        enter(o->module, m.at, arguments, o);
    }

    static std::shared_ptr<WorkspaceObject> workspace_of(const Value& v)
    {
        const auto* o = std::get_if<ObjectRef>(&v);
        if (!o) return nullptr;
        if (const auto instance = std::dynamic_pointer_cast<Instance>(*o)) return instance->workspace;
        return std::dynamic_pointer_cast<WorkspaceObject>(*o);
    }
    // The workspace behind `o` answers `member`, unless its class has one of that name (DL73).
    static bool asks_workspace(const Instance& o, const std::string& member)
    {
        if (!o.workspace) return false;
        o.workspace->need_open();
        return !o.member(member) && WorkspaceObject::has(member);
    }


    Object& object(const Value& v, const std::string& member)
    {
        if (is_null(v)) raise(Message::DotNullObject, {{"name", member}});
        auto* o = std::get_if<ObjectRef>(&v);
        if (!o) raise(Message::DotMember, {{"kind", kind_of(v)}, {"name", member}});
        return **o;
    }

    void step()
    {
        Frame& frame = frames_.back();
        const Instruction& i = frame.routine->code[frame.next++];
        line_ = i.line;
        const auto jump = [&] { frame.next = static_cast<std::size_t>(i.b); };
        switch (i.op) {
        case Op::Constant: push(program().constants[static_cast<std::size_t>(i.a)]); break;
        case Op::Nothing: push({}); break;
        case Op::Load: push(place(i)); break;
        case Op::Store: { Value v = pop(); place(i) = std::move(v); break; }
        case Op::Drop: pop(); break;
        case Op::Arithmetic: { const Value b = pop(), a = pop(); push(arithmetic(static_cast<char>(i.a), a, b)); break; }
        case Op::Negate: push(negate(pop())); break;
        case Op::Check: { Value v = pop(); if (!is_null(v) && !is_number(v)) wrong_kind("+", v); push(std::move(v)); break; }
        case Op::Invert: { const Value v = logical("NOT", pop()); push(is_null(v) ? Value{} : Value{!is_true(v)}); break; }
        case Op::Compare: { const Value b = pop(), a = pop(); push(compare(name(i.a), a, b)); break; }
        case Op::IsNull: push(is_null(pop())); break;
        case Op::IsNotNull: push(!is_null(pop())); break;
        case Op::Decide: {
            const Value& v = stack_.back();
            logical(i.a ? "OR" : "AND", v);
            if (!is_null(v) && is_true(v) == (i.a == 1)) jump();
            break;
        }
        case Op::Combine: {
            const Value b = logical(i.a ? "OR" : "AND", pop()), a = pop();
            const bool stop = i.a == 1;
            push(!is_null(b) && is_true(b) == stop ? Value{stop} : is_null(a) || is_null(b) ? Value{} : Value{!stop});
            break;
        }
        case Op::Jump: jump(); break;
        case Op::Unless: if (!is_true(logical(name(i.a), pop()))) jump(); break;
        case Op::MakeArray: push(std::make_shared<Array>(pop(i.a))); break;
        case Op::Index: {
            const std::vector<Value> at = pop(i.a);
            Value v = pop();
            for (const Value& index : at) { Value next = element(v, index); v = std::move(next); }
            push(std::move(v));
            break;
        }
        case Op::StoreElement: {
            const std::vector<Value> at = pop(i.a);
            Value owner = pop(), v = pop();
            for (std::size_t k = 0; k + 1 < at.size(); ++k) { Value next = element(owner, at[k]); owner = std::move(next); }
            store(owner, at.back(), std::move(v));
            break;
        }
        case Op::Member: {
            if (const auto* o = std::get_if<ObjectRef>(&stack_.back())) {   // a field of a visit needs no object
                const auto* visit = dynamic_cast<const Visit*>(o->get());
                if (const Value* field = visit && !Visit::has(name(i.a)) ? visit->node->row->field(name(i.a)) : nullptr) {
                    stack_.back() = Value(*field);
                    break;
                }
            }
            if (!settle(stack_.back(), name(i.a), Use::Read)) break;
            const Value v = pop();
            if (const auto* a = std::get_if<ArrayRef>(&v); a && name(i.a) == "COUNT") { push(number(static_cast<long long>((*a)->items.size()))); break; }
            Object& owner = object(v, name(i.a));
            const InstanceRef o = std::dynamic_pointer_cast<Instance>(std::get<ObjectRef>(v));
            if (!o) { push(owner.get(name(i.a))); break; }
            if (asks_workspace(*o, name(i.a))) { push(o->workspace->get(name(i.a))); break; }
            if (const Value* field = o->row ? o->row->field(name(i.a)) : nullptr) { push(*field); break; }
            const Member* m = o->member(name(i.a));
            if (!m || m->kind == K::Method) o->missing(name(i.a));
            if (m->kind == K::Data) push(o->data[static_cast<std::size_t>(m->at)]);
            else run_member(o, *m, 0);
            break;
        }
        case Op::StoreMember: {
            if (!settle(stack_.back(), name(i.a), Use::Write)) break;
            const Value owner = pop();
            Value v = pop();
            if (std::holds_alternative<ArrayRef>(owner) && name(i.a) == "COUNT") raise(Message::DotReadOnly, {{"name", "COUNT"}});
            Object& target = object(owner, name(i.a));
            auto* o = dynamic_cast<Instance*>(&target);
            if (!o) target.put(name(i.a));
            if (asks_workspace(*o, name(i.a))) raise(Message::DotReadOnly, {{"name", name(i.a)}});
            if (o->row && o->row->field(name(i.a))) { o->row->set(name(i.a), std::move(v)); break; }
            const Member* m = o->member(name(i.a));
            if (!m || m->kind == K::Method) o->missing(name(i.a));
            if (m->kind != K::Data || o != frame.self.get()) raise(Message::DotReadOnly, {{"name", name(i.a)}});
            o->data[static_cast<std::size_t>(m->at)] = std::move(v);
            break;
        }
        case Op::This: push(ObjectRef(frame.self)); break;
        case Op::SetData: { Value v = pop(); frame.self->data[static_cast<std::size_t>(i.a)] = std::move(v); break; }
        case Op::New: {
            if (born.size() >= look_at) drop_unreachable();
            const Class& c = program().classes[static_cast<std::size_t>(i.a)];
            if (!c.table.empty()) raise(Message::DotContext, {{"word", c.title + "()"}, {"context", message(Message::DotForTableClass)}});
            if (c.workspace) raise(Message::DotContext, {{"word", c.title + "()"}, {"context", message(Message::DotOutsideUsingLine)}});
            make(c, i.b, nullptr);
            break;
        }
        case Op::UsingMinidb: {
            const Value called = pop(), v = pop();
            const auto* o = std::get_if<ObjectRef>(&v);
            const auto db = o ? std::dynamic_pointer_cast<MiniDb>(*o) : nullptr;
            if (!db) wrong_kind("USING WORKSPACE", v);
            auto workspace = std::make_shared<WorkspaceObject>(std::get<std::string>(called), nullptr);
            blocks_.push_back({frames_.size() - 1, stack_.size(), 0, 0, workspace, {}});
            db->open();
            if (i.a < 0) { push(ObjectRef(workspace)); break; }
            const Class& c = program().classes[static_cast<std::size_t>(i.a)];
            for (const auto& table : c.tables) open_table(table);
            make(c, 0, std::move(workspace));
            break;
        }
        case Op::UsingClass: {
            const Value v = pop();
            const Class& c = program().classes[static_cast<std::size_t>(i.a)];
            auto workspace = std::make_shared<WorkspaceObject>(std::get<std::string>(v), nullptr);
            blocks_.push_back({frames_.size() - 1, stack_.size(), 0, 0, workspace, {}});
            for (const auto& table : c.tables) open_table(table);
            make(c, i.b, std::move(workspace));
            break;
        }
        case Op::Init: {
            for (int k = 0; k < i.b; ++k) { Value v = local(k); push(std::move(v)); }
            enter(frame.module, i.a, i.b, frame.self, false);   // making the object is one call
            break;
        }
        case Op::Super: enter(frame.module, i.a, i.b, frame.self); break;
        case Op::Find: {
            const std::vector<Value> key = pop(i.b);
            const Class& c = program().classes[static_cast<std::size_t>(i.a)];
            push_row(frame.module, c, find_row(table_of(c), key));
            break;
        }
        case Op::NewRow: {
            no_arguments("New", i.b);
            const Class& c = program().classes[static_cast<std::size_t>(i.a)];
            push_row(frame.module, c, new_row(table_of(c)));
            break;
        }
        case Op::All: {
            no_arguments("All", i.b);
            const Class& c = program().classes[static_cast<std::size_t>(i.a)];
            push(std::make_shared<RowSet>(frame.module, c, all_rows(table_of(c))));
            break;
        }
        case Op::OwnRow: own_row(InstanceRef(frame.self), name(i.a), i.b); break;
        case Op::OfClass:
            raise(Message::DotMember, {{"kind", program().classes[static_cast<std::size_t>(i.a)].title}, {"name", name(i.b)}});
        case Op::CallMember: {
            Value& target = *(stack_.end() - i.b - 1);
            object(target, name(i.a));
            if (!settle(target, name(i.a), Use::Call)) break;
            if (const auto visit = std::dynamic_pointer_cast<Visit>(std::get<ObjectRef>(target))) {
                no_arguments(name(i.a), i.b);
                VisitRef at = name(i.a) == "PARENT" ? visit->above : visit;
                if (name(i.a) == "ROOT") while (at->above) at = at->above;
                Value answer = name(i.a) == "CHILDREN" ? children(visit) : at ? Value(ObjectRef(at)) : Value();
                stack_.back() = std::move(answer);
                break;
            }
            if (const InstanceRef o = std::dynamic_pointer_cast<Instance>(std::get<ObjectRef>(target))) {
                if (asks_workspace(*o, name(i.a))) {
                    const std::vector<Value> args = pop(i.b);
                    pop();
                    push(o->workspace->call(name(i.a), args));
                    break;
                }
                const Member* m = o->member(name(i.a));
                if (!m && o->row && (name(i.a) == "SAVE" || name(i.a) == "DELETE")) {
                    no_arguments(name(i.a), i.b);
                    pop();
                    own_row(o, name(i.a), 0);
                    break;
                }
                if (!m && o->row && name(i.a) == "MEMO") {
                    const std::string field = memo_field(pop(i.b));
                    stack_.back() = o->row->memo(field);
                    break;
                }
                if (!m && name(i.a) == "CHILDREN") {
                    if (const VisitRef top = top_visit(o)) {
                        no_arguments(name(i.a), i.b);
                        stack_.back() = children(top);
                        break;
                    }
                }
                if (!m || m->kind != K::Method) o->missing(name(i.a));
                stack_.erase(stack_.end() - i.b - 1);
                run_member(o, *m, i.b);
                break;
            }
            const std::vector<Value> args = pop(i.b);
            const Value v = pop();
            if (const auto set = std::dynamic_pointer_cast<RowSet>(std::get<ObjectRef>(v))) {
                if (name(i.a) == "FIRST" && args.empty()) { push_row(set->module, set->type, set->size() ? set->rows->at(0) : nullptr); break; }
                if (name(i.a) == "ROW" && args.size() == 1) { push_row(set->module, set->type, set->rows->at(position(args[0], set->size()))); break; }
            }
            push(object(v, name(i.a)).call(name(i.a), args));
            break;
        }
        case Op::CallValue: wrong_kind("( )", pop());
        case Op::Call: enter(frame.module, i.a, i.b); break;
        case Op::CallBuiltin: { const std::vector<Value> args = pop(i.b); push(call_builtin(name(i.a), args)); break; }
        case Op::Return: {
            Value v = pop();
            std::size_t keep = blocks_.size();
            while (keep > 0 && blocks_[keep - 1].frame + 1 >= frames_.size()) --keep;
            leave_blocks(keep);
            const TreeNodeRef fills = std::move(frame.fills);
            stack_.resize(frame.base);
            frames_.pop_back();
            if (fills) fills->object = std::get<ObjectRef>(v);
            else if (!frames_.empty()) push(std::move(v));
            break;
        }
        case Op::Print: {
            std::string line;
            bool first = true;
            for (const Value& v : pop(i.a)) { if (!first) line += ' '; first = false; line += show(v); }
            cli::cmdout::print_line(line);
            break;
        }
        case Op::Throw: {
            const std::vector<Value> v = pop(i.a);
            if (auto* o = std::get_if<ObjectRef>(&v[0]))
                if (auto* caught = dynamic_cast<const CaughtError*>(o->get())) throw Error(caught->error);
            auto* text = std::get_if<std::string>(&v[0]);
            if (!text) wrong_kind("THROW", v[0]);
            Error e = make_error(Message::DotThrown, {{"text", *text}});
            if (v.size() > 1) {
                auto* code = std::get_if<std::string>(&v[1]);
                if (!code) wrong_kind("THROW", v[1]);
                e.code = *code;
            }
            e.text = *text;
            throw e;
        }
        case Op::StartFor: {
            std::vector<Value> v = pop(3);
            for (std::size_t k = 0; k < 3; ++k) {
                if (!is_number(v[k])) wrong_kind("FOR", v[k]);
                local(i.a + static_cast<int>(k)) = v[k];
            }
            if (to_double(v[2]) == 0) raise(Message::DotRange, {{"value", "0"}, {"operation", "STEP"}});
            break;
        }
        case Op::TestFor: {
            const int order = compare_numbers(local(i.a), local(i.a + 1));
            if (to_double(local(i.a + 2)) > 0 ? order > 0 : order < 0) jump();
            else push(local(i.a));
            break;
        }
        case Op::StepFor: local(i.a) = arithmetic('+', local(i.a), local(i.a + 2)); break;
        case Op::StartEach: {
            const Value v = pop();
            auto* o = std::get_if<ObjectRef>(&v);
            if (auto* a = std::get_if<ArrayRef>(&v)) local(i.a) = std::make_shared<Array>((*a)->items);   // a change in the loop does not change the loop
            else if (o && (*o)->is_list()) local(i.a) = v;
            else wrong_kind("FOR EACH", v);
            local(i.a + 1) = 0.0;
            break;
        }
        case Op::NextEach: {
            double& next = std::get<double>(local(i.a + 1));
            const auto at = static_cast<std::size_t>(next);
            Value item;
            if (auto* a = std::get_if<ArrayRef>(&local(i.a))) {
                if (at >= (*a)->items.size()) { jump(); break; }
                item = (*a)->items[at];
            } else if (const auto set = std::dynamic_pointer_cast<RowSet>(std::get<ObjectRef>(local(i.a)))) {
                if (at >= set->size()) { jump(); break; }
                next += 1;
                push_row(set->module, set->type, set->rows->at(at));
                break;
            } else if (!std::get<ObjectRef>(local(i.a))->item(at, item)) { jump(); break; }
            next += 1;
            push(std::move(item));
            break;
        }
        case Op::StartWalk: {
            if (is_null(stack_.back())) raise(Message::DotNullObject, {{"name", "WALK"}});
            const auto* from = std::get_if<ObjectRef>(&stack_.back());
            const auto visit = from ? std::dynamic_pointer_cast<Visit>(*from) : nullptr;
            if (visit && !has_object(*visit)) break;
            const auto row = from ? std::dynamic_pointer_cast<Instance>(visit ? visit->node->object : *from) : nullptr;
            if (!row || !row->row) wrong_kind("WALK", stack_.back());
            const VisitRef top = top_visit(row);
            if (!top) row->missing("CHILDREN");
            const WalkPlan& plan = program().walks[static_cast<std::size_t>(i.b)];
            Value walk = ObjectRef(std::make_shared<Walk>(plan, read_tree(row->type, top->node, plan.order, dottalk::build::dot_max_tree_depth + 1), top));
            pop();
            local(i.a) = std::move(walk);
            break;
        }
        case Op::NextWalk: {
            VisitRef visit = static_cast<Walk&>(*std::get<ObjectRef>(local(i.a))).next();
            if (visit) { push(ObjectRef(std::move(visit))); break; }
            local(i.a) = Value{};
            jump();
            break;
        }
        case Op::Try: blocks_.push_back({frames_.size() - 1, stack_.size(), static_cast<std::size_t>(i.b), i.a, nullptr, {}}); break;
        case Op::Query: { const std::vector<Value> v = pop(i.b); push(run_query(program().queries[static_cast<std::size_t>(i.a)], v)); break; }
        case Op::Sql: { const std::vector<Value> v = pop(i.b); transaction::run_line(program().queries[static_cast<std::size_t>(i.a)], v); break; }
        case Op::Transaction:
            transaction::begin();
            blocks_.push_back({frames_.size() - 1, stack_.size(), 0, 0, nullptr, {}, true});
            break;
        case Op::Commit: transaction::commit(); blocks_.pop_back(); break;
        case Op::Using: {
            std::shared_ptr<WorkspaceObject> parent;
            if (i.space == Space::Local) {
                const Value v = pop();
                parent = workspace_of(v);
                if (!parent) wrong_kind("UNDER", v);
            }
            auto workspace = std::make_shared<WorkspaceObject>(name(i.b), parent.get());
            blocks_.push_back({frames_.size() - 1, stack_.size(), 0, 0, workspace, {}});
            local(i.a) = std::move(workspace);
            break;
        }
        case Op::Do: {
            std::vector<Value> v = pop(i.b);
            const dottalk::dotscript::WaitingDotCalls waiting(frame.calls);
            run_do(name(i.a), i.b > 0, std::move(v));
            break;
        }
        case Op::OpenTable: open_table(name(i.a)); break;
        case Op::Leave: leave_blocks(blocks_.size() - static_cast<std::size_t>(i.a)); break;
        }
    }
};

// Refuses a version other than 1.0 (DL3). The caller has seen the first line.
void check_version(const std::string& source)
{
    std::string line = source.substr(0, source.find('\n'));
    line.resize(std::min(line.size(), line.find("&&")));
    const std::size_t from = line.find_first_not_of(" \t", line.find_first_of(" \t"));
    const std::string version = line.substr(from, line.find_first_of(" \t\r", from) - from);
    if (version != "1.0") raise(Message::DotVersion, {{"version", version}}, 1);
}

NodeRef read(const std::filesystem::path& file, int index)
{
    std::ifstream in(file, std::ios::binary);
    const std::string source{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (!dottalk::dotprogram::is_dot_program(file)) {   // a required file that is DotScript
        const std::string first = source.substr(0, source.find_first_of("\r\n"));
        raise(Message::DotSyntax, {{"text", first.empty() ? file.filename().string() : first}}, 1);
    }
    check_version(source);
    return parse(source, index);
}

// Reads a program and every file that it or they REQUIRE, each once (DL99), and
// checks them as one program.
Program load(const std::filesystem::path& main, std::vector<Error>& errors)
{
    std::vector<std::filesystem::path> files{main};
    std::vector<std::string> names{main.filename().string()};
    NodeRef program;
    for (std::size_t k = 0; k < files.size(); ++k) {
        try {
            NodeRef tree = read(files[k], static_cast<int>(k));
            for (const auto& item : tree->kids) {
                if (item->kind != K::Require) continue;
                const std::filesystem::path wanted = find_required(item->text, files[k]);
                if (wanted.empty()) raise(Message::DotFileMissing, {{"file", item->text}}, item->line);
                std::error_code ec;
                if (std::any_of(files.begin(), files.end(), [&](const auto& f) { return std::filesystem::equivalent(f, wanted, ec); })) continue;
                files.push_back(wanted);
                names.push_back(wanted.filename().string());
            }
            if (k == 0) program = std::move(tree);
            else std::move(tree->kids.begin(), tree->kids.end(), std::back_inserter(program->kids));
        } catch (Error& e) {
            e.file = names[k];
            throw;
        }
    }
    const Checked checked = check(*program, names);
    errors = checked.errors;
    return errors.empty() ? Compiler().run(*program, checked, names) : Program{};
}

// A value from DotScript. Its numbers are doubles; a whole one is exact here (DL94).
Value from_dotscript(const dottalk::array::Value& v)
{
    if (auto* b = std::get_if<bool>(&v)) return *b;
    if (auto* s = std::get_if<std::string>(&v)) return *s;
    if (auto* d = std::get_if<double>(&v)) {
        if (*d == std::floor(*d) && std::fabs(*d) < 9007199254740992.0) return number(static_cast<long long>(*d));
        return *d;
    }
    if (auto* a = std::get_if<dottalk::array::ArrayRef>(&v); a && *a) {   // DotScript allows 64 levels and no loops
        auto copy = std::make_shared<Array>();
        for (const auto& item : (*a)->elements) copy->items.push_back(from_dotscript(item));
        return copy;
    }
    return {};
}

} // namespace

bool run_file(const std::filesystem::path& file, const std::vector<dottalk::array::Value>& values)
{
    const std::string name = file.filename().string();
    const auto report = [&](const Error& e) {
        cli::cmdout::print_line("DOT: " + (e.file.empty() ? name : e.file) + ":" + std::to_string(e.line) + ": error " + e.code + ": " + e.text);
        xbase::error::set_last_error(xbase::error::e_cli_parse_error());
    };
    try {
        std::vector<Error> errors;
        Program program = load(file, errors);
        for (const Error& e : errors) report(e);
        if (!errors.empty()) return false;
        std::vector<Value> given;
        for (const auto& v : values) given.push_back(from_dotscript(v));
        Machine(std::move(program), name, std::move(given)).run();
        return true;
    } catch (const Error& e) {
        report(e);
        return false;
    }
}

void run_called_file(const std::filesystem::path& file, std::vector<Value> values)
{
    const std::string name = file.filename().string();
    try {
        std::vector<Error> errors;
        Program program = load(file, errors);
        if (!errors.empty()) throw errors.front();
        Machine(std::move(program), name, std::move(values)).run();
    } catch (Error& e) {
        if (e.file.empty()) e.file = name;
        throw;
    }
}

} // namespace dottalk::dot
