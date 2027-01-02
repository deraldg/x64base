// @dottalk.file v1
// subsystem: gui
// layer: source
// owns: reading a designed screen (a UIDEF document) from its table when an app starts
// project: project.x64base.gui
// lane: AIF-120
// owner: member.derald
// status: experimental

// gui/uidef/uidef_document.cpp -- see uidef_document.hpp.
#include "uidef_document.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace uidef::document {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    return b == std::string::npos ? std::string() : s.substr(b, s.find_last_not_of(" \t\r\n") - b + 1);
}
int whole_number(const std::string& s, int otherwise) {
    char* end = nullptr;
    const double d = std::strtod(s.c_str(), &end);
    return end == s.c_str() || d < -30000 || d > 30000 ? otherwise : static_cast<int>(d);
}

// Each "name = value" line. A line without " = " is no property.
std::vector<std::pair<std::string, std::string>> lines(const std::string& text) {
    std::vector<std::pair<std::string, std::string>> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);)
        if (const auto at = line.find(" = "); at != std::string::npos)
            out.emplace_back(lower(trim(line.substr(0, at))), trim(line.substr(at + 3)));
    return out;
}
Props properties(const std::string& text) {
    Props out;
    for (auto& [name, value] : lines(text)) {
        const auto b = value.find_first_not_of('"');
        out[name] = b == std::string::npos ? "" : value.substr(b, value.find_last_not_of('"') - b + 1);
    }
    return out;
}

// A SELECT that reads another view of the document gets that view's SELECT as
// a derived table, as uidef.py doc_views does, so each runs where no view is
// known: the SQL server.
std::string whole_select(const std::map<std::string, View>& views, const std::string& key, std::vector<std::string> above) {
    if (std::find(above.begin(), above.end(), key) != above.end())
        throw std::runtime_error("The view " + views.at(key).name + " reads itself.");
    above.push_back(key);
    static const std::set<std::string> kAfterATable = {
        "WHERE", "GROUP", "ORDER", "HAVING", "LIMIT", "JOIN", "INNER", "LEFT", "RIGHT", "FULL", "CROSS",
        "NATURAL", "ON", "USING", "UNION", "INTERSECT", "EXCEPT"};
    static const std::regex from(R"(\b(FROM|JOIN)\s+(\w+))", std::regex::icase), word(R"(^\s*(\w+)(\s|$))");
    const std::string& select = views.at(key).select;
    std::string out;
    std::size_t done = 0;
    for (std::sregex_iterator m(select.begin(), select.end(), from), end; m != end; ++m) {
        const std::string name = lower((*m)[2]);
        if (!views.count(name)) continue;
        const auto at = static_cast<std::size_t>(m->position()), after = at + static_cast<std::size_t>(m->length());
        out += select.substr(done, at - done) + (*m)[1].str() + " (" + whole_select(views, name, above) + ")";
        const std::string rest = select.substr(after);
        std::smatch next;
        if (!std::regex_search(rest, next, word) || kAfterATable.count(upper(next[1]))) out += " AS " + (*m)[2].str();
        done = after;
    }
    return out + select.substr(done);
}

void read_source(Document& d, const std::string& source) {
    std::string alias;
    std::map<std::string, View> views;
    std::set<std::string> known;
    for (const auto& [name, value] : lines(source)) {
        if (name == "alias") {
            alias = lower(value);
        } else if (name == "table" && !alias.empty()) {
            if (known.insert(alias).second) { d.aliases.push_back(alias); d.tables.push_back(value); }
        } else if (name == "relation") {
            const auto on = value.find(" ON "), to = value.find(" -> ");
            if (to == std::string::npos) continue;
            if (on == std::string::npos) { d.problems.push_back("The relation \"" + value + "\" has no ON field."); continue; }
            d.relations.push_back({upper(trim(value.substr(0, to))), upper(trim(value.substr(to + 4, on - to - 4))),
                                   upper(trim(value.substr(on + 4)))});
        } else if (name == "view") {
            std::istringstream in(value);
            View v;
            std::string as;
            in >> v.name >> as;
            std::getline(in, v.select);
            v.select = trim(v.select);
            if (upper(as) != "AS" || upper(v.select).rfind("SELECT ", 0) != 0)
                throw std::runtime_error("A View line must be <name> AS SELECT ..., not \"" + value + "\".");
            views[lower(v.name)] = v;
        }
    }
    for (const auto& [key, v] : views) d.views[key] = {v.name, whole_select(views, key, {})};
}

// What can be drawn. uidef_wx.py draws more (trees, buttons with C++ of their
// own, dialogs); a screen that needs those is still generated. A button here
// does what a menu row can: its Action and Target are a menu row's words.
const std::set<std::string> kKinds = {"form", "label", "text", "check", "button", "panel", "page", "pageset", "grid", "statusbar"};

bool can_hold(const std::string& kind) { return kind == "form" || kind == "panel" || kind == "page" || kind == "pageset"; }

std::string why_not(const Document& d, const Object& o) {
    if (!kKinds.count(o.kind)) return "a " + (o.kind.empty() ? "part of no kind" : o.kind) + " cannot be drawn from a table yet.";
    if (o.kind == "form") return "a window inside a window cannot be drawn.";
    if (!o.flow.empty() && o.flow != "row" && o.flow != "column" && o.flow != "free")
        return "FLOW " + o.flow + " cannot be drawn from a table yet; use row, column or free.";
    const std::string& in = d.objects.at(o.parent).kind;
    if (!can_hold(in)) return "it is inside a " + in + ", which holds nothing.";
    if ((o.kind == "page") != (in == "pageset")) return o.kind == "page" ? "a page must be in a pageset." : "a pageset holds only pages.";
    if (o.kind == "button" && !uidef::menu::actions().count(lower(o.prop("action"))))
        return o.prop("action").empty() ? "a button needs an Action, as a menu row has." : "there is no action named " + o.prop("action") + ".";
    if (o.kind == "statusbar" && in != "form") return "a status bar must be directly in the form.";
    if (o.kind == "grid") {
        const auto dot = o.binding.find('.');
        if (o.binding.empty()) return "its BINDING names no table.";
        // One table a list: each column of the list is alias.field of the same one.
        std::istringstream in_binding(o.binding);
        std::string alias;
        for (std::string part; std::getline(in_binding, part, ',');) {
            const std::string of = lower(trim(part.substr(0, part.find('.'))));
            if (part.find('.') == std::string::npos || (!alias.empty() && of != alias))
                return "its BINDING \"" + o.binding + "\" must name one table, such as students.*";
            alias = of;
        }
        if (dot == std::string::npos || d.slot(alias) < 0) return "SOURCE opens no table " + alias + ".";
        const std::string order = lower(o.prop("order"));
        if (!order.empty() && order != "physical" && order != "ordered" && order != "inx" && order != "cnx")
            return "Order " + order + " is not physical or ordered.";
        if (o.props.count("rowlimit") && o.number("rowlimit") < 1) return "RowLimit " + o.prop("rowlimit") + " is not a number above 0.";
        const std::string selector = lower(o.prop("rowselector"));
        if (!selector.empty() && selector != "left" && selector != "right" && selector != "both" && selector != "none")
            return "RowSelector " + selector + " is not left, right, both or none.";
        if (o.props.count("readonly") && !o.on("readonly") && o.binding != o.binding.substr(0, dot) + ".*")
            return "a list that can be edited must show its table whole, such as students.*";
        if (const std::string v = lower(o.prop("view")); !v.empty() && !d.views.count(v)) return "SOURCE has no View " + o.prop("view") + ".";
    }
    return {};
}

void bind_record(Document& d, const Object& o) {
    if ((o.kind != "text" && o.kind != "check") || o.binding.empty()) return;
    const auto dot = o.binding.find('.');
    const std::string alias = lower(o.binding.substr(0, dot)), field = dot == std::string::npos ? "" : o.binding.substr(dot + 1);
    if (field.empty() || field.find_first_of(". ,*") != std::string::npos || d.slot(alias) < 0)
        d.problems.push_back(o.id + " shows no data: " + o.binding + " is not a field of a table SOURCE opens.");
    else if (!d.record_alias.empty() && alias != d.record_alias)
        d.problems.push_back(o.id + " shows no data: this screen shows a record of " + d.record_alias + ", not of " + alias + ".");
    else {
        d.record_alias = alias;
        d.record_fields[o.id] = upper(field);
    }
}

} // namespace

std::string Object::prop(const std::string& name) const {
    const auto at = props.find(name);
    return at == props.end() ? std::string() : at->second;
}
bool Object::on(const std::string& name) const {
    static const std::set<std::string> no = {"", "false", ".f.", "f", "0", "no", "off"};
    return !no.count(lower(prop(name)));
}
int Object::number(const std::string& name, int otherwise) const { return whole_number(prop(name), otherwise); }
int Object::place(const std::string& name, int otherwise) const {
    const auto at = origin.find(name);
    return at == origin.end() ? otherwise : whole_number(at->second, otherwise);
}
bool Object::placed() const { return origin.count("origin_top") && origin.count("origin_left"); }

std::string Document::anchor() const { return aliases.empty() ? std::string() : upper(aliases.front()); }
int Document::slot(const std::string& alias) const {
    const auto at = std::find(aliases.begin(), aliases.end(), alias);
    return at == aliases.end() ? -1 : static_cast<int>(at - aliases.begin());
}

std::vector<uidef::menu::Screen> Document::screens() const {
    std::vector<uidef::menu::Screen> out;
    const std::function<void(const std::string&, const std::string&)> walk = [&](const std::string& id, const std::string& path) {
        const auto kids = children.find(id);
        if (kids == children.end()) return;
        for (const auto& c : kids->second) {
            const Object& o = objects.at(c);
            const std::string here = o.kind != "page" ? path : path + (path.empty() ? "" : " / ") + o.prop("caption");
            if (o.kind == "page") out.push_back({o.id, here});
            walk(c, here);
        }
    };
    walk(form, {});
    return out;
}

void Document::say(const std::function<std::string(const std::string&)>& say) {
    for (auto& [id, o] : objects)
        for (const char* key : {"caption", "message"})
            if (const auto at = o.props.find(key); at != o.props.end() && !at->second.empty()) at->second = say(at->second);
}

Document read(const std::string& path) {
    return from(uidef::rows::read(path, "screen", {"reckind", "objid", "parent", "ordinal", "kind", "flow", "binding",
                                                   "fontref", "props", "origin", "source"}), path);
}

Document from(const uidef::rows::Rows& table, const std::string& path) {
    Document d;
    d.error = table.error;
    if (!d.error.empty()) return d;
    std::vector<Object> all;
    try {
        for (const auto& r : table.rows) {
            const std::string what = upper(r.at("reckind"));
            if (what == "DOC") read_source(d, r.at("source"));
            if (what == "FONT") d.fonts.push_back(properties(r.at("props")));
            if (what != "OBJ") continue;
            Object o;
            o.id = r.at("objid");
            o.parent = r.at("parent");
            o.kind = lower(r.at("kind"));
            o.flow = lower(r.at("flow"));
            o.binding = r.at("binding");
            o.ordinal = whole_number(r.at("ordinal"), 0);
            o.font = whole_number(r.at("fontref"), 0);
            o.props = properties(r.at("props"));
            o.origin = properties(r.at("origin"));
            all.push_back(std::move(o));
        }
    } catch (const std::exception& e) {
        d.error = "The screen " + path + " cannot be used: " + e.what();
        return d;
    }

    std::stable_sort(all.begin(), all.end(), [](const Object& a, const Object& b) { return a.ordinal < b.ordinal; });
    std::map<std::string, std::vector<std::string>> asked;   // every row's, before any is refused
    for (const Object& o : all) {
        if (o.id.empty()) { d.problems.push_back("A row has no OBJID, so it is left out."); continue; }
        if (!d.objects.emplace(o.id, o).second) { d.problems.push_back("There are two rows with the OBJID " + o.id + "; the second is left out."); continue; }
        if (o.parent.empty() && o.kind == "form" && !o.on("modal") && d.form.empty()) d.form = o.id;
        else asked[o.parent].push_back(o.id);
    }
    if (d.form.empty()) { d.error = "The screen " + path + " has no window: a row of KIND form with no PARENT."; return d; }

    // From the window down, so a row in no window, or in itself, is never met.
    std::set<std::string> met{d.form};
    const std::function<void(const std::string&, bool)> keep = [&](const std::string& id, bool drawn) {
        for (const auto& c : asked[id]) {
            met.insert(c);
            const Object& o = d.objects.at(c);
            std::string why;
            if (drawn) why = why_not(d, o);
            if (!why.empty()) d.problems.push_back(c + " is left out: " + why);
            const bool good = drawn && why.empty();
            if (good) { d.children[id].push_back(c); bind_record(d, o); }
            keep(c, good);
        }
    };
    keep(d.form, true);
    for (const Object& o : all)
        if (!o.id.empty() && !met.count(o.id)) d.problems.push_back(o.id + " is left out: it is not in the window " + d.form + ".");
    return d;
}

} // namespace uidef::document
