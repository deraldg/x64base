// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: the check of a whole Dot program before it runs
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_syntax.hpp"

#include "cli/expr/fn_custom.hpp"
#include "cli/expr/function_catalog.hpp"
#include "cli/expr/function_signature.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace dottalk::dot {

namespace {

// Built-ins that read the current work area or the error flag (DL43).
const std::set<std::string> kAreaFunctions = {"RECNO", "EOF", "BOF", "FOUND", "DELETED", "RECCOUNT", "ISNULL",
                                              "ERROR_STATE", "ERROR_GEN"};

using Scope = std::map<std::string, int>;   // the locals that are seen, and their slots

struct Where {
    const Node* owner = nullptr;   // the class
    bool file = false;             // may see every file-level variable
    bool top = false;              // at the top of the file
    bool loop = false, transaction = false, in_using = false;
};

class Checker {
public:
    Checker(Node& program, const std::vector<std::string>& files, Checked& out) : program_(program), files_(files), out_(out) {}

    void run()
    {
        for (const auto& item : program_.kids) {
            if (item->kind != K::Function && item->kind != K::Class) continue;
            if (is_builtin_name(item->name) || (item->kind == K::Class && item->name == "WORKSPACE")) add(Message::FuncRedefineBuiltin, *item, {{"name", item->name}});
            if (functions_.count(item->name) || classes_.count(item->name))
                add(Message::FuncNameConflict, *item, {{"name", item->name}, {"origin", message(Message::DotOriginProgram)}});
            (item->kind == K::Function ? functions_ : classes_)[item->name] = item.get();
        }
        find_globals(program_);
        for (const auto& item : program_.kids) {
            if (item->kind == K::Parameters) for (const auto& n : item->names) file_.emplace(n, static_cast<int>(file_.size()));
            if (item->kind == K::Local) for (const auto& v : item->kids) file_.emplace(v->name, static_cast<int>(file_.size()));
        }
        for (const auto& [name, node] : classes_)
            if (globals_.count(name)) add(Message::FuncNameConflict, *node, {{"name", name}, {"origin", message(Message::DotOriginGlobal)}});
        for (const auto& [name, node] : classes_) { parents(name, *node); members(*node); }

        Scope top;
        for (auto& item : program_.kids) {
            slots_ = &program_;
            if (item->file && item->kind != K::Function && item->kind != K::Class && item->kind != K::Require) {
                add(Message::DotContext, *item, {{"word", statement_word(*item)}, {"context", message(Message::DotInRequired)}});
                continue;
            }
            switch (item->kind) {
            case K::Parameters: for (const auto& n : item->names) { variable(n, *item, top); top[n] = -1; } break;   // kept with the file
            case K::Require: break;   // the loader has added the file
            case K::Function: routine(*item, nullptr); break;
            case K::Class:
                if (!item->tables.empty() && !is_workspace(*item))
                    add(Message::DotContext, *item, {{"word", "TABLES"}, {"context", message(Message::DotOutsideWorkspaceClass)}});
                if (!item->tree.empty() && !is_over_table(*item))
                    add(Message::DotContext, *item, {{"word", "TREE"}, {"context", message(Message::DotOutsideTableClass)}});
                if (is_over_table(*item)) {
                    if (is_workspace(*item)) add(Message::DotClassParent, *item, {{"name", item->name}, {"parent", "WORKSPACE"}});
                    for (const auto& member : item->kids)   // Find, All and New make its objects
                        if (member->name == "INIT") add(Message::DotContext, *member, {{"word", "INIT"}, {"context", message(Message::DotForTableClass)}});
                }
                for (auto& member : item->kids) {
                    if (member->kind == K::Method) { routine(*member, item.get()); continue; }
                    Scope none;
                    Where where;
                    where.owner = item.get();
                    where.file = item->file == 0;
                    each(*member, none, where);
                }
                break;
            default: {
                Where where;
                where.top = true;
                walk(*item, top, where);
            }
            }
        }
        if (out_.errors.empty()) out_.errors = std::move(later_);
        const auto place = [&](const Error& e) {
            return std::make_pair(e.file.empty() ? files_.begin() : std::find(files_.begin(), files_.end(), e.file), e.line);
        };
        std::stable_sort(out_.errors.begin(), out_.errors.end(), [&](const Error& a, const Error& b) { return place(a) < place(b); });
        out_.file_slots = static_cast<int>(file_.size());
        out_.global_slots = static_cast<int>(globals_.size());
    }

private:
    Node& program_;
    const std::vector<std::string>& files_;
    Checked& out_;
    std::vector<Error> later_;     // parts of Dot that this build does not run yet
    std::map<std::string, Node*> functions_, classes_;
    Scope file_, globals_;
    Node* slots_ = nullptr;        // the function that the locals belong to
    int in_block_ = 0;

    Error error(Message id, const Node& at, const Vars& vars) const
    {
        Error e = make_error(id, vars, at.line);
        if (at.file) e.file = files_[static_cast<std::size_t>(at.file)];
        return e;
    }
    void add(Message id, const Node& at, const Vars& vars = {}) { out_.errors.push_back(error(id, at, vars)); }
    void not_built(const Node& at, const char* word) { later_.push_back(error(Message::DotNotBuilt, at, {{"word", word}})); }

    void find_globals(const Node& n)
    {
        if (n.kind == K::Public) for (const auto& item : n.kids) globals_.emplace(item->name, static_cast<int>(globals_.size()));
        for (const auto& kid : n.kids) find_globals(*kid);
    }

    // The name of a member belongs to one kind of member, in the whole family (DL110).
    void members(const Node& node)
    {
        std::set<std::string> own;
        const auto of_tree = [&](const Node& at) { add(Message::FuncNameConflict, at, {{"name", "CHILDREN"}, {"origin", "TREE"}}); };
        const auto inherits = [&](auto&& has) {
            std::set<const Node*> seen{&node};
            for (const Node* at = parent(node); at && seen.insert(at).second; at = parent(*at)) if (has(*at)) return true;
            return false;
        };
        if (!node.tree.empty() && inherits([](const Node& at) { return std::any_of(at.kids.begin(), at.kids.end(), [](const auto& m) { return m->name == "CHILDREN"; }); }))
            of_tree(node);
        for (const auto& mine : node.kids) {
            if (mine->name == "CHILDREN" && (!node.tree.empty() || inherits([](const Node& at) { return !at.tree.empty(); }))) { of_tree(*mine); continue; }
            bool clash = !own.insert(mine->name).second;
            std::set<const Node*> seen{&node};
            for (const Node* at = parent(node); at && seen.insert(at).second; at = parent(*at))
                for (const auto& theirs : at->kids) clash = clash || (theirs->name == mine->name && theirs->kind != mine->kind);
            if (clash) add(Message::FuncNameConflict, *mine, {{"name", mine->name}, {"origin", message(Message::DotOriginClass)}});
        }
    }

    const Node* parent(const Node& node) const
    {
        const auto found = node.names.empty() ? classes_.end() : classes_.find(node.names[0]);
        return found == classes_.end() ? nullptr : found->second;
    }

    // A class with FOR TABLE, or a parent that has it (DL61).
    bool is_over_table(const Node& node) const
    {
        std::set<const Node*> seen;
        for (const Node* at = &node; at && seen.insert(at).second; at = parent(*at))
            if (!at->text.empty()) return true;
        return false;
    }

    // A class whose first ancestor is Workspace (DL71).
    bool is_workspace(const Node& node) const
    {
        std::set<const Node*> seen;
        const Node* at = &node;
        while (const Node* next = seen.insert(at).second ? parent(*at) : nullptr) at = next;
        return !at->names.empty() && at->names[0] == "WORKSPACE";
    }

    void parents(const std::string& name, const Node& node)
    {
        std::set<std::string> seen{name};
        const Node* here = &node;
        while (here && !here->names.empty()) {
            const std::string parent = here->names[0];
            const auto found = classes_.find(parent);
            if (seen.count(parent) || (found == classes_.end() && parent != "WORKSPACE")) {
                add(Message::DotClassParent, node, {{"name", name}, {"parent", parent}});
                return;
            }
            seen.insert(parent);
            here = found == classes_.end() ? nullptr : found->second;
            if (!here) return;
            for (const auto& mine : node.kids)
                for (const auto& theirs : here->kids)
                    if (mine->kind == K::Method && theirs->kind == K::Method && mine->name == theirs->name && mine->name != "INIT" &&
                        mine->names.size() != theirs->names.size())
                        add(Message::DotOverride, *mine, {{"name", mine->name}, {"actual", std::to_string(mine->names.size())},
                                                          {"expected", std::to_string(theirs->names.size())}});
        }
    }

    // Declares a local. At the top of the file it is a file-level variable.
    int variable(const std::string& name, const Node& at, Scope& scope)
    {
        if (scope.count(name)) add(Message::LocalRedeclared, at, {{"name", name}});
        if (classes_.count(name)) add(Message::FuncNameConflict, at, {{"name", name}, {"origin", message(Message::DotOriginClass)}});
        return scope[name] = slots_->slots++;
    }

    // Gives `n` the place of the variable `name`. False when it is not seen here.
    bool find(Node& n, const std::string& name, const Scope& scope, const Where& where)
    {
        const auto local = scope.find(name);
        const auto file = file_.find(name), global = globals_.find(name);
        if (local != scope.end() && local->second >= 0) { n.space = Space::Local; n.slot = local->second; return true; }
        if (file != file_.end() && (where.file || local != scope.end())) { n.space = Space::File; n.slot = file->second; return true; }
        if (global != globals_.end()) { n.space = Space::Global; n.slot = global->second; return true; }
        return false;
    }

    void use(Node& n, const Scope& scope, const Where& where)
    {
        if (!find(n, n.name, scope, where)) add(Message::DotNameUnknown, n, {{"name", n.name}});
    }

    void routine(Node& n, const Node* owner)
    {
        Scope scope;
        Where where;
        where.owner = owner;
        where.file = n.file == 0;   // a file that REQUIRE loads does not see this one's variables
        slots_ = &n;
        for (const auto& name : n.names) variable(name, n, scope);
        walk(*n.kids[0], scope, where);
    }

    void each(Node& n, Scope& scope, const Where& where) { for (auto& kid : n.kids) walk(*kid, scope, where); }

    // The last kid of `n` is a block in which the name of `n` is a new local.
    void named_block(Node& n, const Scope& scope, const Where& where)
    {
        Scope within = scope;
        n.space = Space::Local;
        n.slot = variable(n.name, n, within);
        walk(*n.kids.back(), within, where);
    }

    void walk(Node& n, Scope& scope, const Where& where)
    {
        switch (n.kind) {
        case K::Block: {
            Scope inner = scope;
            ++in_block_;
            each(n, inner, where);
            --in_block_;
            return;
        }
        case K::Local:
            for (auto& item : n.kids) {
                each(*item, scope, where);
                if (where.top && in_block_ == 0) {
                    variable(item->name, *item, scope);
                    scope[item->name] = -1;                // seen, and kept with the file
                    item->space = Space::File;
                    item->slot = file_.at(item->name);
                } else {
                    item->space = Space::Local;
                    item->slot = variable(item->name, *item, scope);
                }
            }
            return;
        case K::Public:
            for (auto& item : n.kids) {
                each(*item, scope, where);
                if (scope.count(item->name) || file_.count(item->name)) add(Message::LocalRedeclared, *item, {{"name", item->name}});
                item->space = Space::Global;
                item->slot = globals_.at(item->name);
            }
            return;
        case K::ForEach: case K::For: case K::Walk: case K::Using: {
            for (std::size_t i = 0; i + 1 < n.kids.size(); ++i) walk(*n.kids[i], scope, where);
            Where inside = where;
            (n.kind == K::Using ? inside.in_using : inside.loop) = true;
            named_block(n, scope, inside);
            return;
        }
        case K::While: {
            walk(*n.kids[0], scope, where);
            Where inside = where;
            inside.loop = true;
            walk(*n.kids[1], scope, inside);
            return;
        }
        case K::Try:
            walk(*n.kids[0], scope, where);
            named_block(n, scope, where);
            return;
        case K::Transaction: {
            if (where.transaction) add(Message::DotTxnNested, n);
            Where inside = where;
            inside.transaction = true;
            each(n, scope, inside);
            not_built(n, "TRANSACTION");
            return;
        }
        case K::Exit: case K::Continue:
            if (!where.loop) add(Message::DotLoopWord, n, {{"word", n.kind == K::Exit ? "EXIT" : "CONTINUE"}});
            return;
        case K::Open:
            if (!where.in_using) add(Message::DotContext, n, {{"word", "OPEN TABLES"}, {"context", message(Message::DotOutsideUsing)}});
            return;
        case K::Return:
            if (where.top && !n.kids.empty()) add(Message::ReturnOutsideFrame, n);
            break;
        case K::CallLine:
            if (n.kids[0]->kind != K::Call && n.kids[0]->kind != K::MethodCall && n.kids[0]->kind != K::CallValue)
                add(Message::DotSyntax, n, {{"text", label(*n.kids[0])}});
            break;
        case K::Assign:
            if (const K left = n.kids[0]->kind; left != K::Name && left != K::Member && left != K::Index) add(Message::DotAssign, n);
            break;
        case K::Query: case K::Sql:
            cut_sql(n);
            each(n, scope, where);
            if (n.kind == K::Sql) not_built(n, "SQL");
            return;
        case K::This: case K::Super:
            if (where.owner && n.kind == K::Super) add(Message::DotSyntax, n, {{"text", "SUPER"}});   // only SUPER.Name(args)
            if (!where.owner)
                add(Message::DotContext, n, {{"word", n.kind == K::This ? "THIS" : "SUPER"}, {"context", message(Message::DotOutsideClass)}});
            return;
        case K::Member: case K::MethodCall:
            if (n.kind == K::MethodCall && n.kids[0]->kind == K::Super && where.owner) {
                for (std::size_t i = 1; i < n.kids.size(); ++i) walk(*n.kids[i], scope, where);
                return;
            }
            if (n.kids[0]->kind == K::Name && !find(*n.kids[0], n.kids[0]->name, scope, where) && classes_.count(n.kids[0]->name)) {
                for (std::size_t i = 1; i < n.kids.size(); ++i) walk(*n.kids[i], scope, where);
                return;
            }
            break;
        case K::Name: use(n, scope, where); return;
        case K::Call: call(n); break;
        default: break;
        }
        each(n, scope, where);
    }

    void call(const Node& n)
    {
        const auto count = [&](const std::string& expected) {
            add(Message::FuncParamCount, n, {{"name", n.name}, {"expected", expected}, {"actual", std::to_string(n.kids.size())}});
        };
        if (kAreaFunctions.count(n.name)) {
            add(Message::DotContext, n, {{"word", n.name}, {"context", message(Message::DotInProgram)}});
        } else if (const auto f = functions_.find(n.name); f != functions_.end()) {
            if (f->second->names.size() != n.kids.size()) count(std::to_string(f->second->names.size()));
        } else if (is_callable_builtin(n.name)) {
            int least = 0, most = 0;
            const int given = static_cast<int>(n.kids.size());
            if (dottalk::expr::function_arg_counts(n.name, least, most) && (given < least || (most >= 0 && given > most)))   // -1: any number
                count(std::to_string(least) + (most < 0 ? "+" : least == most ? "" : "-" + std::to_string(most)));
        } else if (!classes_.count(n.name)) {
            add(Message::FuncUndefined, n, {{"name", n.name}});
        }
    }

    static std::string statement_word(const Node& n)
    {
        switch (n.kind) {
        case K::Parameters: return "PARAMETERS";
        case K::Local: return "LOCAL";
        case K::Public: return "PUBLIC";
        case K::Print: return "?";
        case K::If: return "IF";
        case K::ForEach: case K::For: return "FOR";
        case K::While: return "WHILE";
        case K::Walk: return "WALK";
        case K::Using: return "USING";
        case K::Open: return "OPEN TABLES";
        case K::Try: return "TRY";
        case K::Transaction: return "TRANSACTION";
        case K::Return: return "RETURN";
        case K::Exit: return "EXIT";
        case K::Continue: return "CONTINUE";
        case K::Throw: return "THROW";
        case K::Do: return "DO";
        case K::Sql: return "SQL";
        case K::Assign: return "=";
        default: return label(*n.kids[0]);
        }
    }

    static std::string label(const Node& n)
    {
        for (const Node* at = &n;; at = at->kids[0].get()) {
            if (!at->name.empty() && at->kind != K::Compare) return at->name;
            if (!at->text.empty() && at->kids.empty()) return at->text;
            if (at->kids.empty()) return "{ }";
        }
    }

    // Cuts SQL text at each :name outside quotes. The pieces go to `names`, and
    // the variables become kids.
    static void cut_sql(Node& n)
    {
        const auto letter = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; };
        const std::string& s = n.text;
        int line = n.line;
        char quote = 0;
        n.names.assign(1, "");
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '\n') ++line;
            if (quote ? s[i] == quote : s[i] == '"' || s[i] == '\'') quote = quote ? 0 : s[i];
            if (quote || s[i] != ':' || i + 1 == s.size() || !letter(s[i + 1])) {
                n.names.back() += s[i] == '\n' && !quote ? ' ' : s[i];
                continue;
            }
            auto variable = std::make_unique<Node>();
            variable->kind = K::Name;
            variable->line = line;
            variable->file = n.file;
            while (i + 1 < s.size() && (letter(s[i + 1]) || (s[i + 1] >= '0' && s[i + 1] <= '9'))) {
                const char c = s[++i];
                variable->name += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
            }
            n.kids.push_back(std::move(variable));
            n.names.emplace_back();
        }
    }
};

} // namespace

bool is_callable_builtin(const std::string& name)
{
    return !kAreaFunctions.count(name) && dottalk::expr::function_is_callable(name) && dottalk::expr::find_function_signature(name);
}

bool is_builtin_name(const std::string& name)
{
    using namespace dottalk::expr;
    return kAreaFunctions.count(name) || is_builtin_fn(name) || function_is_callable(name) || get_function_doc(name) ||
           find_function_signature(name) || name == "CAST" || name == "EXTRACT";
}

Checked check(Node& program, const std::vector<std::string>& files)
{
    Checked out;
    Checker(program, files, out).run();
    return out;
}

} // namespace dottalk::dot
