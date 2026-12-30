// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: REQUIRED and DEFAULT rules declared by a table schema
// project: project.x64base.runtime
// lane: AIF-184
// owner: member.derald
// status: supported

// src/cli/ddl_rules.cpp -- contract: include/cli/ddl_rules.hpp.

#include "cli/ddl_rules.hpp"

#include "cli/new_row.hpp"
#include "cli/rule_catalog_write.hpp"
#include "cli/rule_declare.hpp"
#include "xbase.hpp"

#include <cctype>
#include <chrono>
#include <fstream>

namespace fs = std::filesystem;
namespace rules = dottalk::constraints::rules;
using json = nlohmann::json;

namespace {

std::string up(std::string s)
{
    for (char& ch : s) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    return s;
}

// A default as the rule catalog keeps it. Empty for null and for empty text:
// a field nobody fills is blank anyway.
std::string default_text(const json& v)
{
    if (v.is_string()) return v.get<std::string>();
    if (v.is_boolean()) return v.get<bool>() ? "T" : "F";
    if (v.is_number()) return v.dump();
    return {};
}

} // namespace

namespace cli_ddl {

void check_field_rules(const json& field, char type,
                       const std::function<void(const std::string&, const std::string&)>& problem)
{
    if (field.contains("required") && !field["required"].is_boolean())
        problem("required", "expected boolean");
    if (!field.contains("default")) return;
    const json& v = field["default"];
    if (v.is_boolean() && type != 'L' && type != 0) problem("default", "true and false are for L fields");
    else if (!v.is_null() && !v.is_string() && !v.is_number() && !v.is_boolean())
        problem("default", "expected text, a number, true, false or null");
    const std::string text = default_text(v);
    if (text.size() > rules::write::kMaxDefaultLen)
        problem("default", "holds at most " + std::to_string(rules::write::kMaxDefaultLen) + " characters");
    if (text == "-") problem("default", "'-' means no default in a table's rule; put it on a named rule");
    if (!text.empty() && (type == 'M' || type == 'W'))
        problem("default", "a memo field cannot have a default yet");
}

bool SchemaRules::plan(const fs::path& out_dbf, const fs::path& schema, const std::string& primary_key,
                       bool with_rules, const std::function<void(const fs::path&)>& write_empty, std::string& err)
{
    json doc;
    try {
        std::ifstream in(schema);
        doc = json::parse(in, nullptr, true, true);
    } catch (const std::exception& ex) {
        err = ex.what();
        return false;
    }
    if (!doc.contains("fields") || !doc["fields"].is_array()) return true;   // the field parser reports it

    struct Declared { std::string field; bool required; std::string def; };
    std::vector<Declared> declared;
    for (const auto& f : doc["fields"]) {
        if (!f.is_object() || !f.contains("name") || !f["name"].is_string()) continue;
        const std::string name = up(f["name"].get<std::string>());
        const std::string ty = f.contains("type") && f["type"].is_string() ? up(f["type"].get<std::string>()) : "";
        check_field_rules(f, ty == "BLOB" ? 'W' : ty == "AUTOINC" ? 'I' : ty.size() == 1 ? ty[0] : '\0',
                          [&](const std::string& key, const std::string& why) {
                              if (err.empty()) err = "field " + name + ", \"" + key + "\": " + why;
                          });
        if (!err.empty()) return false;
        if (name == up(primary_key)) continue;
        Declared d{name, f.value("required", false), f.contains("default") ? default_text(f["default"]) : ""};
        if (!d.required && d.def.empty()) continue;
        required_ += d.required;
        defaults_ += !d.def.empty();
        declared.push_back(std::move(d));
    }
    if (declared.empty()) {
        if (with_rules) note_ = "WITH RULES: the schema declares no required field and no default";
        return true;
    }

    const auto chain = rules::schemas_chain_for_dir(out_dbf.parent_path().string());
    const auto kind = chain.empty() ? rules::SourceKind::None : rules::load_database(chain.front())->kind;
    if (kind != rules::SourceKind::Catalog && !with_rules) {
        note_ = "the schema declares " + std::to_string(required_) + " REQUIRED and " + std::to_string(defaults_) +
                " DEFAULT field(s); not stored, because this table's database keeps no rule catalog "
                "(WITH RULES makes one)";
        return true;
    }
    if (chain.empty()) {
        err = "WITH RULES needs a database: there is no schemas folder above the new table";
        return false;
    }
    if (kind == rules::SourceKind::Text) {
        err = "this database keeps its rules in text files; run RULE IMPORT first";
        return false;
    }
    dir_ = chain.front();

    // An empty table with these fields, to try each default on.
    const fs::path trial = fs::temp_directory_path() /
        ("x64base_ddl_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())) /
        out_dbf.filename();
    struct Cleanup { fs::path dir; ~Cleanup() { std::error_code ec; fs::remove_all(dir, ec); } } cleanup{trial.parent_path()};
    xbase::DbArea area;
    if (defaults_) {
        try {
            fs::create_directories(trial.parent_path());
            write_empty(trial);
            area.open(trial.string());
        } catch (const std::exception& ex) {
            err = std::string("the defaults could not be tried: ") + ex.what();
            return false;
        }
    }

    const std::string table = up(out_dbf.stem().string());
    const auto db = rules::load_database(dir_);
    const auto bound = db->bindings.find(table);
    for (const auto& d : declared) {
        Item item;
        item.next.table = table;
        item.next.field = d.field;
        if (bound != db->bindings.end())
            if (const auto b = bound->second.find(d.field); b != bound->second.end())
                item.before = item.next = b->second;
        const auto now = rules::declare::effective(dir_, item.next);
        const bool same = (!d.required || now.required) && (d.def.empty() || now.default_value == d.def);
        if (d.required && !now.required) item.next.ov.required = "T";
        if (!d.def.empty() && now.default_value != d.def) item.next.ov.default_value = d.def;
        if (!d.def.empty()) {
            int field1 = 0;
            for (std::size_t i = 0; i < area.fields().size(); ++i)
                if (up(area.fields()[i].name) == d.field) field1 = static_cast<int>(i) + 1;
            std::string why = "no such field in the new table";
            if (!field1 || !dottalk::newrow::default_fits(area, field1, rules::declare::effective(dir_, item.next), why)) {
                err = "field " + d.field + ", \"default\" " + d.def + ": " + why;
                return false;
            }
        }
        if (!same) items_.push_back(std::move(item));
    }
    return true;
}

bool SchemaRules::store(std::string& err)
{
    for (const auto& item : items_) {
        bool changed = false;
        if (!rules::write::put_binding(dir_, item.next, changed, err)) { undo(); return false; }
        ++stored_;
    }
    return true;
}

void SchemaRules::undo()
{
    std::string ignored;
    while (stored_ > 0) {
        const auto& item = items_[--stored_];
        bool done = false;
        if (item.before) (void)rules::write::put_binding(dir_, *item.before, done, ignored);
        else (void)rules::write::drop_binding(dir_, item.next.table, item.next.field, done, ignored);
    }
}

std::string SchemaRules::report() const
{
    if (!note_.empty()) return "NOTE: " + note_;
    if (dir_.empty()) return {};
    return "rules = " + std::to_string(required_) + " REQUIRED, " + std::to_string(defaults_) + " DEFAULT in " + dir_;
}

} // namespace cli_ddl
