// @dottalk.file v1
// subsystem: xbase
// layer: header
// owns: reading a dBASE II (CP/M, version byte 0x02) table header and fields
// project: project.x64base.runtime
// lane: AIF-212
// owner: member.derald
// status: supported

// xbase_dbase2.hpp
// dBASE II is READ ONLY here: DbArea::open() forces it, and nothing in the
// engine writes this layout. Layout: src/formats/spec/dbf_header.json. Plan:
// docs/maintenance/lanes/dbase2_cpm/DBASE2_CPM_COMPATIBILITY_SCOPING_V1.md.
#pragma once

#include "xbase_vfp.hpp"

#include <algorithm>
#include <cstring>
#include <istream>
#include <stdexcept>
#include <string>
#include <vector>

namespace xbase {

constexpr std::uint8_t DBF_VERSION_DBASE2 = 0x02;

namespace dbase2_loader {

constexpr std::size_t   kMaxFields = 32;
constexpr std::uint64_t kDataStart = 521;   // fixed: 8 + 32 * 16 + 1

struct Layout {
    Dbase2Header             header{};
    std::vector<Dbase2Field> fields;
};

inline std::string storedName(const Dbase2Field& f) {
    return std::string(f.name, strnlen(f.name, sizeof(f.name)));
}

// What USE says after opening one: read only, and the name to type for each
// field whose stored name holds a colon.
inline std::string openNote(const DbArea& a) {
    std::string note = "dBASE II table: opened read-only. COPY TO <file> AS X64 makes a copy you can edit.";
    for (std::size_t i = 0; i < a.rawFields().size() && i < a.fields().size(); ++i) {
        const auto& raw = a.rawFields()[i].field_name;
        const std::string stored(raw, strnlen(raw, sizeof(raw)));
        if (stored != a.fields()[i].name)
            note += "\n  Field " + stored + " is used as " + a.fields()[i].name + ".";
    }
    return note;
}

// The name the engine uses. dBASE II allowed a colon in a field name, which the
// expression language does not; it did not allow an underscore, so ':' -> '_'
// cannot collide in a file dBASE II made. parse() refuses a file where it does.
inline std::string engineName(const Dbase2Field& f) {
    std::string n = storedName(f);
    std::replace(n.begin(), n.end(), ':', '_');
    return n;
}

// Read and CHECK the whole header. 0x02 is also listed as a FoxBASE mark, and
// one byte is thin evidence, so the numbers must agree with each other before
// any record is shown: a file that does not add up is refused, never guessed at.
inline Layout parse(std::istream& fp) {
    const auto refuse = [](const std::string& why) {
        throw std::runtime_error("Not a readable dBASE II table (version 0x02): " + why);
    };

    fp.clear();
    fp.seekg(0, std::ios::end);
    const std::uint64_t size = static_cast<std::uint64_t>(fp.tellg());
    if (size < kDataStart) refuse("the file is shorter than its 521-byte header");

    Layout out;
    fp.seekg(0, std::ios::beg);
    if (!disk::read(fp, out.header)) refuse("header read failed");

    std::uint64_t width = 1;   // the deletion flag
    while (out.fields.size() < kMaxFields) {
        Dbase2Field f{};
        if (!disk::read(fp, f)) refuse("field list read failed");
        if (static_cast<std::uint8_t>(f.name[0]) == HEADER_TERM_BYTE) break;

        const std::string stored = storedName(f);
        const auto alpha = [](char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); };
        const auto name_ok = [&](char c) { return alpha(c) || (c >= '0' && c <= '9') || c == ':' || c == '_'; };
        if (stored.empty() || !alpha(stored[0]) ||
            !std::all_of(stored.begin(), stored.end(), name_ok))
            refuse("field " + std::to_string(out.fields.size() + 1) + " has no valid name");
        if (f.type != 'C' && f.type != 'N' && f.type != 'L')
            refuse("field " + stored + " is not type C, N or L");
        if (f.length == 0) refuse("field " + stored + " has no width");
        for (const auto& seen : out.fields)
            if (engineName(seen) == engineName(f))
                refuse("two fields would both be named " + engineName(f));

        width += f.length;
        out.fields.push_back(f);
    }

    if (out.fields.empty()) refuse("it has no fields");
    if (width != out.header.record_size)
        refuse("its fields add up to " + std::to_string(width) + " bytes but the record length is " +
               std::to_string(out.header.record_size));
    if (size < kDataStart + width * out.header.num_recs)
        refuse("it is too short for its " + std::to_string(out.header.num_recs) + " records");
    return out;
}

// Bytes after the last counted record are leftovers from CP/M's disk blocks;
// the header count is the only authority, and it is what the area gets.
inline void readHeader(DbArea& area, std::istream& fp) {
    const Layout t = parse(fp);
    HeaderRec h{};
    h.version         = DBF_VERSION_DBASE2;
    h.last_updated[0] = t.header.yy;
    h.last_updated[1] = t.header.mm;
    h.last_updated[2] = t.header.dd;
    h.num_of_recs     = t.header.num_recs;
    h.data_start      = static_cast<std::int16_t>(kDataStart);
    h.cpr             = static_cast<std::int16_t>(t.header.record_size);
    area.setHeader(h);
    area.setKind(detect_area_kind_from_version(DBF_VERSION_DBASE2));
}

inline void readFields(DbArea& area, std::istream& fp, std::vector<VfpFieldExtras>& extras) {
    const Layout t = parse(fp);
    extras.clear();
    area.clearFields();
    for (const auto& f : t.fields) {
        FieldDef fd;
        fd.name     = engineName(f);
        fd.type     = f.type;
        fd.length   = f.length;
        fd.decimals = f.decimals;

        // The raw descriptor keeps the stored name: findFieldCI() falls back to
        // it, so EMP:NMBR still resolves wherever a command looks a name up.
        FieldRec fr{};
        std::memcpy(fr.field_name, f.name, sizeof(fr.field_name));
        fr.field_type     = f.type;
        fr.field_length   = f.length;
        fr.decimal_places = f.decimals;

        area.addField(std::move(fd));
        area.addRawField(fr);
        extras.push_back(VfpFieldExtras{});
    }
    area.setFieldExtras(extras);
}

} // namespace dbase2_loader
} // namespace xbase
