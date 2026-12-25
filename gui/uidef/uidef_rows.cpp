// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: reading a small table of plain text rows by path, for the GUI app harness
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_rows.cpp -- see uidef_rows.hpp.
#include "uidef_rows.hpp"

#include <cctype>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <stdexcept>

#include "cli/memo_display.hpp"
#include "memo/memo_auto.hpp"
#include "xbase.hpp"
#include "xbase_64.hpp"

namespace uidef::rows {
namespace {

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    return s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}

// The long text of an x64 table is in a .dtx beside it, tied to the open area.
// Opening a table without one would make an empty one; here that is an error.
struct LongText {
    explicit LongText(xbase::DbArea& area, const std::string& path) : area_(area) {
        bool has = false;
        for (const auto& f : area.fields()) has = has || f.type == 'M';
        if (!has || area.versionByte() != xbase::DBF_VERSION_64) return;
        const auto beside = std::filesystem::path(path).replace_extension(".dtx");
        std::error_code ec;
        std::string why;
        if (!std::filesystem::is_regular_file(beside, ec)) throw std::runtime_error("its long text, " + beside.string() + ", is not there.");
        if (!cli_memo::memo_auto_on_use(area, path, true, why)) throw std::runtime_error(why);
    }
    ~LongText() { cli_memo::memo_auto_on_close(area_); }
    LongText(const LongText&) = delete;
    LongText& operator=(const LongText&) = delete;
    std::string at(int field, const std::string& raw) const {
        std::string out, why;
        switch (cli_memo::read_memo_text_strict(area_, field, raw, out, why)) {
            case cli_memo::MemoTextAnswer::Text: return out;
            case cli_memo::MemoTextAnswer::NotMemo: return raw;
            default: throw std::runtime_error("record " + std::to_string(area_.recno64()) + ", " +
                                              area_.fields()[static_cast<std::size_t>(field) - 1].name + ": " + why);
        }
    }
private:
    xbase::DbArea& area_;
};

} // namespace

Rows read(const std::string& path, const std::string& what, const std::vector<std::string>& need) {
    Rows t;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::path(path), ec)) {
        t.error = "There is no " + what + " at " + path + ".";
        return t;
    }
    try {
        xbase::DbArea area;
        area.open(path, xbase::DbArea::OpenMode::ReadOnly);
        std::map<std::string, int> at;   // column -> 1-based field
        for (std::size_t i = 0; i < area.fields().size(); ++i) {
            std::string name = area.fields()[i].name;
            for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            at[name] = static_cast<int>(i) + 1;
        }
        for (const auto& n : need) if (!at.count(n)) t.error += (t.error.empty() ? "" : ", ") + n;
        if (!t.error.empty()) {
            t.error = path + " is not a " + what + ". It has no column " + t.error + ".";
            return t;
        }
        const LongText text(area, path);
        for (std::uint64_t n = 1; n <= area.recCount64(); ++n) {
            if (!area.gotoRec64(n) || area.isDeleted()) continue;
            Row r;
            for (const auto& [name, field] : at) r[name] = trim(text.at(field, area.get(field)));
            t.rows.push_back(std::move(r));
        }
        area.close();
    } catch (const std::exception& e) {
        t.rows.clear();
        t.error = "The " + what + " " + path + " cannot be read: " + e.what();
    }
    return t;
}

} // namespace uidef::rows
