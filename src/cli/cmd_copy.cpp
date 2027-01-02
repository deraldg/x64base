// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// src/cli/cmd_copy.cpp
// @dottalk.usage v1
// owner: DOT|COPY
// command: COPY
// category: file-table
// status: supported
// noargs: usage
// effect: copy-or-convert
// mutates: filesystem
// usage-access: COPY USAGE
// summary:
//   Copy the current DBF, convert the current table to a target DBF flavor, or
//   copy a filesystem file.
//
// usage:
//   COPY USAGE
//   COPY TO <DBFNAME> [WITH SIDECARS] [WITHOUT RULES] [OVERWRITE]
//   COPY TO <DBFNAME> AS <MSDOS|DBASE|FOX26|FOXPRO|VFP|X64> [KEY DROP] [WITHOUT RULES] [OVERWRITE]
//   COPY TO <DBFNAME> AS X64 VECTOR [KEY DROP] [WITHOUT RULES] [OVERWRITE]
//   COPY FILE <SRC> TO <DST> [OVERWRITE]
//   COPY MEMO <FIELD> TO <FILE> [RAW] [OVERWRITE]   (FoxPro/VFP .fpt, G unwraps; x64 BLOB W bytes)
//   COPY TABLE TO <WS> [WITH INDEXES] [OVERWRITE]
//   COPY TABLE FROM <WS> [WITH INDEXES] [OVERWRITE]
//   COPY TABLE <STEM> TO <WS> [WITH INDEXES] [OVERWRITE]
//   COPY TABLE <STEM> FROM <WS> [WITH INDEXES] [OVERWRITE]
//   COPY TABLE <STEM> FROM <WS> TO <WS> [WITH INDEXES] [OVERWRITE]
//
// examples:
//   COPY TO students_copy
//   COPY TO students_x64 AS X64 VECTOR OVERWRITE
//   COPY TO students_vfp AS VFP
//   COPY TO students_backup WITH SIDECARS OVERWRITE
//   COPY FILE source.txt TO tmp\source_copy.txt OVERWRITE
//   COPY TABLE TO mcc_v3 WITH INDEXES
//   COPY TABLE FROM mcc_x64 WITH INDEXES OVERWRITE
//   COPY TABLE STUDENTS TO mcc_v3 WITH INDEXES
//   COPY TABLE STUDENTS FROM mcc_x64 TO mcc_v3 WITH INDEXES OVERWRITE
//
// notes:
//   A target table name longer than the build's table-name cap (192 bytes by
//   default, owner ruling 2026-12-15 PT) is refused before anything is written:
//   sidecar names add up to 63 bytes and file names stop at 255.
//   COPY USAGE prints usage and does not require an open table.
//   COPY TO requires an open table.
//   COPY TO carries the table's memo store (.dtx/.fpt/.dbt) every time, with or
//   without WITH SIDECARS (2026-12-08); COPY TO AS X64 from an x64 table does
//   too. Without it the copy's memo fields read empty.
//   COPY FILE does not require an open table.
//   COPY TABLE DEFAULTS THE STEM, FROM AND TO INDEPENDENTLY. An omitted
//   <STEM> is the table open in the CURRENT work area; an omitted FROM or
//   TO is the CURRENT workspace. So TO <WS> pushes out and FROM <WS>
//   pulls in, and any form that omits the stem requires an open table
//   while the forms naming one do not. This mirrors COPY TO, which also
//   reads the current area. Omitting BOTH FROM and TO is refused rather
//   than treated as a copy onto itself.
//   THE PULL FORM OVERWRITES WHAT YOU ARE LOOKING AT, which is why the
//   open-destination refusal below is not a corner case: COPY TABLE FROM
//   <WS> takes the stem from the current area and writes into the current
//   workspace, so its destination is usually the very file that area has
//   open. Close it first.
//   NO DESTINATION LEG MAY BE A FILE OPEN IN A WORK AREA. Rewriting the
//   bytes under a live area leaves the engine holding a header that no
//   longer describes the file -- a record count and field map from the old
//   table over the new one, which reads as data rather than as an error.
//   The run refuses and names the areas, having written nothing.
//   COPY TABLE requires every workspace it uses -- named or defaulted --
//   to be OPEN in this session. The catalog columns are never consulted.
//   A name that is not open is refused and WORKSPACE SWITCH is the fix.
//   WHICH ROOTS IT USES DEPENDS ON WHETHER THE WORKSPACE IS CURRENT. The
//   CURRENT workspace resolves through the LIVE PATH SLOTS, because those
//   are what every other command resolves a filename through and because
//   WORKSPACE LOAD ... MEMO RAM moves them WITHOUT re-stamping membership
//   (workspace_roots_ensure_stamped is called only from SWITCH and NEW).
//   A non-current workspace resolves through its R131 stamp, which is the
//   only authority available for it. Each run prints [slots] or [stamp]
//   per side, and a stamp that disagrees with the slots is reported.
//   COPY TABLE MOVES COMPANIONS AND INDEXES FROM DIFFERENT ROOTS, which is
//   the whole reason it exists. A memo (.dbt/.fpt/.dtx) sits BESIDE the table
//   under DBFROOT; an index container (.cdx/.cdx.meta/.cnx/.inx, and
//   the .cdx.d environment) sits under IDXROOT. WITH SIDECARS cannot do
//   this -- it builds every candidate from the source table's own
//   directory -- so the two flags are not interchangeable.
//   TWO WORKSPACES CAN SHARE ROOTS, and that is refused separately from
//   naming the same workspace twice: a WORKSPACE NEW stamps from whatever
//   the slots hold, so two made without a SET PATH between them are
//   distinct handles over one directory. Every leg would copy a file onto
//   itself, so the run refuses by PATH as well as by handle.
//   WITH INDEXES IS A REFUSAL, NOT A BEST EFFORT. Asking for it when no
//   index container exists for the stem refuses before writing anything,
//   the same line WORKSPACE WRITEBACK draws. Omit it to copy the table and
//   its memo alone.
//   IT DOES NOT JUDGE INDEX KIND. An x64 area accepts CDX and CNX both
//   (AIF-099, owner ruling 2026-08-09); every container found for the stem
//   travels and none is called wrong.
//   COPY TABLE CROSSES RAM AND DISK IN BOTH DIRECTIONS, so a workspace
//   hydrated from a MINIDB (WORKSPACE LOAD <name> MEMO RAM) is a legal
//   FROM and a legal TO. Residence is decided per file by
//   xbase::ramfs::is_virtual on the ABSOLUTE path, and the run prints
//   which side is which. Disk-to-disk still goes through the same
//   copy_file_binary() every other COPY form uses.
//   A RAM DESTINATION IS ERASED BEFORE IT IS REWRITTEN. ramfs::open
//   positions at the start and does not truncate, so overwriting in place
//   would leave the tail of a longer previous file behind. OVERWRITE on a
//   virtual path therefore erases first.
//   THE .cdx.d ENVIRONMENT CANNOT LIVE IN RAM. The registry maps paths to
//   byte buffers and has no directories, so a stem carrying one refuses
//   rather than copying the containers and dropping the environment.
//   LMDB NEVER TRAVELS, by either route. It must mmap a real OS file, it
//   is out of scope for the VFS, and no form of COPY carries it; the
//   destination needs BUILDLMDB.
//   WITH SIDECARS applies only to binary COPY TO.
//   OVERWRITE is required when the destination already exists.
//   KEY DROP accepts a destination that cannot carry the source's primary
//     key. Without it, COPY TO ... AS REFUSES rather than discarding the
//     designation in silence -- which is what a downgrade to VFP, FOX26 or
//     MSDOS does, since those headers have nowhere to record one.
//   NULL (AIF-169 P2): COPY TO ... AS VFP or AS X64 keeps every field's NULL
//     declaration and every NULL cell. AS MSDOS, DBASE or FOX26 has no NULL,
//     so a source holding one REFUSES before anything is written, naming
//     each field and its NULL count; a nullable source holding none copies,
//     with a note that the declaration is dropped.
//   FIELD RULES TRAVEL (AIF-184 P4, 2026-12-08). COPY TO and COPY TO ... AS
//     carry the source table's rule bindings (UNIQUE flag included) into the
//     destination database's catalog under the new table name, copying in any
//     named rule the destination cannot see (ORIGIN names its source), and
//     report it in one line. A copy that would land in no database is REFUSED
//     before anything is written unless WITHOUT RULES is given. A database
//     whose rules are still text files is never written implicitly.
//   REQUIRED (AIF-184 RD-h, 2026-12-23): when the rules travel, COPY TO is
//     refused before anything is written while a live row is blank or NULL in a
//     REQUIRED field; it names the rows and never fills a value in. WITHOUT
//     RULES copies the data alone.
//   Binary COPY TO takes exactly one destination token; a stray token after
//     it REFUSES (corrected 2026-09-23: COPY TO <name> VECTOR without AS X64
//     used to fall through to a silent binary copy).
//
// refuses:
//   VECTOR without AS X64 (any position), stray tokens after the binary
//   destination, unknown flavors, key-carrying source into a keyless target
//   without KEY DROP, a NULL cell into an MSDOS/DBASE/FOX26 target, a copy
//   into no database while the source has field rules, without WITHOUT RULES.
//
// risk:
//   writes_filesystem: yes
//   overwrites_files: OVERWRITE
//   reads_current_table: COPY TO
//   mutates_table_data: no
//
// related:
//   USE
//   EXPORT
//   PACK
//
#include "xbase/table_protect.hpp"
#include "cli/bulk_rows.hpp"
#include "cli/bulk_source.hpp"
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <system_error>
#include <cstdint>
#include <limits>
#include <fstream>
#include <memory>

#include "xbase.hpp"
#include "xbase/code_page.hpp"
#include "xbase_64.hpp"
#include "xbase/dbf_create.hpp"
#include "common/disk_case.hpp"
#include "xbase/table_name_budget.hpp"
#include "xbase/null_carry.hpp"
#include "xbase/rewrite_specs.hpp"
#include "xbase_cli.hpp"
#include "xbase/field_name_policy.hpp"
#include "cli/command_output.hpp"
#include "cli/field_store_validation.hpp"
#include "cli/cmd_copy_memo.hpp"
#include "cli/memo_store_carry.hpp" // the memo store travels with the table
#include "cli/rule_catalog.hpp"       // AIF-184 P4: the rules travel with it too
#include "cli/rule_catalog_write.hpp"
#include "cli/rule_declare.hpp"
#include "xbase/workspace_membership.hpp"
#include "xbase/ramfs.hpp"
#include "cli/cmd_setpath.hpp"
#include "cli/workarea_util.hpp"
#include "textio.hpp"

using namespace xbase;
using Flavor = xbase::dbf_create::Flavor;
using FieldSpec = xbase::dbf_create::FieldSpec;

namespace {

static inline std::string up(std::string s)   { return textio::up(std::move(s)); }
static inline std::string trim(std::string s) { return textio::trim(std::move(s)); }

static bool token_is(const std::string& t, const char* u) { return up(t) == u; }

static inline std::string lower_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    return s;
}

static void usage_copy() {
    ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyUsageText);
}

static bool copy_file_binary(const std::filesystem::path& src,
                             const std::filesystem::path& dst,
                             bool overwrite,
                             std::string* err = nullptr) {
    std::error_code ec;

    if (!std::filesystem::exists(src, ec) || ec) {
        if (err) *err = "Source does not exist: " + src.string();
        return false;
    }

    if (std::filesystem::exists(dst, ec) && !overwrite) {
        if (err) *err = "Destination exists (use OVERWRITE): " + dst.string();
        return false;
    }
    if (std::string why; !xbase::protect::may_overwrite(dst, why)) { if (err) *err = why; return false; }

    if (dst.has_parent_path() && !dst.parent_path().empty()) {
        std::filesystem::create_directories(dst.parent_path(), ec);
        ec.clear();
    }

    const auto opt = overwrite ? std::filesystem::copy_options::overwrite_existing
                               : std::filesystem::copy_options::none;

    if (!std::filesystem::copy_file(src, dst, opt, ec) || ec) {
        if (err) *err = "Copy failed: " + src.string() + " -> " + dst.string();
        return false;
    }

    return true;
}

static std::filesystem::path ensure_dbf_path(const std::filesystem::path& p) {
    // Intentionally stays .dbf for all flavors for now.
    return std::filesystem::path(xbase::dbNameWithExt(p.string()));
}

static bool dst_token_has_explicit_dir(const std::filesystem::path& dstp) {
    return dstp.has_parent_path() &&
           !dstp.parent_path().empty() &&
           dstp.parent_path().string() != ".";
}

static std::filesystem::path resolve_dst_for_copy_to(const DbArea& a, const std::string& dstToken) {
    // Binary COPY behavior: if dstToken includes a directory, honor it;
    // otherwise write next to the open DBF.
    std::filesystem::path dstp(trim(dstToken));
    const std::filesystem::path srcp(a.filename());

    std::filesystem::path leaf = dstp.filename();
    leaf = ensure_dbf_path(leaf);

    // On-disk spelling (disk_case.hpp): COPY TO udef beside UDEF.dbf writes
    // UDEF.dbf, as Windows would, and never a case-only twin. Identity on Windows.
    if (dst_token_has_explicit_dir(dstp)) return dottalk::diskcase::on_disk(dstp.parent_path() / leaf);
    return dottalk::diskcase::on_disk(srcp.parent_path() / leaf);
}

static std::filesystem::path resolve_dst_for_logical_copy_to(const DbArea& a,
                                                             const std::string& dstToken) {
    // Logical COPY AS changes the destination table format only.  It must not
    // silently redirect the destination to an x64/vfp/etc. profile directory.
    // A bare name follows the established COPY behavior and is written beside
    // the currently open source DBF.  An explicit relative or absolute path is
    // honored exactly as the user supplied it.
    std::filesystem::path dstp(trim(dstToken));
    const std::filesystem::path srcp(a.filename());

    std::filesystem::path leaf = dstp.filename();
    leaf = ensure_dbf_path(leaf);

    // On-disk spelling (disk_case.hpp): COPY TO udef beside UDEF.dbf writes
    // UDEF.dbf, as Windows would, and never a case-only twin. Identity on Windows.
    if (dst_token_has_explicit_dir(dstp)) return dottalk::diskcase::on_disk(dstp.parent_path() / leaf);
    return dottalk::diskcase::on_disk(srcp.parent_path() / leaf);
}

static bool exists_file(const std::filesystem::path& p) {
    std::error_code ec;
    return std::filesystem::exists(p, ec) && !ec;
}

// The memo store travels with the table: dottalk::tablefiles::carry_memo_store
// in include/cli/memo_store_carry.hpp (2026-12-08), shared with SORT TO.
using dottalk::tablefiles::carry_memo_store;

static void copy_sidecars(const std::filesystem::path& src_dbf,
                          const std::filesystem::path& dst_dbf,
                          bool overwrite) {
    const auto src_dir  = src_dbf.parent_path();
    const auto dst_dir  = dst_dbf.parent_path();
    const auto src_stem = src_dbf.stem().string();
    const auto dst_stem = dst_dbf.stem().string();

    struct SidecarSpec { const char* suffix; };
    const SidecarSpec specs[] = {
        { ".inx" },
        { ".cnx" },
        // .dtx is NOT here since 2026-12-08: the memo store is part of the
        // table and carry_memo_store() copies it on every COPY TO, with or
        // without WITH SIDECARS.
        { ".dti.json" },
    };

    int found = 0;
    int copied = 0;
    int failed = 0;

    for (const auto& s : specs) {
        const std::filesystem::path src_side = src_dir / (src_stem + s.suffix);
        if (!exists_file(src_side)) continue;
        ++found;

        const std::filesystem::path dst_side = dst_dir / (dst_stem + s.suffix);

        std::string err;
        if (copy_file_binary(src_side, dst_side, overwrite, &err)) {
            ++copied;
        } else {
            ++failed;
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopySidecarFailedText, {{"detail", err}});
        }
    }

    if (found == 0) {
        ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopySidecarsNoneText);
    } else {
        ::cli::cmdout::print_message(
            dottalk::helpdata::MessageId::CopySidecarsFoundText,
            {{"found", std::to_string(found)},
             {"copied", std::to_string(copied)},
             {"failed", failed ? (", failed " + std::to_string(failed)) : std::string()}});
    }
}

static bool same_path(const std::filesystem::path& a,
                      const std::filesystem::path& b) {
    std::error_code ec1, ec2;
    const auto ca = std::filesystem::weakly_canonical(a, ec1);
    const auto cb = std::filesystem::weakly_canonical(b, ec2);

#if defined(_WIN32)
    auto sa = (ec1 ? std::filesystem::absolute(a).string() : ca.string());
    auto sb = (ec2 ? std::filesystem::absolute(b).string() : cb.string());
    std::transform(sa.begin(), sa.end(), sa.begin(),
        [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    std::transform(sb.begin(), sb.end(), sb.begin(),
        [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    return sa == sb;
#else
    return (ec1 ? std::filesystem::absolute(a) : ca) ==
           (ec2 ? std::filesystem::absolute(b) : cb);
#endif
}

static bool parse_flavor_token(const std::string& tok, Flavor& out) {
    const std::string u = up(trim(tok));

    if (u == "MSDOS" || u == "DBASE") {
        out = Flavor::MSDOS;
        return true;
    }
    if (u == "FOX26" || u == "FOXPRO26" || u == "FOXPRO") {
        out = Flavor::FOX26;
        return true;
    }
    if (u == "VFP") {
        out = Flavor::VFP;
        return true;
    }
    if (u == "X64") {
        out = Flavor::X64;
        return true;
    }
    return false;
}

static std::string flavor_name_local(Flavor f) {
    return xbase::dbf_create::flavor_name(f);
}


struct CopyVectorOptions {
    bool vector_requested = false;
};

static bool parse_copy_vector_options(const std::vector<std::string>& tok,
                                      size_t start,
                                      Flavor flavor,
                                      CopyVectorOptions& out,
                                      std::string& err) {
    out = CopyVectorOptions{};

    for (size_t i = start; i < tok.size(); ++i) {
        const std::string u = up(trim(tok[i]));

        if (u == "VECTOR") {
            if (out.vector_requested) {
                err = "COPY TO AS: duplicate VECTOR option.";
                return false;
            }
            out.vector_requested = true;
            continue;
        }

        if (u == "FIELDNAMES" || u == "FIELDNAME" || u == "FIELDS" ||
            u == "TABLENAME" || u == "TABLENAMES" || u == "TABLE") {
            err = "COPY TO AS: explicit vector length parameters are not implemented yet; "
                  "use AS X64 VECTOR to apply the current x64 vector policy.";
            return false;
        }

        err = "COPY TO AS: unexpected option after target flavor: '" + tok[i] + "'.";
        return false;
    }

    if (out.vector_requested && flavor != Flavor::X64) {
        err = "COPY TO AS: VECTOR is valid only with target flavor X64.";
        return false;
    }

    return true;
}

// Field specs for the target live in xbase/rewrite_specs.hpp (moved there
// unchanged 2026-11-29 so SORT TO uses the same rules).
static bool build_field_specs_from_area(const DbArea& src,
                                        Flavor flavor,
                                        std::vector<FieldSpec>& out,
                                        std::vector<std::string>& warnings,
                                        std::string& err) {
    return xbase::rewrite_specs::build_field_specs("COPY TO AS", src, {}, flavor,
                                                   out, warnings, err);
}

static void remove_conversion_artifacts(const std::filesystem::path& dst_dbf) {
    std::error_code ec;
    const auto dir  = dst_dbf.parent_path();
    const auto stem = dst_dbf.stem().string();

    const std::filesystem::path files[] = {
        dst_dbf,
        dir / (stem + ".inx"),
        dir / (stem + ".cnx"),
        dir / (stem + ".cdx"),
        dir / (stem + ".cdx.meta"),
        dir / (stem + ".dtx"),
        dir / (stem + ".dbt"),
        dir / (stem + ".fpt"),
        dir / (stem + ".dti.json"),
        dir / (stem + ".cpg"),
    };

    for (const auto& p : files) {
        std::filesystem::remove(p, ec);
        ec.clear();
    }

    const auto cdx_env = dir / (stem + ".cdx.d");
    std::filesystem::remove_all(cdx_env, ec);
}

static bool logical_copy_to_as(const DbArea& src,
                               const std::filesystem::path& dstp,
                               Flavor flavor,
                               bool overwrite,
                               bool key_drop,
                               const CopyVectorOptions& vector_opts,
                               std::string& err) {
    if (!src.isOpen()) {
        err = "COPY TO AS: no file open.";
        return false;
    }

    if (vector_opts.vector_requested && flavor != Flavor::X64) {
        err = "COPY TO AS: VECTOR is valid only with target flavor X64.";
        return false;
    }

    const std::filesystem::path srcp(src.filename());
    if (srcp.empty()) {
        err = "COPY TO AS: source filename unavailable.";
        return false;
    }

    if (same_path(srcp, dstp)) {
        err = "COPY TO AS: source and destination are the same file.";
        return false;
    }

    std::vector<FieldSpec> specs;
    std::vector<std::string> name_warnings;
    if (!build_field_specs_from_area(src, flavor, specs, name_warnings, err)) {
        return false;
    }

    for (const auto& w : name_warnings) {
        ::cli::cmdout::print_message(
            dottalk::helpdata::MessageId::CopyWarningDetailText, {{"detail", w}});
    }

    // A FoxPro, VFP or dBASE header counts rows in 32 bits. Refused here, before
    // any scan and before the target exists.
    if (flavor != Flavor::X64 &&
        src.recCount64() > static_cast<std::uint64_t>(std::numeric_limits<std::int32_t>::max())) {
        err = "COPY TO AS " + flavor_name_local(flavor) + ": refused -- the table has " +
              std::to_string(src.recCount64()) + " records and a " + flavor_name_local(flavor) +
              " table cannot count more than 2147483647. Nothing was written. Copy AS X64.";
        return false;
    }

    // AIF-169 P2 (owner card 2026-11-29): a NULL that the target cannot store
    // REFUSES the copy, naming field and count, before the target exists --
    // the same rule SQLSEL DML follows. Only the x32 flavors have nowhere to
    // put a NULL; VFP and X64 carry the declaration and the bit.
    if (flavor != Flavor::VFP && flavor != Flavor::X64) {
        DbArea& scan = const_cast<DbArea&>(src); // navigation APIs are non-const
        const auto nulls = xbase::null_carry::count_nulls(scan);
        if (!nulls.empty()) {
            err = "COPY TO AS " + flavor_name_local(flavor) + ": refused -- " +
                  xbase::null_carry::describe(nulls) + ": a " +
                  flavor_name_local(flavor) +
                  " table cannot store NULL. Nothing was written. Copy AS VFP "
                  "or AS X64, or REPLACE the NULLs with a value first.";
            return false;
        }
        bool any_nullable = false;
        for (int i = 1; i <= src.fieldCount(); ++i) {
            if (src.fieldIsNullable(i)) { any_nullable = true; break; }
        }
        if (any_nullable) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyWarningDetailText,
                {{"detail", "COPY TO AS " + flavor_name_local(flavor) +
                            ": the source declares NULL fields but holds no "
                            "NULL; the target cannot declare NULL, so the "
                            "declaration is dropped."}});
        }
    }

    // AIF-070 W0 (owner "yes", 2026-12-04). The row loop below copies a memo
    // cell as its stored SLOT -- an x64 object id, or a VFP/dBASE block
    // pointer -- and never the memo text. Only x64 -> x64 carries the memo
    // store with it; every other pairing used to write an id or pointer that
    // means nothing in the target (measured: COPY TO AS VFP from an x64 table
    // wrote object id "1" into the slot and no text). Until an FPT writer
    // exists, refuse a copy that would drop memo values, before the target
    // exists. A source whose memo fields are all empty still copies.
    if (!(flavor == Flavor::X64 && src.versionByte() == xbase::DBF_VERSION_64)) {
        const bool src_x64 = (src.versionByte() == xbase::DBF_VERSION_64);
        std::vector<int> memo_fields;
        for (int i = 1; i <= src.fieldCount(); ++i) {
            const char t = static_cast<char>(std::toupper(
                static_cast<unsigned char>(src.fields()[static_cast<std::size_t>(i - 1)].type)));
            if (t == 'M' || t == 'G' || t == 'P' || t == 'W') memo_fields.push_back(i);
        }
        if (!memo_fields.empty()) {
            DbArea& scan = const_cast<DbArea&>(src); // navigation APIs are non-const
            const std::uint64_t keep = scan.recno64();
            ::cli::bulk::RowSource rows(scan);
            while (rows.next()) {
                const std::uint64_t rn = rows.recno();
                for (int f1 : memo_fields) {
                    const std::string v = scan.decodeFieldFromBuffer(f1);
                    // An empty slot is "" (x64), zeros (VFP) or blanks (dBASE).
                    const bool has_value = std::any_of(v.begin(), v.end(), [&](char c) {
                        return src_x64 ? (c != ' ') : (c != ' ' && c != '\0');
                    });
                    if (!has_value) continue;
                    err = "COPY TO AS " + flavor_name_local(flavor) + ": refused -- memo field " +
                          src.fields()[static_cast<std::size_t>(f1 - 1)].name +
                          " holds a value at record " + std::to_string(rn) +
                          ", and copying memo text into or out of a FoxPro/VFP/dBASE memo "
                          "file is not built yet; the copy would keep the pointer and lose "
                          "the text. Nothing was written.";
                    rows.finish();
                    if (keep > 0 && scan.gotoRec64(keep)) (void)scan.readCurrent();
                    return false;
                }
            }
        }
    }

    // 2026-12-08: every N/F cell is re-encoded below, so a cell the target
    // field cannot hold REFUSES the copy here, before the target exists. The
    // widths travel unchanged, so only a foreign file's bad cell can trip
    // this; an all-asterisk overflow marker is copied as it is.
    {
        DbArea& scan = const_cast<DbArea&>(src); // navigation APIs are non-const
        std::vector<int> num_fields;
        for (int i = 1; i <= src.fieldCount(); ++i) {
            const char t = static_cast<char>(std::toupper(
                static_cast<unsigned char>(src.fields()[static_cast<std::size_t>(i - 1)].type)));
            if (t == 'N' || t == 'F') num_fields.push_back(i);
        }
        if (!num_fields.empty()) {
            const std::uint64_t keep = scan.recno64();
            ::cli::bulk::RowSource rows(scan);
            while (rows.next()) {
                const std::uint64_t rn = rows.recno();
                for (int f1 : num_fields) {
                    if (xbase::null_carry::source_cell_is_null(scan, f1)) continue;
                    const auto& fd = src.fields()[static_cast<std::size_t>(f1 - 1)];
                    const std::string v = scan.decodeFieldFromBuffer(f1);
                    std::string why;
                    if (dottalk::fieldstore::numeric_cell_copyable(
                            v, static_cast<char>(std::toupper(static_cast<unsigned char>(fd.type))),
                            static_cast<int>(fd.length), static_cast<int>(fd.decimals), why))
                        continue;
                    err = "COPY TO AS " + flavor_name_local(flavor) + ": refused -- record " +
                          std::to_string(rn) + ", field " + textio::trim(fd.name) + ": " + why +
                          ": \"" + v + "\". Nothing was written.";
                    rows.finish();
                    if (keep > 0 && scan.gotoRec64(keep)) (void)scan.readCurrent();
                    return false;
                }
            }
            rows.finish();
            if (keep > 0 && scan.gotoRec64(keep)) (void)scan.readCurrent();
        }
    }

    std::error_code ec;
    if (std::filesystem::exists(dstp, ec) && !overwrite) {
        err = "Destination exists (use OVERWRITE): " + dstp.string();
        return false;
    }
    if (!xbase::protect::may_overwrite(dstp, err)) return false;

    if (dstp.has_parent_path() && !dstp.parent_path().empty()) {
        std::filesystem::create_directories(dstp.parent_path(), ec);
        ec.clear();
    }

    if (overwrite) {
        remove_conversion_artifacts(dstp);
    }

    if (!xbase::dbf_create::create_dbf(dstp.string(), specs, flavor, err)) {
        return false;
    }
    // The rows below keep the source's stored bytes, so the target names the
    // source's code page (DQ-0243).
    if (!xbase::codepage::carry(src.filename(), dstp.string(), err)) {
        err = "COPY TO AS: " + err;
        return false;
    }

    DbArea dst;
    try {
        dst.open(dstp.string());
    } catch (const std::exception& ex) {
        err = "Target created but reopen failed: " + std::string(ex.what());
        return false;
    } catch (...) {
        err = "Target created but reopen failed.";
        return false;
    }

    DbArea& s = const_cast<DbArea&>(src); // source navigation/read APIs are non-const
    const std::uint64_t total = src.recCount64();

    // BULK-WRITE LANE PR 3 (owner rulings B-a..B-g, 2026-12-14 PT). The rows go
    // through the one row writer (cli/bulk_rows.hpp): bulk 4 MiB chunks instead
    // of appendBlank() + writeCurrent() (+ deleteCurrent()) per row, the same
    // bytes either way. The target is brand new, so no index is attached, and
    // memo SLOTS travel as field bytes exactly as before (the store is carried
    // below for x64 -> x64; every other pairing with a memo value was refused
    // above). DOTTALK_BULK=0 takes the per-row path.
    {
        ::cli::bulk::RowSink sink(dst, ::cli::bulk::Options{});
        if (!sink.ok()) {
            err = "COPY TO AS: could not start writing the target";
            return false;
        }
        // The one block reader (cli/bulk_source.hpp), as EXPORT and COUNT use.
        // The source stays RAW on each row: read cells with decodeFieldFromBuffer.
        ::cli::bulk::RowSource rows(s);
        for (std::uint64_t rn = 1; rn <= total; ++rn) {
            if (!rows.next()) {
                (void)sink.finish();
                err = "COPY TO AS: failed reading source record " + std::to_string(rn);
                return false;
            }

            if (!sink.stage()) {
                (void)sink.finish();
                err = "COPY TO AS: appendBlank failed at target record " + std::to_string(rn);
                return false;
            }

            for (int i = 1; i <= s.fieldCount(); ++i) {
                // AIF-169 P2: a NULL cell stays NULL. set(get()) alone wrote it
                // as a blank. The x32 targets were refused above when any cell
                // was NULL, so this branch only runs where the target can hold it.
                if (xbase::null_carry::source_cell_is_null(s, i) &&
                    dst.fieldIsNullable(i)) {
                    if (!sink.set_null(i)) {
                        (void)sink.finish();
                        err = "COPY TO AS: failed setting field " + std::to_string(i) +
                              " NULL at source record " + std::to_string(rn);
                        return false;
                    }
                    continue;
                }
                if (!sink.set(i, s.decodeFieldFromBuffer(i))) {
                    (void)sink.finish();
                    err = "COPY TO AS: failed setting field " + std::to_string(i) +
                          " at source record " + std::to_string(rn);
                    return false;
                }
            }

            // The deleted state travels in the same commit.
            if (!sink.commit(s.isDeleted())) {
                (void)sink.finish();
                err = "COPY TO AS: writeCurrent failed at target record " + std::to_string(rn);
                return false;
            }
        }
        if (!sink.finish()) {
            err = "COPY TO AS: final write failed after " + std::to_string(sink.rows()) + " record(s)";
            return false;
        }
    }

    // R142. THE DESIGNATION TRAVELS LAST, after every row is in place;
    // xbase_cli.hpp carries the argument for why that order is load-bearing.
    //
    // COPY never drops or reorders a column and copies values verbatim, so the
    // scan clears on any destination that can hold a flag at all. What this
    // catches is AS: a downgrade to VFP, FOX26 or MSDOS produces a header with
    // nowhere to record the key, and until now that discarded it in silence.
    const auto kt = xbase::cli::carryPrimaryKey(
        src, dst,
        key_drop ? xbase::cli::KeyTravel::Drop
                 : xbase::cli::KeyTravel::RefuseIfBlocked);

    if (!kt.proceed) {
        err = kt.detail + ". The destination " + dstp.string() +
              " was written and carries no key -- re-run with KEY DROP to "
              "accept that, or choose a target flavor that can hold one.";
        return false;
    }

    // Quiet on success: one line, and only when there was something to say.
    if (!kt.detail.empty()) {
        ::cli::cmdout::print_message(
            dottalk::helpdata::MessageId::CopyDetailText, {{"detail", kt.detail}});
    }

    // x64 -> x64 copied every memo slot verbatim above, so the store goes
    // with it (every other pairing was refused above when a memo held a
    // value). Until 2026-12-08 it did not, and the copy read blank memos.
    if (flavor == Flavor::X64 && src.versionByte() == xbase::DBF_VERSION_64) {
        dst.close();
        if (!carry_memo_store(const_cast<DbArea&>(src), dstp, err)) {
            err = "COPY TO AS: " + err + ". The table " + dstp.string() +
                  " was written; its memo fields would read empty.";
            return false;
        }
    }

    return true;
}

} // namespace

// ---- COPY TABLE <stem> FROM <ws> TO <ws> ------------------------------------
//
// WHY THIS VERB EXISTS. Owner, 2026-10-13: "can i copy ws1:students.dbf
// ws2:students.dbf? in a minidb ... or accross any workspace". The answer was
// no. COPY TO names a file resolved through the CURRENT path slots, so there
// was no way to say "that other workspace's root", and COPY FILE takes two
// hand-built paths the operator has to look up first -- twice, because the
// table and its index do not live in the same place.
//
// SO THIS IS A RESOLVER, NOT A NEW COPY ENGINE. A workspace already knows
// where its tables and indexes live: R131 stamps DBF, INDEXES and LMDB as a
// set. The bytes still move through copy_file_binary() above.
//
// OPEN WORKSPACES ONLY (owner decision, 2026-10-13). Roots come from the LIVE
// stamp. The catalog's DBF_ROOT / IDX_ROOT columns are deliberately NOT used:
// the WORKSPACE contract records that both catalog write sites store the
// SESSION slot rather than the workspace's own stamp, and whether the live
// stamp and the durable columns are one thing or two is explicitly unruled
// (R131 sec 11.8). Resolving through them today could land a table under the
// wrong root, which IS the founding defect R131 exists to close.
//
// TWO ROOTS, NOT ONE, AND THAT IS THE POINT. copy_sidecars() above builds
// every candidate from src_dbf.parent_path(), so it can never carry an index
// that lives under IDXROOT -- and its list has no .cdx, .dbt or .fpt either.
// It is not reused here, and this is not a fix to it; which of its two lists
// is right is a question for the COPY contract and its owner.
//
// IT DOES NOT JUDGE INDEX KIND. An x64 area accepts CDX and CNX both (AIF-099,
// owner ruling 2026-08-09; valid_index_types_for() in cmd_use.cpp is the
// authority, not the flavor sentence in the WORKSPACE help). Every container
// found for the stem travels and none is called wrong. Refusing on extension
// would re-make a mistake that ruling already settled.
//
// GATHER-ALL-BEFORE-WRITING, borrowed from WORKSPACE WRITEBACK. The whole
// manifest is resolved and probed BEFORE the first byte moves, so a shortfall
// refuses having written nothing. A missing index cannot leave a table copied
// without it, which is the half-state this verb exists to avoid.

namespace {

static std::string abs_norm(const std::filesystem::path& p);
static std::string path_key(const std::filesystem::path& p);

struct WsRoots {
    std::uint64_t handle = 0;
    std::string name;            // as the operator sees it, defaulted or not
    std::filesystem::path dbf;
    std::filesystem::path idx;
    bool from_slots = false;     // live global slots, not the membership stamp
    std::string stamp_divergence; // set when the stamp disagreed with the slots
};

// An EMPTY name means the CURRENT workspace -- the default for FROM.
//
// TWO AUTHORITIES, AND WHICH ONE WINS DEPENDS ON WHETHER THE WORKSPACE IS
// CURRENT. R131's model is that SWITCH copies a workspace's stamped roots INTO
// the global path slots, so for the CURRENT workspace the two agree by
// construction -- and the GLOBAL SLOTS are what every other command actually
// resolves a filename through.
//
// They can disagree, and the case that matters is the one this verb was
// extended for. WORKSPACE LOAD <name> MEMO RAM repoints the POSTURE at the RAM
// root and loads through the v3 mechanism, which moves the global DBF and
// INDEXES slots -- but that path does not call workspace_roots_ensure_stamped,
// whose only callers are in SWITCH and NEW. So after a RAM load the global
// slots are the RAM paths while the membership stamp still holds the DISK paths
// it was last switched to.
//
// Resolving the CURRENT workspace through the stamp would therefore copy to
// disk while the operator is working in RAM, find the hydrated table "missing",
// or quietly hit a stale disk copy of it. All three are wrong answers that
// look like clean outcomes, so: CURRENT resolves through the live slots, a
// NAMED non-current workspace resolves through its stamp (the only thing there
// is), and a disagreement is REPORTED rather than silently preferred.
//
// This is not a fix to the missing stamp. That belongs to the LOAD path and is
// a separate change; this only declines to be misled by it.
static bool resolve_ws_roots(const std::string& name, WsRoots& out, std::string& err) {
    const bool implied = name.empty();
    const std::uint64_t cur = xbase::workspace::current_handle();
    const std::uint64_t h = implied ? cur : xbase::workspace::find_by_name_ci(name);
    if (h == 0) {
        err = implied
            ? std::string("there is no current workspace to copy from.")
            : "'" + name + "' is not an open workspace in this session. Open it"
              " (WORKSPACE SWITCH " + name + ") or name directories with COPY FILE.";
        return false;
    }
    out.handle = h;
    out.name = implied ? xbase::workspace::name_of(h) : name;
    if (out.name.empty()) out.name = "handle " + std::to_string(h);

    std::string d, i, l;
    const bool stamped = xbase::workspace::roots_stamped(h) &&
                         xbase::workspace::roots_of(h, d, i, l);

    if (h == cur) {
        const std::filesystem::path sd = dottalk::paths::get_slot(dottalk::paths::Slot::DBF);
        const std::filesystem::path si = dottalk::paths::get_slot(dottalk::paths::Slot::INDEXES);
        if (sd.empty() || si.empty()) {
            err = "'" + out.name + "' is current but the DBF or INDEXES path slot"
                  " is empty. SET PATH them, or DO a profile script.";
            return false;
        }
        out.dbf = sd;
        out.idx = si;
        out.from_slots = true;
        if (stamped) {
            const bool dsame = path_key(std::filesystem::path(d)) == path_key(sd);
            const bool isame = path_key(std::filesystem::path(i)) == path_key(si);
            if (!dsame || !isame) {
                out.stamp_divergence =
                    "'" + out.name + "' is current and its stamped roots DISAGREE"
                    " with the live path slots; the slots win. Stamp: " + d + " | " + i;
            }
        }
        return true;
    }

    // Not current: the stamp is the only authority there is. R131 wants all
    // three or none, so a partial stamp is refused rather than completed
    // piecemeal.
    if (!stamped) {
        err = "'" + out.name + "' is open but its three roots are not all"
              " stamped, and it is not the current workspace, so there are no"
              " live slots to fall back on. WORKSPACE SWITCH " + out.name +
              " stamps them as a set.";
        return false;
    }
    out.dbf = std::filesystem::path(d);
    out.idx = std::filesystem::path(i);
    return true;
}

// A memo belongs to the TABLE and sits beside it under DBFROOT.
// .dtx joined 2026-12-08: the x64 memo store sits beside the table, not
// under IDXROOT, and was listed as an index container until then, so COPY
// TABLE without WITH INDEXES left it behind and the copy read blank memos
// (the trap R151 recorded).
// .cpg is the code page override (DQ-0243): without it the copy reads wrong.
static const char* const kTableCompanions[] = { ".dbt", ".fpt", ".dtx", ".cpg" };

// Index containers sit under IDXROOT. All of them travel; see the AIF-099 note
// above for why none of them is judged.
static const char* const kIndexContainers[] = {
    ".cdx", ".cdx.meta", ".cnx", ".inx"
};

// ---- residence ------------------------------------------------------------
//
// ramfs is a flat registry of absolute paths to byte buffers, and its own
// header is explicit that callers normalize to an absolute path FIRST (the same
// rule DbArea::open follows). Every predicate below goes through abs() for that
// reason; is_virtual on a relative path is a silent wrong answer.
static std::string abs_norm(const std::filesystem::path& p) {
    std::error_code ec;
    auto a = std::filesystem::absolute(p, ec);
    if (ec) a = p;
    return a.lexically_normal().string();
}

// COMPARING TWO PATHS IS NOT THE SAME OPERATION AS HANDING ONE TO RAMFS, and
// conflating them cost this verb its open-destination refusal on the spec's
// first run. abs_norm() is for ramfs: the registry is keyed by normalized
// absolute path and lowercasing a key could stop a lookup matching, so what
// goes to ramfs goes verbatim. path_key() is for ASKING WHETHER TWO PATHS ARE
// THE SAME FILE, and on Windows that question is case-insensitive.
//
// MEASURED 2026-10-13, copy_table_regression CT_T10 red: the destination root
// came from a stamp as ...\data\DBF\SANDBOX\CTDST while the open area
// reported ...\data\dbf\sandbox\CTDST\CTSRC.dbf. Same file, different
// spelling, string-unequal -- so the open-destination check never matched and
// the copy overwrote a table that was open in area 8.
//
// same_path() at the top of this file has done it correctly all along. This is
// not a new technique, it is the one already here, finally reused.
static std::string path_key(const std::filesystem::path& p) {
    std::string k = abs_norm(p);
#if defined(_WIN32)
    std::transform(k.begin(), k.end(), k.begin(),
        [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
#endif
    return k;
}

static bool path_is_virtual(const std::filesystem::path& p) {
    return xbase::ramfs::is_virtual(abs_norm(p));
}

// Residence-aware "is there a file here". fs::is_regular_file answers FALSE for
// every virtual path, so a probe that used it alone would report a hydrated
// table as missing -- and this verb refuses on a missing source, so that would
// read as a clean refusal rather than a wrong answer.
static bool file_exists_any(const std::filesystem::path& p) {
    const std::string a = abs_norm(p);
    if (xbase::ramfs::is_virtual(a)) return xbase::ramfs::exists(a);
    std::error_code ec;
    return std::filesystem::exists(p, ec) && !ec &&
           std::filesystem::is_regular_file(p, ec) && !ec;
}

static bool dir_exists_real(const std::filesystem::path& p) {
    std::error_code ec;
    return std::filesystem::exists(p, ec) && !ec &&
           std::filesystem::is_directory(p, ec) && !ec;
}

// The four combinations. Disk-to-disk is DELEGATED rather than reimplemented,
// so the ordinary case keeps using the exact function COPY TO and COPY FILE
// use and this change cannot alter it.
static bool copy_bytes_any(const std::filesystem::path& src,
                           const std::filesystem::path& dst,
                           bool overwrite,
                           std::string* err) {
    const std::string sa = abs_norm(src);
    const std::string da = abs_norm(dst);
    const bool sv = xbase::ramfs::is_virtual(sa);
    const bool dv = xbase::ramfs::is_virtual(da);

    if (!sv && !dv) return copy_file_binary(src, dst, overwrite, err);

    if (!file_exists_any(src)) {
        if (err) *err = "Source does not exist: " + src.string();
        return false;
    }
    if (file_exists_any(dst) && !overwrite) {
        if (err) *err = "Destination exists (use OVERWRITE): " + dst.string();
        return false;
    }
    if (std::string why; !xbase::protect::may_overwrite(dst, why)) { if (err) *err = why; return false; }

    // ---- reader ----
    std::unique_ptr<std::iostream> rin;
    std::ifstream fin;
    if (sv) {
        rin = xbase::ramfs::open(sa, /*create*/false);
        if (!rin) { if (err) *err = "RAM source could not be opened: " + src.string();
                    return false; }
    } else {
        fin.open(src, std::ios::binary);
        if (!fin.good()) { if (err) *err = "Source could not be opened: " + src.string();
                           return false; }
    }
    std::istream& in = sv ? static_cast<std::istream&>(*rin)
                          : static_cast<std::istream&>(fin);

    // ---- writer ----
    //
    // A VIRTUAL destination is ERASED FIRST. ramfs::open positions at the start
    // and has no truncate, so rewriting a shorter file in place would leave the
    // previous tail attached -- a DBF whose header says N records followed by
    // the bytes of a longer table is not a detectable error, it is a readable
    // wrong answer. erase() then create is the only safe order.
    std::unique_ptr<std::iostream> rout;
    std::ofstream fout;
    if (dv) {
        if (xbase::ramfs::exists(da)) xbase::ramfs::erase(da);
        rout = xbase::ramfs::open(da, /*create*/true);
        if (!rout) { if (err) *err = "RAM destination could not be created: " + dst.string();
                     return false; }
    } else {
        std::error_code ec;
        if (dst.has_parent_path() && !dst.parent_path().empty()) {
            std::filesystem::create_directories(dst.parent_path(), ec);
            ec.clear();
        }
        fout.open(dst, std::ios::binary | std::ios::trunc);
        if (!fout.good()) { if (err) *err = "Destination could not be created: " + dst.string();
                            return false; }
    }
    std::ostream& out = dv ? static_cast<std::ostream&>(*rout)
                           : static_cast<std::ostream&>(fout);

    char buf[1 << 16];
    while (in.read(buf, sizeof(buf)) || in.gcount() > 0) {
        out.write(buf, in.gcount());
        if (!out) { if (err) *err = "Write failed into " + dst.string(); return false; }
    }
    out.flush();
    if (!out) { if (err) *err = "Flush failed into " + dst.string(); return false; }
    return true;
}

static const char* residence_label(const std::filesystem::path& p) {
    return path_is_virtual(p) ? "RAM" : "disk";
}

struct Leg {
    std::filesystem::path src;
    std::filesystem::path dst;
    bool is_dir = false;      // the .cdx.d environment
    bool mandatory = false;   // the table itself
};

} // namespace

static void copy_table_between_workspaces(const DbArea& a,
                                          const std::string& stem_in,
                                          const std::string& from_name,
                                          const std::string& to_name,
                                          bool with_indexes,
                                          bool overwrite) {
    namespace fs = std::filesystem;

    // An omitted stem is the CURRENT AREA's table. dbfBasename() is the name the
    // area was opened under, so the copy carries the name the operator is
    // looking at rather than one re-derived from a path.
    std::string stem = fs::path(trim(stem_in)).stem().string();
    if (stem.empty()) {
        if (!a.isOpen()) {
            std::cout << "COPY TABLE: refusing -- no table name was given and no"
                      << " table is open in the current area. Name one, or USE a"
                      << " table first.\n";
            return;
        }
        stem = fs::path(a.dbfBasename()).stem().string();
        if (stem.empty()) {
            std::cout << "COPY TABLE: refusing -- the open area has no table name"
                      << " to copy. Name one explicitly.\n";
            return;
        }
    }

    WsRoots from{}, to{};
    std::string err;
    if (!resolve_ws_roots(from_name, from, err)) {
        std::cout << "COPY TABLE: refusing -- FROM " << err << "\n";
        return;
    }
    if (!resolve_ws_roots(to_name, to, err)) {
        std::cout << "COPY TABLE: refusing -- TO " << err << "\n";
        return;
    }
    // Same workspace both ends is a no-op dressed as a copy, and with
    // OVERWRITE it would copy a file onto itself. Refuse and say which name
    // resolved where, because with a defaulted FROM the collision is invisible
    // in what the operator typed.
    if (from.handle == to.handle) {
        std::cout << "COPY TABLE: refusing -- FROM and TO are the same workspace ('"
                  << from.name << "'"
                  << (from_name.empty() ? ", defaulted from the current workspace" : "")
                  << "). Nothing was written.\n";
        return;
    }

    // ---- gather ------------------------------------------------------------
    std::vector<Leg> legs;

    const fs::path srcTable = from.dbf / (stem + ".dbf");
    if (!file_exists_any(srcTable)) {
        std::cout << "COPY TABLE: refusing -- '" << stem << ".dbf' is not under "
                  << from.name << "'s DBF root (" << from.dbf.string()
                  << "). Nothing was written.\n";
        return;
    }
    legs.push_back(Leg{srcTable, to.dbf / (stem + ".dbf"), false, true});

    for (const char* ext : kTableCompanions) {
        const fs::path c = from.dbf / (stem + ext);
        if (file_exists_any(c)) legs.push_back(Leg{c, to.dbf / (stem + ext), false, false});
    }

    int indexes_found = 0;
    if (with_indexes) {
        for (const char* ext : kIndexContainers) {
            const fs::path c = from.idx / (stem + ext);
            if (file_exists_any(c)) {
                legs.push_back(Leg{c, to.idx / (stem + ext), false, false});
                ++indexes_found;
            }
        }
        const fs::path env = from.idx / (stem + ".cdx.d");
        if (dir_exists_real(env)) {
            // The registry has no directories, so an environment cannot be
            // created in RAM and cannot be read out of one. Refuse the whole
            // run rather than carry the containers and drop the environment --
            // a CDX whose environment is missing is the kind of half-state this
            // verb exists to prevent.
            if (path_is_virtual(to.idx) || path_is_virtual(from.idx)) {
                std::cout << "COPY TABLE: refusing -- '" << stem << ".cdx.d' is a"
                          << " directory and one side of this copy is RAM-resident."
                          << " The RAM registry holds files, not directories, so the"
                          << " environment cannot travel. Nothing was written."
                          << " WORKSPACE WRITEBACK the RAM side to real disk first.\n";
                return;
            }
            legs.push_back(Leg{env, to.idx / (stem + ".cdx.d"), true, false});
            ++indexes_found;
        }
        // The shortfall refusal. WITH INDEXES was ASKED FOR, so finding none is
        // a failed request and not an empty set -- the same line WRITEBACK
        // draws, and the reason nothing has been written yet at this point.
        if (indexes_found == 0) {
            std::cout << "COPY TABLE: refusing -- WITH INDEXES was asked for and no"
                      << " index container for '" << stem << "' is under "
                      << from.name << "'s INDEXES root (" << from.idx.string()
                      << "). Nothing was written. Drop WITH INDEXES to copy the"
                      << " table alone, or REINDEX at the destination.\n";
            return;
        }
    }

    // ORDER: SAME PATH IS CHECKED BEFORE OPEN-DESTINATION, deliberately.
    // "These two names are one file" is a more fundamental complaint than
    // "that file is open", and a self-copy is usually ALSO open -- so the
    // other order made every same-path case report the open refusal and
    // say nothing about the real problem. Found by writing the regression
    // spec, before it had been run once.
    // SAME PATH IS A SEPARATE REFUSAL FROM SAME WORKSPACE, and the handle check
    // above does not cover it. Two DIFFERENT workspaces can carry the SAME
    // roots -- a WORKSPACE NEW stamps from whatever the slots hold, so two made
    // without a SET PATH between them are distinct handles over one directory.
    // Every leg would then be a file copied onto itself: without OVERWRITE the
    // destination-exists probe below would refuse it for the wrong reason, and
    // WITH OVERWRITE std::filesystem::copy_file on one path is undefined
    // territory this verb has no business entering. Refuse per leg, by path.
    {
        std::vector<std::string> selfcopy;
        for (const auto& L : legs) {
            if (path_key(L.src) == path_key(L.dst)) selfcopy.push_back(L.src.string());
        }
        if (!selfcopy.empty()) {
            std::cout << "COPY TABLE: refusing -- '" << from.name << "' and '"
                      << to.name << "' are different workspaces resolving to the"
                      << " same path, so " << selfcopy.size()
                      << " leg(s) would copy a file onto itself. Nothing was"
                      << " written.\n";
            for (const auto& f : selfcopy) std::cout << "    = " << f << "\n";
            return;
        }
    }

    // NO DESTINATION MAY BE OPEN IN A WORK AREA.
    //
    // THE REVERSE DEFAULT MAKES THIS THE COMMON CASE, NOT A CORNER. Owner,
    // 2026-10-13: "we can also use the reverse default of copy table from ws
    // (to current area)". COPY TABLE FROM <ws> takes the stem from the CURRENT
    // AREA and writes into the CURRENT WORKSPACE -- so by construction its
    // destination is usually the exact file that area has open.
    //
    // Rewriting those bytes underneath a live area is worse than a failure. On
    // disk Windows may refuse the share and the copy fails honestly, but that
    // is the platform's accident and not a rule. On the RAM path there is no
    // share to violate at all: ramfs hands out a shared reference to the
    // RamFile and erase() plus re-create swaps the bytes under a reader that
    // holds a header describing the OLD table. A stale record count and field
    // map over new bytes reads as DATA, not as an error.
    //
    // find_open_areas_by_name_ci() returns every candidate rather than picking
    // one, which is what makes it usable here: the question is "is ANY area on
    // this path", not "which one would resolve".
    //
    // LEADING :: IS REQUIRED, not style. This file carries `using namespace
    // xbase;` at :162, so a bare cli:: is AMBIGUOUS between global ::cli and
    // xbase::cli (xbase_cli.hpp:47) and MSVC refuses it with C2872. Every other
    // reference in this file is already spelled ::cli::cmdout for the same
    // reason; the first draft of this block was not, and the build caught it.
    {
        std::vector<std::string> live;
        for (const auto& L : legs) {
            const std::string da = path_key(L.dst);
            const std::string stem_of = L.dst.stem().string();
            for (xbase::DbArea* ar : ::cli::find_open_areas_by_name_ci(stem_of)) {
                if (!ar || !ar->isOpen()) continue;
                if (path_key(std::filesystem::path(ar->filename())) != da) continue;
                live.push_back("area " + std::to_string(::cli::slot_of_area(ar)) +
                               ": " + L.dst.string());
            }
        }
        if (!live.empty()) {
            std::cout << "COPY TABLE: refusing -- " << live.size()
                      << " destination(s) are OPEN in a work area. Rewriting a"
                      << " file under a live area leaves the engine holding a"
                      << " header that no longer describes it. Nothing was"
                      << " written; close these and re-run.\n";
            for (const auto& l : live) std::cout << "    = " << l << "\n";
            return;
        }
    }

    // ---- probe the destinations BEFORE writing anything --------------------
    if (!overwrite) {
        std::vector<std::string> blocked;
        for (const auto& L : legs) {
            if (file_exists_any(L.dst) || dir_exists_real(L.dst))
                blocked.push_back(L.dst.string());
        }
        if (!blocked.empty()) {
            std::cout << "COPY TABLE: refusing -- " << blocked.size()
                      << " destination(s) exist and OVERWRITE was not given."
                      << " Nothing was written.\n";
            for (const auto& b : blocked) std::cout << "    = " << b << "\n";
            return;
        }
    }

    // ---- write -------------------------------------------------------------
    if (!from.stamp_divergence.empty())
        std::cout << "  NOTE: " << from.stamp_divergence << "\n";
    if (!to.stamp_divergence.empty())
        std::cout << "  NOTE: " << to.stamp_divergence << "\n";

    std::cout << "COPY TABLE: " << stem << "  " << from.name
              << (from.from_slots ? " [slots]" : " [stamp]") << " -> " << to.name
              << (to.from_slots ? " [slots]" : " [stamp]") << "\n";
    std::cout << "  DBF    : " << from.dbf.string() << " [" << residence_label(from.dbf)
              << "]  ->  " << to.dbf.string() << " [" << residence_label(to.dbf) << "]\n";
    if (with_indexes)
        std::cout << "  INDEXES: " << from.idx.string() << " [" << residence_label(from.idx)
                  << "]  ->  " << to.idx.string() << " [" << residence_label(to.idx) << "]\n";

    int copied = 0, failed = 0;
    for (const auto& L : legs) {
        if (L.is_dir) {
            std::error_code ec;
            fs::create_directories(L.dst, ec);
            ec.clear();
            const auto opt = fs::copy_options::recursive |
                             (overwrite ? fs::copy_options::overwrite_existing
                                        : fs::copy_options::none);
            fs::copy(L.src, L.dst, opt, ec);
            if (ec) { ++failed; std::cout << "  ! " << L.src.filename().string()
                                          << " -- " << ec.message() << "\n"; }
            else    { ++copied; std::cout << "    " << L.src.filename().string()
                                          << "  (environment)\n"; }
            continue;
        }
        std::string e;
        if (copy_bytes_any(L.src, L.dst, overwrite, &e)) {
            ++copied;
            std::cout << "    " << L.src.filename().string() << "\n";
        } else {
            ++failed;
            std::cout << "  ! " << L.src.filename().string() << " -- " << e << "\n";
        }
    }

    std::cout << "COPY TABLE: " << copied << " file(s) copied";
    if (failed) std::cout << ", " << failed << " FAILED";
    std::cout << ".\n";

    // A copied index is a copied FILE, not a proven order. The destination has
    // to open it before anyone can claim it works -- SEEK a known key, since an
    // unordered area reports not-found for rows that exist.
    if (with_indexes && !failed)
        std::cout << "  The index travelled as bytes. Prove it at the destination"
                  << " (open the table there and SEEK a known key).\n";

    // Nothing here touches the destination workspace's POSTURE. A copied table
    // is on disk and absent from the .dtschema and the memo until someone saves
    // them, which is exactly the divergence AIPR-20261012-COWORK-213 reports.
    if (!failed)
        std::cout << "  The posture is unchanged: WORKSPACE OPEN the destination"
                  << " and SAVE it if this table should be a member.\n";

    // RAM IS EPHEMERAL BY DESIGN -- ramfs::clear() drops everything at session
    // teardown. A copy INTO RAM that is never written back or saved is gone at
    // QUIT, and saying so here costs one line against an operator losing work
    // they watched succeed.
    if (!failed && path_is_virtual(to.dbf))
        std::cout << "  THE DESTINATION IS RAM-RESIDENT AND RAM DOES NOT SURVIVE"
                  << " THIS SESSION. WORKSPACE WRITEBACK " << to.name
                  << " TO <dir> WITH INDEXES, or WORKSPACE SAVE " << to.name
                  << " MEMO MINIDB, before you quit.\n";
}

void cmd_COPY(DbArea& a, std::istringstream& iss) {
    std::vector<std::string> tok;
    {
        std::string t;
        while (iss >> t) tok.push_back(t);
    }

    if (tok.empty()) { usage_copy(); return; }
    if (token_is(tok[0], "USAGE") || token_is(tok[0], "HELP") || token_is(tok[0], "?")) {
        usage_copy();
        return;
    }

    bool overwrite = false;
    bool with_sidecars = false;
    bool with_indexes = false;
    bool key_drop = false;
    bool without_rules = false;   // AIF-184 P4

    // Strip OVERWRITE, WITH, SIDECARS tokens (flexibly)
    {
        std::vector<std::string> kept;
        kept.reserve(tok.size());

        for (size_t i = 0; i < tok.size(); ++i) {
            const std::string u = up(tok[i]);

            if (u == "OVERWRITE") { overwrite = true; continue; }

            // KEY DROP -- the operator accepting that the primary key does not
            // travel. Bare KEY is left in place so it reaches the usage error
            // rather than being silently swallowed as if it meant something.
            if (u == "KEY" && i + 1 < tok.size() && up(tok[i + 1]) == "DROP") {
                key_drop = true;
                ++i;
                continue;
            }

            // WITHOUT RULES -- AIF-184 P4: the operator accepting that the
            // table's field rules do not travel.
            if (u == "WITHOUT" && i + 1 < tok.size() && up(tok[i + 1]) == "RULES") {
                without_rules = true;
                ++i;
                continue;
            }

            if (u == "WITH") {
                if (i + 1 < tok.size() && up(tok[i + 1]) == "SIDECARS") {
                    with_sidecars = true;
                    ++i;
                    continue;
                }
                // INDEXES is NOT a spelling of SIDECARS. SIDECARS looks beside
                // the table; INDEXES looks under IDXROOT. Only COPY TABLE can
                // honour the second, because only it knows two roots.
                if (i + 1 < tok.size() && up(tok[i + 1]) == "INDEXES") {
                    with_indexes = true;
                    ++i;
                    continue;
                }
                continue;
            }

            if (u == "SIDECARS") { with_sidecars = true; continue; }
            if (u == "INDEXES")  { with_indexes  = true; continue; }

            kept.push_back(tok[i]);
        }

        tok.swap(kept);
    }

    if (tok.empty()) { usage_copy(); return; }

    // COPY TABLE <stem> FROM <ws> TO <ws>
    if (token_is(tok[0], "TABLE")) {
        // Three forms, shortest first. An empty stem or an empty FROM name is
        // the DEFAULT and the handler resolves it; the parser's only job is to
        // say which slot was left out.
        //
        //   TABLE TO <ws>                 -> push:  current area's table out
        //   TABLE FROM <ws>               -> pull:  into the current workspace
        //   TABLE <stem> TO <ws>          -> push a named table
        //   TABLE <stem> FROM <ws>        -> pull a named table
        //   TABLE <stem> FROM <ws> TO <ws>
        //
        // AN EMPTY STRING MEANS "DEFAULTED" and the handler resolves it, so the
        // parser only decides which slot was left out. Omitting BOTH FROM and
        // TO would default both to the current workspace, which the same-path
        // and same-handle refusals would catch -- but refusing it HERE says
        // what is actually wrong instead of reporting a self-copy.
        std::string stem, fromName, toName;
        bool haveFrom = false, haveTo = false;

        if (tok.size() == 3 && token_is(tok[1], "TO")) {
            toName = trim(tok[2]);                       haveTo = true;
        } else if (tok.size() == 3 && token_is(tok[1], "FROM")) {
            fromName = trim(tok[2]);                     haveFrom = true;
        } else if (tok.size() == 4 && token_is(tok[2], "TO")) {
            stem = tok[1]; toName = trim(tok[3]);        haveTo = true;
        } else if (tok.size() == 4 && token_is(tok[2], "FROM")) {
            stem = tok[1]; fromName = trim(tok[3]);      haveFrom = true;
        } else if (tok.size() == 6 && token_is(tok[2], "FROM") && token_is(tok[4], "TO")) {
            stem = tok[1];
            fromName = trim(tok[3]);                     haveFrom = true;
            toName   = trim(tok[5]);                     haveTo   = true;
        } else {
            usage_copy();
            return;
        }

        if (!haveFrom && !haveTo) {
            std::cout << "COPY TABLE: refusing -- neither FROM nor TO was given,"
                      << " so both would default to the current workspace. Name"
                      << " at least one end.\n";
            return;
        }

        copy_table_between_workspaces(a, stem, fromName, toName,
                                      with_indexes, overwrite);
        return;
    }

    // COPY FILE <src> TO <dst>
    // COPY MEMO <field> TO <file> [RAW] -- FoxPro/VFP .fpt memos (AIF-070, G-d)
    // and x64 BLOB (W) bytes (DQ-0084 B1).
    if (token_is(tok[0], "MEMO")) {
        ::cli::copy_memo(a, tok, overwrite);
        return;
    }

    if (token_is(tok[0], "FILE")) {
        if (tok.size() < 4 || !token_is(tok[2], "TO")) { usage_copy(); return; }

        const std::filesystem::path src = trim(tok[1]);
        const std::filesystem::path dst = trim(tok[3]);

        std::string err;
        if (copy_file_binary(src, dst, overwrite, &err)) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopiedFileText, {{"dst", dst.string()}});
        } else {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyFileFailedText, {{"detail", err}});
        }
        return;
    }

    // COPY TO <dbf> [AS <flavor>]
    if (token_is(tok[0], "TO")) {
        if (!a.isOpen()) {
            ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyToNoFileOpenText);
            return;
        }
        if (tok.size() < 2) {
            usage_copy();
            return;
        }

        const std::filesystem::path srcp(a.filename());

        // AIF-184 P4: a copy that would leave its field rules behind -- out of
        // every database -- is refused before anything is written, and so is one
        // that would break a REQUIRED rule it carries.
        auto refused_by_rules = [&](const std::filesystem::path& dst) {
            if (without_rules) return false;
            if (!dottalk::constraints::rules::write::copy_would_drop_rules(
                    dottalk::constraints::rules::table_name_for_area(a),
                    dottalk::constraints::rules::table_dir_for_area(a), dst.parent_path().string())) {
                // The rules travel, so the rows must keep the REQUIRED ones (RD-h).
                dottalk::constraints::rules::declare::CopyCheck check(a, dst.parent_path().string());
                check.whole_file(a);
                const std::string why = check.refusal();
                if (why.empty()) return false;
                ::cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::CopyDetailText,
                    {{"detail", "COPY TO: refused -- " + why +
                                ". Nothing was written. Give them a value first, or add WITHOUT RULES "
                                "to copy the data alone."}});
                return true;
            }
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyDetailText,
                {{"detail", "COPY TO: refusing -- " + dst.string() +
                            " sits in no database, so the table's field rules would not travel. "
                            "Nothing was written. Add WITHOUT RULES to copy the data alone."}});
            return true;
        };

        // Logical conversion branch: COPY TO <name> AS <flavor>
        size_t as_pos = tok.size();
        for (size_t i = 2; i < tok.size(); ++i) {
            if (token_is(tok[i], "AS")) {
                as_pos = i;
                break;
            }
        }

        if (as_pos != tok.size()) {
            if (as_pos != 2) {
                ::cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::CopyAsUnexpectedTokenText, {{"token", tok[2]}});
                ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyAsUseHintText);
                return;
            }
            if (as_pos + 1 >= tok.size()) {
                usage_copy();
                return;
            }

            Flavor flavor = Flavor::MSDOS;
            if (!parse_flavor_token(tok[as_pos + 1], flavor)) {
                ::cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::CopyAsUnknownFlavorText, {{"flavor", tok[as_pos + 1]}});
                return;
            }

            CopyVectorOptions vector_opts;
            std::string option_err;
            if (!parse_copy_vector_options(tok, as_pos + 2, flavor, vector_opts, option_err)) {
                ::cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::CopyDetailText, {{"detail", option_err}});
                return;
            }

            const std::filesystem::path dstp = resolve_dst_for_logical_copy_to(a, tok[1]);
            if (refused_by_rules(dstp)) return;

            if (with_sidecars) {
                ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyAsSidecarsIgnoredText);
            }

            if (vector_opts.vector_requested) {
                ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyAsVectorPolicyText);
            }

            std::string err;
            if (!logical_copy_to_as(a, dstp, flavor, overwrite, key_drop, vector_opts, err)) {
                ::cli::cmdout::print_message(
                    dottalk::helpdata::MessageId::CopyAsFailedText, {{"detail", err}});
                return;
            }

            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopiedTableText,
                {{"dst", dstp.string()},
                 {"flavor", flavor_name_local(flavor)},
                 {"vector", vector_opts.vector_requested ? " VECTOR" : ""}});
            // AIF-184 P4 (R-o): the table's field rules travel into the destination
            // database's catalog, reported in one line.
            {
                std::string st = dstp.stem().string();
                std::transform(st.begin(), st.end(), st.begin(),
                               [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
                dottalk::constraints::rules::write::carry_rules_and_report(
                    "COPY TO", dottalk::constraints::rules::table_name_for_area(a),
                    dottalk::constraints::rules::table_dir_for_area(a), st, dstp.parent_path().string(),
        without_rules);
            }
            return;
        }

        // Existing binary copy behavior.
        //
        // Binary COPY TO takes exactly ONE destination token. A stray token
        // here was silently ignored until 2026-09-23, when
        //   COPY TO <name> VECTOR OVERWRITE     (missing AS X64)
        // fell through to this branch and produced a byte-identical v32 copy
        // the operator believed was a conversion -- measured afterward: the
        // "converted" tables still read DBF version byte 0x03. The usage
        // contract already said "VECTOR is ... valid only with AS X64"; the
        // parser just never enforced it on this path. Refuse loudly instead.
        if (tok.size() > 2) {
            std::string detail =
                "COPY TO: unexpected token after destination: '" + tok[2] + "'.";
            if (up(trim(tok[2])) == "VECTOR") {
                detail += " VECTOR is valid only with AS X64 -- did you mean: "
                          "COPY TO " + tok[1] + " AS X64 VECTOR ?";
            }
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyDetailText, {{"detail", detail}});
            ::cli::cmdout::print_message(dottalk::helpdata::MessageId::CopyAsUseHintText);
            return;
        }

        const std::filesystem::path dstp = resolve_dst_for_copy_to(a, tok[1]);
        if (refused_by_rules(dstp)) return;

        std::string err;
        // A byte copy makes a new table without create_dbf(), so it checks
        // the file-system name budget itself (2026-12-15 PT).
        if (!xbase::name_budget::table_path_fits(dstp.string(), err)) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyToFailedText, {{"detail", err}});
            return;
        }
        if (!copy_file_binary(srcp, dstp, overwrite, &err)) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyToFailedText, {{"detail", err}});
            return;
        }

        // The memo store is part of the table, not an optional sidecar: a
        // copy without it reads blank memos (2026-12-08). If it cannot
        // travel, take the copied DBF back out so nothing half-made remains.
        std::string carried;
        if (!xbase::codepage::carry(a.filename(), dstp.string(), err) ||   // DQ-0243
            !carry_memo_store(a, dstp, err, &carried)) {
            std::error_code rm_ec;
            std::filesystem::remove(dstp, rm_ec);
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyToFailedText,
                {{"detail", err + ". The copied table was removed again."}});
            return;
        }

        ::cli::cmdout::print_message(
            dottalk::helpdata::MessageId::CopiedDbfText, {{"dst", dstp.string()}});
        if (!carried.empty()) {
            ::cli::cmdout::print_message(
                dottalk::helpdata::MessageId::CopyDetailText,
                {{"detail", "COPY TO: memo store copied with the table: " + carried + "."}});
        }

        if (with_sidecars) {
            copy_sidecars(srcp, dstp, overwrite);
        }

        // AIF-184 P4 (R-o): the table's field rules travel into the destination
        // database's catalog, reported in one line.
        {
            std::string st = dstp.stem().string();
            std::transform(st.begin(), st.end(), st.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            dottalk::constraints::rules::write::carry_rules_and_report(
                "COPY TO", dottalk::constraints::rules::table_name_for_area(a),
                dottalk::constraints::rules::table_dir_for_area(a), st, dstp.parent_path().string(),
        without_rules);
        }

        return;
    }

    usage_copy();
}