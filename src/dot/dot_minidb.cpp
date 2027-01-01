// @dottalk.file v1
// subsystem: dot
// layer: helper
// owns: minidb objects of a Dot program
// project: project.x64base.dotscript
// lane: AIF-224
// owner: member.derald
// status: experimental

#include "dot/dot_minidb.hpp"

#include "cli/temporary_workspace.hpp"
#include "dot/dot_query.hpp"
#include "dot/dot_transaction.hpp"
#include "dottalk/dtschema.hpp"
#include "dottalk/minidb.hpp"

#include <sstream>
#include <utility>

namespace dottalk::dot {
namespace {

namespace tw = cli::temporary_workspace;

[[noreturn]] void bad(const std::string& name, const std::string& reason)
{
    raise(Message::DotMinidb, {{"name", name.empty() ? "{ }" : name}, {"reason", reason}});
}

const std::string& text_argument(const char* word, const Value& v)
{
    const auto* text = std::get_if<std::string>(&v);
    if (!text) wrong_kind(word, v);
    return *text;
}

void count(const char* name, const char* expected, std::size_t least, std::size_t most, std::size_t given)
{
    if (given < least || given > most) raise(Message::FuncParamCount, {{"name", name}, {"expected", expected}, {"actual", std::to_string(given)}});
}

// What the transaction changed is not in the files yet.
void not_in_transaction(const char* word)
{
    if (transaction::open()) raise(Message::DotContext, {{"word", word}, {"context", message(Message::DotInTransaction)}});
}

} // namespace

MiniDb::MiniDb(std::string name, std::string payload) : name_(std::move(name)), payload_(std::move(payload))
{
    auto scan = dottalk::minidb::scan(payload_);
    if (!scan.ok) bad(name_, scan.error);
    definition_ = std::move(scan.posture);
}

Value MiniDb::get(const std::string& name) const
{
    if (name == "NAME") return name_;
    if (name == "SIZE") return number(static_cast<long long>(payload_.size()));
    if (name == "FORMAT") return std::string("MINIDB 1");
    if (name == "TABLES") {
        auto tables = std::make_shared<Array>();
        std::istringstream lines(definition_);
        for (std::string line; std::getline(lines, line);) {
            const auto from = line.find("| dbf=");
            if (line.rfind("AREA ", 0) != 0 || from == std::string::npos) continue;
            std::string file = line.substr(from + 6, line.find(" |", from + 6) - from - 6);
            file.erase(0, file.find_last_of("/\\") + 1);
            tables->items.push_back(upper(file.substr(0, file.rfind('.'))));
        }
        return tables;
    }
    return Object::get(name);
}

Value MiniDb::call(const std::string& name, const std::vector<Value>& args)
{
    if (name != "DEFINITION") return Object::call(name, args);
    count("DEFINITION", "0", 0, 0, args.size());
    return definition_;
}

void MiniDb::open() const
{
    std::string why;
    if (!tw::open_minidb(payload_, why)) bad(name_, why);
}

Value stored_minidb(const Value& name)
{
    if (is_null(name)) return {};
    const std::string& text = text_argument("MINIDB", name);
    std::string payload, why;
    if (!tw::fetch_minidb(text, payload, why)) bad(text, why);
    return std::make_shared<MiniDb>(text, std::move(payload));
}

Value seal(const std::vector<Value>& args)
{
    count("SEAL", "0-1", 0, 1, args.size());
    const std::string name = args.empty() ? std::string() : text_argument("Seal( )", args[0]);
    not_in_transaction("SEAL");
    std::string payload, why;
    if (!tw::seal(args.empty() ? nullptr : &name, payload, why)) bad(name, why);
    return std::make_shared<MiniDb>(name, std::move(payload));
}

Value write_back(const std::vector<Value>& args)
{
    count("WRITEBACK", "1", 1, 1, args.size());
    const std::string& folder = text_argument("WriteBack( )", args[0]);
    not_in_transaction("WRITEBACK");
    std::string detail;
    switch (tw::write_back(folder, detail)) {
    case tw::Written::Yes: break;
    case tw::Written::Exists: raise(Message::DotFileExists, {{"file", detail}});
    case tw::Written::Failed: bad(folder, detail);
    }
    return detail;
}

} // namespace dottalk::dot
