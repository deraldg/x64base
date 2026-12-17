// @dottalk.file v1
// subsystem: cli
// layer: helper
// owns: GeoJSON reader
// project: project.x64base.runtime
// lane: AIF-206
// owner: member.derald
// status: supported

// cli/geojson_tree.hpp -- GeoJSON reading helpers shared by IMPORTSQL FILE
// ... FORMAT GEOJSON|GEOJSONSEQ and EXPORT ... GEOJSON|GEOJSONSEQ (AIF-206 M4,
// rulings G-a..G-g, 2026-12-16 PT). One validator for both directions, so a
// geometry EXPORT writes is one IMPORTSQL takes back.
//
//   JNode           a JSON tree that keeps each number's source text
//   LexemeTreeSax   nlohmann SAX handler that builds it (duplicate keys refused)
//   geo_dump        compact text of a node, numbers as written
//   geo_crs_ok      G-d: a crs member is taken only for CRS84 / EPSG:4326
//   geo_members_ok  G-f: members outside RFC 7946 (other than bbox) are refused
//   geo_geometry    G-e: the seven geometry types, 2-3 numbers per position,
//                   LineString >= 2 positions, rings >= 4 positions and closed
#pragma once

#include <cctype>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace cli_geojson {

struct JNode
{
    char kind = 'z';   // o object, a array, s string, n number, b boolean, z null
    std::string text;  // string bytes, a number's source spelling, "T"/"F"
    std::vector<std::pair<std::string, JNode>> members;
    std::vector<JNode> items;

    const JNode* member(const std::string& k) const
    {
        for (const auto& m : members)
            if (m.first == k)
                return &m.second;
        return nullptr;
    }
};

// A DOM that keeps each number's source text (nlohmann's own DOM keeps a
// double), so 12.50 and -122.4194 are stored as written.
class LexemeTreeSax
{
public:
    using json = nlohmann::json;
    JNode root;
    std::string error;

    bool null() { return value(JNode{}); }
    bool boolean(bool v) { JNode n; n.kind = 'b'; n.text = v ? "T" : "F"; return value(std::move(n)); }
    bool number_integer(json::number_integer_t v) { return number(std::to_string(v)); }
    bool number_unsigned(json::number_unsigned_t v) { return number(std::to_string(v)); }
    bool number_float(json::number_float_t, const std::string& s) { return number(s); }
    bool string(std::string& v) { JNode n; n.kind = 's'; n.text = v; return value(std::move(n)); }
    bool binary(json::binary_t&) { return fail("binary values are not JSON text"); }
    bool start_object(std::size_t) { JNode n; n.kind = 'o'; return open(std::move(n)); }
    bool key(std::string& k)
    {
        for (const auto& m : stack_.back()->members)
            if (m.first == k)
                return fail("key '" + k + "' appears twice in one object");
        key_ = k;
        return true;
    }
    bool end_object() { stack_.pop_back(); return true; }
    bool start_array(std::size_t) { JNode n; n.kind = 'a'; return open(std::move(n)); }
    bool end_array() { stack_.pop_back(); return true; }
    bool parse_error(std::size_t pos, const std::string&, const nlohmann::detail::exception& ex)
    {
        if (error.empty())
            error = "not valid JSON at byte " + std::to_string(pos) + " (" + ex.what() + ")";
        return false;
    }

private:
    std::vector<JNode*> stack_;
    std::string key_;
    bool started_ = false;
    bool fail(const std::string& why) { if (error.empty()) error = why; return false; }
    bool number(const std::string& s) { JNode n; n.kind = 'n'; n.text = s; return value(std::move(n)); }
    JNode* place(JNode&& n)
    {
        if (stack_.empty())
        {
            if (started_)
                return nullptr;
            started_ = true;
            root = std::move(n);
            return &root;
        }
        JNode* parent = stack_.back();
        if (parent->kind == 'o')
        {
            parent->members.emplace_back(key_, std::move(n));
            return &parent->members.back().second;
        }
        parent->items.push_back(std::move(n));
        return &parent->items.back();
    }
    bool value(JNode&& n) { if (!place(std::move(n))) return fail("more than one JSON value"); return true; }
    bool open(JNode&& n)
    {
        JNode* at = place(std::move(n));
        if (!at)
            return fail("more than one JSON value");
        stack_.push_back(at);
        return true;
    }
};

inline void geo_dump(const JNode& n, std::string& out)
{
    switch (n.kind)
    {
    case 'o':
        out += '{';
        for (std::size_t i = 0; i < n.members.size(); ++i)
        {
            if (i) out += ',';
            out += nlohmann::json(n.members[i].first).dump();
            out += ':';
            geo_dump(n.members[i].second, out);
        }
        out += '}';
        return;
    case 'a':
        out += '[';
        for (std::size_t i = 0; i < n.items.size(); ++i)
        {
            if (i) out += ',';
            geo_dump(n.items[i], out);
        }
        out += ']';
        return;
    case 's': out += nlohmann::json(n.text).dump(); return;
    case 'n': out += n.text; return;
    case 'b': out += n.text == "T" ? "true" : "false"; return;
    default:  out += "null"; return;
    }
}

// G-d: a legacy "crs" member, taken only for WGS84 longitude/latitude.
inline bool geo_crs_ok(const JNode& crs, std::string& why)
{
    const JNode* props = crs.kind == 'o' ? crs.member("properties") : nullptr;
    const JNode* name = props && props->kind == 'o' ? props->member("name") : nullptr;
    if (name && name->kind == 's')
    {
        std::string u = name->text;
        for (char& c : u) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (u == "URN:OGC:DEF:CRS:OGC:1.3:CRS84" || u == "URN:OGC:DEF:CRS:OGC::CRS84" ||
            u == "CRS84" || u == "EPSG:4326" || u == "URN:OGC:DEF:CRS:EPSG::4326")
            return true;
        why = "the crs names '" + name->text + "'; only WGS84 longitude/latitude (CRS84, "
              "EPSG:4326) is taken, and nothing is reprojected (ruling G-d)";
        return false;
    }
    why = "a crs member that does not name CRS84 or EPSG:4326 (ruling G-d)";
    return false;
}

// G-f: every member of `obj` must be one of `allowed`, "bbox", or a WGS84 "crs".
inline bool geo_members_ok(const JNode& obj, std::initializer_list<const char*> allowed,
                    const char* what, std::string& why)
{
    for (const auto& m : obj.members)
    {
        bool ok = m.first == "bbox";
        for (const char* a : allowed)
            if (m.first == a) ok = true;
        if (!ok && m.first == "crs")
        {
            if (!geo_crs_ok(m.second, why))
                return false;
            ok = true;
        }
        if (!ok)
        {
            why = std::string(what) + " member '" + m.first +
                  "' is not part of GeoJSON (RFC 7946); extra members are refused (ruling G-f)";
            return false;
        }
    }
    return true;
}

inline bool geo_position(const JNode& p, std::string& why)
{
    if (p.kind != 'a' || p.items.size() < 2 || p.items.size() > 3)
    {
        why = "a position must be 2 or 3 numbers (longitude, latitude[, height]) (ruling G-e)";
        return false;
    }
    for (const auto& c : p.items)
        if (c.kind != 'n')
        {
            why = "a position holds a value that is not a number (ruling G-e)";
            return false;
        }
    return true;
}

inline bool geo_positions(const JNode& a, std::size_t min_count, const char* what, std::string& why)
{
    if (a.kind != 'a')
    {
        why = std::string(what) + " coordinates must be an array";
        return false;
    }
    for (const auto& p : a.items)
        if (!geo_position(p, why))
            return false;
    if (!a.items.empty() && a.items.size() < min_count)
    {
        why = std::string(what) + " needs at least " + std::to_string(min_count) + " positions";
        return false;
    }
    return true;
}

inline bool geo_ring(const JNode& r, std::string& why)
{
    if (!geo_positions(r, 4, "a polygon ring", why))
        return false;
    if (r.items.empty())
        return true;
    const JNode& a = r.items.front();
    const JNode& b = r.items.back();
    bool same = a.items.size() == b.items.size();
    for (std::size_t i = 0; same && i < a.items.size(); ++i)
        same = std::strtod(a.items[i].text.c_str(), nullptr) ==
               std::strtod(b.items[i].text.c_str(), nullptr);
    if (!same)
    {
        why = "a polygon ring is not closed (its first and last positions differ) (ruling G-e)";
        return false;
    }
    return true;
}

inline bool geo_geometry(const JNode& g, std::string& why, int depth = 0)
{
    if (g.kind != 'o')
    {
        why = "a geometry must be an object or null";
        return false;
    }
    const JNode* type = g.member("type");
    if (!type || type->kind != 's')
    {
        why = "a geometry has no \"type\"";
        return false;
    }
    const std::string& t = type->text;
    if (t != "Point" && t != "MultiPoint" && t != "LineString" && t != "MultiLineString" &&
        t != "Polygon" && t != "MultiPolygon" && t != "GeometryCollection")
    {
        why = "'" + t + "' is not a GeoJSON geometry type (RFC 7946)";
        return false;
    }
    if (t == "GeometryCollection")
    {
        if (!geo_members_ok(g, {"type", "geometries"}, "a GeometryCollection", why))
            return false;
        const JNode* gs = g.member("geometries");
        if (!gs || gs->kind != 'a')
        {
            why = "a GeometryCollection has no \"geometries\" array";
            return false;
        }
        if (depth > 16)
        {
            why = "GeometryCollections nested too deep";
            return false;
        }
        for (const auto& child : gs->items)
            if (!geo_geometry(child, why, depth + 1))
                return false;
        return true;
    }
    if (!geo_members_ok(g, {"type", "coordinates"}, ("a " + t).c_str(), why))
        return false;
    const JNode* c = g.member("coordinates");
    if (!c || c->kind != 'a')
    {
        why = "a " + t + " has no \"coordinates\" array";
        return false;
    }
    if (t == "Point")
        return geo_position(*c, why);
    if (t == "MultiPoint")
        return geo_positions(*c, 1, "a MultiPoint", why);
    if (t == "LineString")
        return geo_positions(*c, 2, "a LineString", why);
    if (t == "MultiLineString" || t == "Polygon")
    {
        for (const auto& part : c->items)
            if (t == "Polygon" ? !geo_ring(part, why) : !geo_positions(part, 2, "a LineString", why))
                return false;
        return true;
    }
    if (t == "MultiPolygon")
    {
        for (const auto& poly : c->items)
        {
            if (poly.kind != 'a')
            {
                why = "a MultiPolygon part must be an array of rings";
                return false;
            }
            for (const auto& ring : poly.items)
                if (!geo_ring(ring, why))
                    return false;
        }
        return true;
    }
    why = "'" + t + "' is not a GeoJSON geometry type (RFC 7946)";
    return false;
}

// Parse one GeoJSON geometry text with the tree above and check it. Empty
// `why` and true on success; `out` is the compact text, numbers as written.
inline bool geometry_text_ok(const std::string& text, std::string& out, std::string& why)
{
    LexemeTreeSax sax;
    const bool parsed = nlohmann::json::sax_parse(text, &sax);
    if (!parsed || !sax.error.empty())
    {
        why = sax.error.empty() ? std::string("the geometry is not valid JSON") : "the geometry is " + sax.error;
        return false;
    }
    if (!geo_geometry(sax.root, why))
        return false;
    out.clear();
    geo_dump(sax.root, out);
    return true;
}

} // namespace cli_geojson
