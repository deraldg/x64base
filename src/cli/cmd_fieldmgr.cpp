// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// @dottalk.usage v1
// owner: DOT|FIELDMGR
// command: FIELDMGR
// category: schema
// status: supported
// noargs: report
// effect: mixed
// mutates: table-schema index metadata
// usage-access: FIELDMGR USAGE
// summary:
//   Inspect and modify field definitions for the current DBF through the shared
//   fields manager layer.
//
// usage:
//   FIELDMGR
//   FIELDMGR USAGE
//   FIELDMGR HELP
//   FIELDMGR SHOW
//   FIELDMGR LIST
//   FIELDMGR APPEND <name> <type>
//   FIELDMGR DELETE <name>
//   FIELDMGR MODIFY <name> NAME <newname>
//   FIELDMGR MODIFY <name> TYPE <type>
//   FIELDMGR MODIFY <name> TYPE W
//   FIELDMGR MODIFY <name> TO <newname> <type>
//   FIELDMGR COPY TO <target>
//   FIELDMGR VALIDATE
//   FIELDMGR CHECK
//   FIELDMGR REBUILD INDEXES
//
// examples:
//   FIELDMGR SHOW
//   FIELDMGR APPEND ZIP C10
//   FIELDMGR APPEND NOTES M
//   FIELDMGR DELETE ZIP
//   FIELDMGR MODIFY ZIP NAME POSTAL
//   FIELDMGR MODIFY PIC TYPE W
//   FIELDMGR VALIDATE
//
// notes:
//   FIELDMGR with no arguments shows current field metadata.
//   SHOW and LIST are read-only reports.
//   APPEND, DELETE, and MODIFY mutate table schema.
//   APPEND supports type M (first memo field on a memo-less table only;
//   token slot width is flavor-resolved, blank tokens are the null ref,
//   the sidecar autocreates on next USE). Landed 2026-08-12.
//   APPEND supports long field names on x64 (up to the X64M ceiling; the
//   descriptor gets the field_name_policy 10-byte token, ~n-mangled on
//   collision). Legacy flavors stay capped at 10. Landed 2026-08-12
//   (AIF-110, which also fixed the rewrite's missing writeCurrent -- the
//   blank-record corruption -- and the X64M temp-name identity stamp).
//   Known example drift: 'APPEND ZIP C10' below predates the paren
//   grammar; the parser wants C(10).
//   APPEND rewrites the table's file, so it needs the table EXCLUSIVELY (MW3,
//     AIF-177, owner ruling 2026-12-15 PT): refused, nothing changed, while
//     another session holds a table, record or write-intent lock, a reader
//     lease or a pending commit on the table.
//   MODIFY <name> TYPE W (DQ-0084 B5, 2026-12-18 PT, ruling B-d) turns an x64
//     memo field that carries the old binary flag into a BLOB field, in place:
//     every row is first read as bytes (all or nothing), then one header write
//     changes the type, clears the flag and sets the table's BLOB flag; rows
//     and .dtx objects are unchanged. Prints the BLOB check line, then reopens
//     the table. Refused: a text memo, any other type, a non-x64 table, a
//     table another session holds. Other MODIFY forms are not implemented yet.
//   COPY exports or copies field metadata through the fields manager layer.
//   VALIDATE and CHECK report field/schema consistency.
//   REBUILD INDEXES delegates index rebuild through the fields manager layer.
//   FIELDMGR is schema mutation capable and is not purely read-only.
//
// risk:
//   reads_schema: yes
//   mutates_schema: APPEND DELETE MODIFY
//   rebuilds_indexes: REBUILD INDEXES
//   writes_files: COPY may write through field manager behavior
//   mutates_table_data: schema operations may rewrite table structure through field manager behavior
//
// related:
//   STRUCT
//   FIELDS
//   DDL
//   CREATE
//   INDEX
//

#include "xbase/fields.hpp"
#include "cli/blob_retype.hpp"
#include "memo/memo_auto.hpp"
#include "memo/memostore.hpp"

#include <cctype>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace {
std::string trim_copy(std::string s)
{
    const auto is_space = [](unsigned char ch) { return std::isspace(ch); };

    while (!s.empty() && is_space(static_cast<unsigned char>(s.front()))) {
        s.erase(s.begin());
    }
    while (!s.empty() && is_space(static_cast<unsigned char>(s.back()))) {
        s.pop_back();
    }
    return s;
}

std::string upper_copy(std::string s)
{
    for (char& ch : s) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool ieq(const std::string& a, const std::string& b)
{
    return upper_copy(trim_copy(a)) == upper_copy(trim_copy(b));
}

std::vector<std::string> split_ws(const std::string& text)
{
    std::vector<std::string> out;
    std::istringstream iss(text);
    std::string tok;
    while (iss >> tok) {
        out.push_back(tok);
    }
    return out;
}

void print_result(const fields::Result& r)
{
    if (!r.message.empty()) {
        std::cout << r.message << "\n";
    }
}

// DQ-0084 B5: FIELDMGR MODIFY <field> TYPE W. The engine retypes the header;
// this side reads every row as bytes first (the engine does not link the memo
// store), prints the B3 check line for the field, and reopens the table with
// its memo store so the new type is what the session sees.
void modify_type_to_blob(xbase::DbArea& db, const std::string& fieldName)
{
    auto* store = dynamic_cast<dottalk::memo::MemoStore*>(cli_memo::memo_backend_for(db));
    cli_blob::BlobTally tally;
    const fields::Result r = fields::retypeMemoToBlob(
        db, fieldName,
        [&](xbase::DbArea& area, int field1, std::string& why) {
            return cli_blob::verify_rows_as_blob(area, field1, store, tally, why);
        });
    if (r.status != fields::Status::Ok) {
        print_result(r);
        return;
    }
    const int idx0 = fields::findFieldCI(db, fieldName);
    const std::string name = idx0 >= 0 ? db.fields()[static_cast<std::size_t>(idx0)].name : fieldName;
    tally.print("FIELDMGR MODIFY", [&](std::size_t) { return name; }, std::cout);

    const std::string path = db.filename();
    cli_memo::memo_auto_on_close(db);
    db.close();
    try {
        db.open(path);
    } catch (const std::exception& ex) {
        print_result(r);
        std::cout << "FIELDMGR MODIFY TYPE: the header was rewritten, but the reopen failed: "
                  << ex.what() << "\n";
        return;
    }
    std::string memo_err;
    if (!cli_memo::memo_auto_on_use(db, path, true, memo_err))
        std::cout << "FIELDMGR MODIFY TYPE: reopened, but the memo store did not attach: " << memo_err << "\n";
    print_result(r);
}

bool parse_append_spec(const std::string& rest,
                       xbase::FieldDef& fd,
                       std::string& err)
{
    return fields::parseFieldSpec(rest, fd, err);
}

void print_usage()
{
    std::cout << fields::usage();
}

} // namespace

void cmd_FIELDMGR(xbase::DbArea& db, std::istringstream& iss)
{
    const std::string rest = trim_copy(std::string{
        std::istreambuf_iterator<char>(iss),
        std::istreambuf_iterator<char>()
    });

    if (rest.empty()) {
        print_result(fields::show(db));
        return;
    }

    const std::vector<std::string> toks = split_ws(rest);
    if (toks.empty()) {
        print_result(fields::show(db));
        return;
    }

    const std::string op0 = upper_copy(toks[0]);

    if (op0 == "SHOW" || op0 == "LIST") {
        print_result(fields::show(db));
        return;
    }

    if (op0 == "APPEND") {
        std::string spec = trim_copy(rest.substr(toks[0].size()));
        if (spec.empty()) {
            std::cout << "FIELDMGR APPEND: missing field specification\n";
            std::cout << "Usage: FIELDMGR APPEND <name> <type>(<len>[,<dec>])\n";
            return;
        }

        xbase::FieldDef fd;
        std::string err;
        if (!parse_append_spec(spec, fd, err)) {
            std::cout << "FIELDMGR APPEND: " << err << "\n";
            return;
        }

        fields::AppendOptions opts;
        opts.rebuildIndexesIfPossible = false;
        opts.failIfIndexesPresent = false;

        const fields::Result r = fields::append(db, fd, opts);
        print_result(r);
        return;
    }

    if (op0 == "DELETE") {
        if (toks.size() < 2) {
            std::cout << "FIELDMGR DELETE: missing field name\n";
            std::cout << "Usage: FIELDMGR DELETE <name>\n";
            return;
        }

        const fields::Result r = fields::deleteField(db, toks[1]);
        print_result(r);
        return;
    }

    if (op0 == "MODIFY") {
        if (toks.size() < 3) {
            std::cout << "FIELDMGR MODIFY: incomplete command\n";
            std::cout << "Usage:\n";
            std::cout << "  FIELDMGR MODIFY <name> NAME <newname>\n";
            std::cout << "  FIELDMGR MODIFY <name> TYPE <type>(<len>[,<dec>])\n";
            std::cout << "  FIELDMGR MODIFY <name> TO <newname> <type>(<len>[,<dec>])\n";
            return;
        }

        const std::string fieldName = toks[1];
        const std::string mode = upper_copy(toks[2]);

        if (mode == "NAME") {
            if (toks.size() < 4) {
                std::cout << "FIELDMGR MODIFY NAME: missing new field name\n";
                return;
            }
            const fields::Result r = fields::modifyName(db, fieldName, toks[3]);
            print_result(r);
            return;
        }

        if (mode == "TYPE") {
            const std::string prefix =
                toks[0] + " " + toks[1] + " " + toks[2];
            std::string spec = trim_copy(rest.substr(prefix.size()));
            if (spec.empty()) {
                std::cout << "FIELDMGR MODIFY TYPE: missing type specification\n";
                return;
            }

            const std::string uspec = upper_copy(spec);
            if (uspec == "W" || uspec == "W(8)" || uspec == "BLOB") {
                modify_type_to_blob(db, fieldName);
                return;
            }

            xbase::FieldDef fd;
            std::string err;
            if (!fields::parseFieldSpec(fieldName + " " + spec, fd, err)) {
                std::cout << "FIELDMGR MODIFY TYPE: " << err << "\n";
                return;
            }

            const fields::Result r = fields::modifyType(db, fieldName, fd);
            print_result(r);
            return;
        }

        if (mode == "TO") {
            if (toks.size() < 5) {
                std::cout << "FIELDMGR MODIFY TO: incomplete command\n";
                return;
            }

            const std::string newName = toks[3];
            const std::string prefix =
                toks[0] + " " + toks[1] + " " + toks[2] + " " + toks[3];
            std::string spec = trim_copy(rest.substr(prefix.size()));
            if (spec.empty()) {
                std::cout << "FIELDMGR MODIFY TO: missing type specification\n";
                return;
            }

            xbase::FieldDef fd;
            std::string err;
            if (!fields::parseFieldSpec(newName + " " + spec, fd, err)) {
                std::cout << "FIELDMGR MODIFY TO: " << err << "\n";
                return;
            }

            const fields::Result r = fields::modifyTo(db, fieldName, fd);
            print_result(r);
            return;
        }

        std::cout << "FIELDMGR MODIFY: unknown mode '" << toks[2] << "'\n";
        return;
    }

    if (op0 == "COPY") {
        if (toks.size() < 3 || !ieq(toks[1], "TO")) {
            std::cout << "FIELDMGR COPY: expected 'TO'\n";
            std::cout << "Usage: FIELDMGR COPY TO <target>\n";
            return;
        }

        const std::string target = toks[2];

        if (toks.size() >= 4 && ieq(toks[3], "MAP")) {
            fields::CopyPlan plan;
            const fields::Result r = fields::copyToMap(db, target, plan);
            print_result(r);
            return;
        }

        const fields::Result r = fields::copyTo(db, target);
        print_result(r);
        return;
    }

    if (op0 == "VALIDATE") {
        print_result(fields::validate(db));
        return;
    }

    if (op0 == "CHECK") {
        print_result(fields::check(db));
        return;
    }

    if (op0 == "REBUILD") {
        if (toks.size() >= 2 && ieq(toks[1], "INDEXES")) {
            print_result(fields::rebuildIndexes(db));
            return;
        }

        std::cout << "FIELDMGR REBUILD: expected 'INDEXES'\n";
        return;
    }

    if (op0 == "USAGE" || op0 == "HELP" || op0 == "?") {
        print_usage();
        return;
    }

    std::cout << "FIELDMGR: unknown subcommand '" << toks[0] << "'\n";
    std::cout << "Type FIELDMGR HELP for usage.\n";
}
