// @dottalk.file v1
// subsystem: gui
// layer: service
// owns: the Metadata page's server source: the schema model read over XWP META (metadata viewer M5b, DQ-0095)
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: candidate
#include "workbench_metadata_server.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <unordered_map>

#include "xwp/xwp_client.hpp"

namespace dottalk::workbench {

namespace {

std::string trim(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    std::size_t i = 0;
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    return s.substr(i);
}
std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
// A cell as text: NULL is empty, numbers and booleans as decimal digits.
std::string cell(const xwp::Column& c, const xwp::Cell& v) {
    if (v.tag != xwp::kTagValue) return {};
    namespace J = xwp::jdbc;
    if (c.jdbc_type == J::INTEGER || c.jdbc_type == J::BIGINT || c.jdbc_type == J::BOOLEAN) return std::to_string(v.i);
    return v.text;
}
// Column index by name in one answer; -1 when the server did not send it.
int col(const xwp::client::Result& r, const char* name) {
    for (std::size_t i = 0; i < r.cols.size(); ++i) if (r.cols[i].name == name) return static_cast<int>(i);
    return -1;
}
std::string at(const xwp::client::Result& r, const std::vector<xwp::Cell>& row, int i) {
    return i < 0 || static_cast<std::size_t>(i) >= row.size() ? std::string{} : cell(r.cols[static_cast<std::size_t>(i)], row[static_cast<std::size_t>(i)]);
}
// Stored display hints only, as the harvest keeps them (measure_test_schemas
// stored_display: provenance "stored" or "domain:*"; derived ones left out).
bool stored(const std::string& prov) { return prov == "stored" || prov.rfind("domain:", 0) == 0; }

}  // namespace

bool parse_server_spec(const std::string& spec_in, ServerSpec& out, std::string& err) {
    const std::string spec = trim(spec_in);
    const auto colon = spec.find(':'), slash = spec.find('/');
    if (colon == std::string::npos || slash == std::string::npos || slash < colon || colon == 0 || slash + 1 >= spec.size()) {
        err = "a server is host:port/database (got '" + spec + "')";
        return false;
    }
    out.host = spec.substr(0, colon);
    try {
        const int p = std::stoi(spec.substr(colon + 1, slash - colon - 1));
        if (p <= 0 || p > 65535) throw 0;
        out.port = static_cast<std::uint16_t>(p);
    } catch (...) { err = "the server port is not a number from 1 to 65535"; return false; }
    out.database = spec.substr(slash + 1);
    return true;
}

bool server_spec_from_env(ServerSpec& out, std::string& err) {
    err.clear();
    const char* s = std::getenv("UIDEF_SERVER");
    if (!s || !*s) return false;
    if (!parse_server_spec(s, out, err)) { err = "UIDEF_SERVER: " + err; return false; }
    if (const char* m = std::getenv("UIDEF_SERVER_MEMBER")) out.member = m;
    if (const char* f = std::getenv("UIDEF_SERVER_TOKEN_FILE")) out.token_file = f;
    if (out.member.empty() || out.token_file.empty()) {
        err = "UIDEF_SERVER is set, but UIDEF_SERVER_MEMBER and UIDEF_SERVER_TOKEN_FILE are both needed";
        return false;
    }
    return true;
}

MetadataModel inspect_metadata_server(const ServerSpec& spec) {
    MetadataModel m;
    m.folder = "server " + spec.text();
    std::string token;
    {
        std::ifstream in(spec.token_file, std::ios::binary);
        if (!in) { m.error = "cannot read the token file " + spec.token_file; return m; }
        std::getline(in, token);
        token = trim(token);
        if (token.empty()) { m.error = "the token file " + spec.token_file + " is empty"; return m; }
    }
    xwp::net::Startup wsa;   // Winsock for this read (refcounted; a no-op off Windows)
    xwp::client::Client c;
    std::string err, display;
    if (!c.connect(spec.host, spec.port, spec.database, {{"application_name", "arctictalk_workbench metadata"}},
                   "uidef-wx", err)) {
        m.error = "server " + spec.text() + ": " + err;
        return m;
    }
    if (!c.auth(spec.member, token, err, &display)) {
        m.error = "server " + spec.text() + ": login as " + spec.member + " refused (" + err + ")";
        return m;
    }
    if (c.minor() < 4) {
        m.error = "server " + spec.text() + " speaks XWP 1." + std::to_string(c.minor()) +
                  ": indexes and relations need 1.4 (x64base_sqld from 2026-12-19)";
        c.bye();
        return m;
    }
    std::string server_version = c.welcome() ? c.welcome()->server_name + " " + c.welcome()->server_version : std::string("x64base_sqld");
    auto need = [&](std::uint8_t kind, const char* what) {
        auto r = c.meta(kind, "");
        if (!r.ok()) m.error = "server " + spec.text() + ": META " + what + " failed (" + r.message() + ")";
        return r;
    };
    const auto tabs = need(xwp::Meta::Tables, "tables");
    if (!m.ok()) return m;
    const auto disp = need(xwp::Meta::Display, "display hints");
    if (!m.ok()) return m;
    const auto pks = need(xwp::Meta::PrimaryKeys, "primary keys");
    if (!m.ok()) return m;
    const auto idx = need(xwp::Meta::Indexes, "indexes");
    if (!m.ok()) return m;
    const auto fks = need(xwp::Meta::ImportedKeys, "imported keys");
    if (!m.ok()) return m;

    MetaFamily fam;
    fam.id = "server:" + spec.text();
    fam.name = "server " + spec.text();
    fam.kind = "schema";
    fam.category = "server";
    fam.lives = spec.text();
    const MetaEvidence ev{"XWP_META", "measured", server_version, "META kinds 1, 3, 4, 6 and 7 over one connection as " + spec.member};
    fam.evidence.push_back(ev);
    m.families.push_back(fam);

    std::unordered_map<std::string, std::size_t> by_name;   // upper(name) -> table index
    const int tn = col(tabs, "TABLE_NAME"), tt = col(tabs, "TABLE_TYPE");
    for (const auto& row : tabs.rows) {
        MetaTable t;
        t.name = at(tabs, row, tn);
        t.id = "server:" + spec.text() + ":" + t.name;
        t.family = m.families[0].name;
        t.family_index = 0;
        t.kind = upper(at(tabs, row, tt)) == "VIEW" ? "view" : "table";
        t.flavor = "x64";
        t.where = spec.text();
        t.run = server_version;
        t.evidence.push_back(ev);
        by_name[upper(t.name)] = m.tables.size();
        m.families[0].tables.push_back(m.tables.size());
        m.tables.push_back(std::move(t));
    }
    auto table_of = [&](const std::string& name) -> MetaTable* {
        const auto it = by_name.find(upper(name));
        return it == by_name.end() ? nullptr : &m.tables[it->second];
    };
    {   // fields + stored display hints (kind 6 carries the type facts too)
        const int t = col(disp, "TABLE_NAME"), n = col(disp, "COLUMN_NAME"), o = col(disp, "ORDINAL_POSITION"),
                  ty = col(disp, "X64_TYPE"), ln = col(disp, "FIELD_LENGTH"), de = col(disp, "FIELD_DECIMALS");
        const int cap = col(disp, "CAPTION"), caps = col(disp, "CAPTION_SOURCE"), msg = col(disp, "CAPTION_MSGID"),
                  fmt = col(disp, "FORMAT"), fmts = col(disp, "FORMAT_SOURCE"), hid = col(disp, "HIDDEN"),
                  hids = col(disp, "HIDDEN_SOURCE"), hlp = col(disp, "HELP"), hlps = col(disp, "HELP_SOURCE"),
                  dom = col(disp, "DOMAIN");
        for (const auto& row : disp.rows) {
            MetaTable* tb = table_of(at(disp, row, t));
            if (!tb) continue;
            MetaField f;
            f.ordinal = at(disp, row, o); f.name = at(disp, row, n); f.type = at(disp, row, ty);
            f.width = at(disp, row, ln); f.decimals = at(disp, row, de);
            std::set<std::string> provs;
            if (stored(at(disp, row, caps))) {
                f.caption = at(disp, row, cap); f.msgid = at(disp, row, msg); provs.insert(at(disp, row, caps));
            }
            if (stored(at(disp, row, fmts))) { f.format = at(disp, row, fmt); provs.insert(at(disp, row, fmts)); }
            if (stored(at(disp, row, hids))) { f.hidden = at(disp, row, hid) == "YES" ? "T" : "F"; provs.insert(at(disp, row, hids)); }
            if (stored(at(disp, row, hlps))) { f.help = at(disp, row, hlp); provs.insert(at(disp, row, hlps)); }
            f.domain = at(disp, row, dom);
            for (const auto& p : provs) f.display_source += (f.display_source.empty() ? "" : ", ") + p;
            tb->fields.push_back(std::move(f));
        }
    }
    {   // primary keys
        const int t = col(pks, "TABLE_NAME"), n = col(pks, "COLUMN_NAME");
        for (const auto& row : pks.rows)
            if (MetaTable* tb = table_of(at(pks, row, t)))
                tb->primary_key += (tb->primary_key.empty() ? "" : ",") + at(pks, row, n);
    }
    {   // index tags
        const int t = col(idx, "TABLE_NAME"), n = col(idx, "INDEX_NAME"), on = col(idx, "COLUMN_NAME"),
                  nu = col(idx, "NON_UNIQUE"), ct = col(idx, "X64_CONTAINER"), fm = col(idx, "X64_FORMAT");
        for (const auto& row : idx.rows) {
            MetaTable* tb = table_of(at(idx, row, t));
            if (!tb || at(idx, row, n).empty()) continue;
            tb->tags.push_back({at(idx, row, n), at(idx, row, on), at(idx, row, nu) == "0" ? "T" : "F",
                                at(idx, row, ct), at(idx, row, fm)});
        }
    }
    {   // relations: one row per column pair; kept per FK_NAME in order
        const int pt = col(fks, "PKTABLE_NAME"), pc = col(fks, "PKCOLUMN_NAME"), ft = col(fks, "FKTABLE_NAME"),
                  fc = col(fks, "FKCOLUMN_NAME"), nm = col(fks, "FK_NAME");
        std::map<std::pair<std::string, std::string>, std::size_t> seen;   // (child table, fk name) -> declared index
        for (const auto& row : fks.rows) {
            MetaTable* child = table_of(at(fks, row, ft));
            if (!child) continue;
            const std::string parent_name = at(fks, row, pt);
            const auto key = std::make_pair(child->name, at(fks, row, nm) + "|" + parent_name);
            auto it = seen.find(key);
            if (it == seen.end()) {
                dottalk::datadict::DeclaredRelation d;
                d.parent = parent_name;
                d.child = child->name;
                MetaTable* parent = table_of(parent_name);
                if (!parent) d.missing.push_back(parent_name);
                it = seen.emplace(key, child->declared.size()).first;
                child->declared.push_back(std::move(d));
                if (parent) {
                    child->relations.push_back({"references (parent)", parent->name, parent->family});
                    parent->relations.push_back({"referenced by (child)", child->name, child->family});
                }
            }
            child->declared[it->second].on.emplace_back(at(fks, row, fc), at(fks, row, pc));
        }
    }
    // Tables in name order, ignoring case (the folder walk's order), not the
    // order the server happened to list them in.
    std::stable_sort(m.families[0].tables.begin(), m.families[0].tables.end(), [&m](std::size_t x, std::size_t y) {
        return upper(m.tables[x].name) < upper(m.tables[y].name);
    });
    for (auto& t : m.tables) {   // the measured row count, as the harvest records it
        if (t.kind == "view") continue;
        auto r = c.query("SELECT COUNT(*) FROM " + t.name);
        if (r.ok() && !r.rows.empty() && !r.rows[0].empty() && !r.cols.empty()) t.rows = cell(r.cols[0], r.rows[0][0]);
        else m.diagnostics.push_back("rows of " + t.name + " not counted: " + r.message());
    }
    for (auto& t : m.tables)
        std::stable_sort(t.fields.begin(), t.fields.end(), [](const MetaField& x, const MetaField& y) {
            auto n = [](const std::string& s) { try { return std::stol(s); } catch (...) { return 0L; } };
            return n(x.ordinal) < n(y.ordinal);
        });
    m.diagnostics.push_back("read over XWP 1." + std::to_string(c.minor()) + " from " + server_version +
                            "; field rules are not served over XWP");
    c.bye();
    return m;
}

std::size_t best_family_match(const MetadataModel& m, const MetaFamily& with, const MetadataModel& with_model) {
    std::set<std::string> names;
    for (const auto ti : with.tables) names.insert(upper(with_model.tables[ti].name));
    std::size_t best = static_cast<std::size_t>(-1), best_n = 0;
    for (std::size_t i = 0; i < m.families.size(); ++i) {
        std::size_t n = 0;
        for (const auto ti : m.families[i].tables) n += names.count(upper(m.tables[ti].name));
        if (n > best_n) { best = i; best_n = n; }
    }
    return best;
}

}  // namespace dottalk::workbench
