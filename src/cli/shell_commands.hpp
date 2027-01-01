// @dottalk.file v1
// subsystem: cli
// layer: header
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#pragma once

#include <sstream>
#include <string>

#include "xbase.hpp"  // xbase::DbArea, xbase::XBaseEngine

// Keep the command prototypes in this header so shell_commands.cpp doesn't
// need to redeclare them (avoids drift / duplicate declarations).
using xbase::DbArea;

// -----------------------------------------------------------------------------
// Shell command registration entrypoint
extern "C" void register_shell_commands(xbase::XBaseEngine& eng, bool include_ui_cmds);

// -----------------------------------------------------------------------------
// Command prototypes (external linkage required)
// These are implemented in cmd_*.cpp files and in shell_commands.cpp
// -----------------------------------------------------------------------------
// * ---- TVision Prototypes ------ MAGIC BLOT Turbo Vision*
void cmd_TVISION(DbArea&, std::istringstream&);
void cmd_FOXTUI(DbArea&, std::istringstream&);
void cmd_FOXPRO(DbArea&, std::istringstream&);
void cmd_FOXTALK(DbArea&, std::istringstream&);
void cmd_GENERIC(DbArea&, std::istringstream&);
void cmd_TTESTAPP(DbArea&, std::istringstream&);
void cmd_RECORDVIEW(DbArea&, std::istringstream&);
void cmd_RECORD(DbArea&, std::istringstream&);
void cmd_BROWSETV(DbArea&, std::istringstream&);
void cmd_FOX_PALETTE(DbArea&, std::istringstream&);

void edu_CHRISTMAS(DbArea&, std::istringstream&);
void edu_HANUKKAH(DbArea&, std::istringstream&);
void cmd_HOLIDAYS(DbArea&, std::istringstream&);

void app_GUI(DbArea&, std::istringstream&);


// TABLES
void cmd_VDISK(DbArea&, std::istringstream&);   // AIF-043 in-memory RAM disk
void cmd_USE(DbArea&, std::istringstream&);
void cmd_SELECT(DbArea&, std::istringstream&);
void cmd_CLOSE(DbArea&, std::istringstream&);
void cmd_COPY(DbArea&, std::istringstream&);
void cmd_SORT(DbArea&, std::istringstream&);
void cmd_CREATE(DbArea&, std::istringstream&);
void cmd_AUTODBF(DbArea&, std::istringstream&);
void cmd_ERASE(DbArea&, std::istringstream&);
void cmd_APPEND(DbArea&, std::istringstream&);
void cmd_APPEND_BLANK(DbArea&, std::istringstream&);

void cmd_FIELDMGR(DbArea&, std::istringstream&);	// APPEND FIELDS TO A RECORD

// STORAGE RECLAMATION
void cmd_DELETE(DbArea&, std::istringstream&);
void cmd_RECALL(DbArea&, std::istringstream&);
void cmd_TURBOPACK(DbArea&, std::istringstream&);	// BINARY FAST PACK
void cmd_PACK(DbArea&, std::istringstream&);
void cmd_ZAP(DbArea&, std::istringstream&);		// REMOVE ALL RECORDS (COPIES HEADER ONLY)

// METADATA RUNTIME
void cmd_DISPLAY(DbArea&, std::istringstream&);
void cmd_STATUS(DbArea&, std::istringstream&);
void cmd_STRUCT(DbArea&, std::istringstream&);
void cmd_SCHEMAS(DbArea&, std::istringstream&);
void cmd_WORKSPACE(DbArea&, std::istringstream&);
void cmd_WSREPORT(DbArea&, std::istringstream&);
void cmd_WORKDESK(DbArea&, std::istringstream&);
void cmd_CATALOGCANARY(xbase::DbArea& area, std::istringstream&);

//   METADATA RECORDS
void cmd_FIELDS(DbArea&, std::istringstream&);
void cmd_RULE(DbArea&, std::istringstream&);
void cmd_FKEY(DbArea&, std::istringstream&);


//   METADATA FUNCTIONS
void cmd_EXPORTFUNCTIONS(DbArea&, std::istringstream&);
void cmd_SCX(DbArea&, std::istringstream&);


//   DATA DICTIONAIRY
void cmd_DDL(DbArea&, std::istringstream&);
void cmd_DDICT(DbArea&, std::istringstream&);
void cmd_MANUAL(DbArea&, std::istringstream&);
void cmd_MSGMGR(DbArea&, std::istringstream&);

//   MAINTENANCE
void cmd_BBOX(DbArea&, std::istringstream&);
void cmd_MAINT(DbArea&, std::istringstream&);

//   MANUALS
void cmd_MANSTAR(DbArea&, std::istringstream&);

//   NAVIGATION
void cmd_GO(DbArea&, std::istringstream&);
void cmd_TOP(DbArea&, std::istringstream&);
void cmd_BOTTOM(DbArea&, std::istringstream&);
void cmd_GOTO(DbArea&, std::istringstream&);
void cmd_SKIP(DbArea&, std::istringstream&);
void cmd_GPS(DbArea&, std::istringstream&);
void cmd_RECNO(DbArea&, std::istringstream&);
// and cmd_DELETE()

//   QUERY
void cmd_FIND(DbArea&, std::istringstream&);
void cmd_SEEK(DbArea&, std::istringstream&);
void cmd_LIST(DbArea&, std::istringstream&);
void cmd_SMARTLIST(DbArea&, std::istringstream&);
void cmd_SCAN(DbArea&, std::istringstream&);
void cmd_ENDSCAN(DbArea&, std::istringstream&);
void cmd_COUNT(DbArea&, std::istringstream&);
void cmd_LOCATE(DbArea&, std::istringstream&);
void cmd_CONTINUE(DbArea&, std::istringstream&);

//   REPORTING

//   RELATIONAL BROWSING
void app_SMART_BROWSER(DbArea&, std::istringstream&);
void app_SIMPLE_BROWSER(DbArea&, std::istringstream&);
void cmd_ERSATZ(DbArea&, std::istringstream&);
void cmd_RBROWSE(DbArea&, std::istringstream&);

//   TABLE BROWSING
void cmd_BROWSETUI(DbArea&, std::istringstream&);
void cmd_BROWSE(DbArea&, std::istringstream&);
void cmd_BROWSER(DbArea&, std::istringstream&);
void cmd_DUMP(DbArea&, std::istringstream&);

void browse_bind_invoke(void (*fn)(DbArea&, const std::string&));

//   RUNTIME REPORTS
void cmd_AREA(DbArea&, std::istringstream&);
void cmd_AREA51(DbArea&, std::istringstream&);   // src/cli/cmd_area51.cpp -- diagnostics, not AREA family
void cmd_EVALDIFF(DbArea&, std::istringstream&); // AIF-074 P4.0a evaluator observer
void cmd_WAMREPORT(DbArea&, std::istringstream&);
void cmd_DBAREA(DbArea&, std::istringstream&);
void cmd_DBAREAS(DbArea&, std::istringstream&);

//   CONTROL
void cmd_INIT(DbArea&, std::istringstream&);
void cmd_SHUTDOWN(DbArea&, std::istringstream&);
void cmd_VALIDATE(DbArea&, std::istringstream&);

void cmd_SCAN_BUFFER(DbArea&, std::istringstream&);
void cmd_LOOP_BUFFER(DbArea&, std::istringstream&);


//  SMALL AGG COMMANDS referenced by the registry (implemented elsewhere)
void cmd_AGGS(DbArea&, std::istringstream&);
void cmd_SUM(DbArea&, std::istringstream&);
void cmd_AVG(DbArea&, std::istringstream&);
void cmd_MIN(DbArea&, std::istringstream&);
void cmd_MAX(DbArea&, std::istringstream&);

#if DOTTALK_HAS_XINDEX
void cmd_INDEX(DbArea&, std::istringstream&);
void cmd_REINDEX(DbArea&, std::istringstream&);
void cmd_REBUILD(DbArea&, std::istringstream&);
void cmd_SETINDEX(DbArea&, std::istringstream&);
void cmd_ASCEND(DbArea&, std::istringstream&);
void cmd_DESCEND(DbArea&, std::istringstream&);
void cmd_CNX(DbArea&, std::istringstream&);
void cmd_INDEXBENCH(DbArea&, std::istringstream&);
void cmd_SIX(DbArea&, std::istringstream&);
void cmd_SNX(DbArea&, std::istringstream&);
void cmd_SETCNX(DbArea&, std::istringstream&);				// SETCMD
void cmd_INDEXSEEK(DbArea&, std::istringstream&);
void cmd_SETORDER(DbArea&, std::istringstream&);			// SETCMD
#endif

#if DOTTALK_WITH_INDEX
void cmd_BUILDLMDB(DbArea&, std::istringstream&);			// SETCMD
void cmd_BUILDCOL(DbArea&, std::istringstream&);			// columnar C1b
void cmd_DROPCOL(DbArea&, std::istringstream&);			// columnar C1b
void cmd_MERGECOL(DbArea&, std::istringstream&);			// columnar C3c
void cmd_CDX(DbArea&, std::istringstream&);
void cmd_SETCDX(DbArea&, std::istringstream&);				// SETCMD
void cmd_SETLMDB(DbArea&, std::istringstream&);				// SETCMD
void cmd_LMDB(DbArea&, std::istringstream&);				// EDUCATION & UTILITY
void cmd_LMDB_UTIL(DbArea&, std::istringstream&);
void cmd_LMDB_DUMP(DbArea&, std::istringstream&);
void cmd_LIST_LMDB(DbArea&, std::istringstream&);
#endif

//   DATA MUTATION
void cmd_REPLACE(DbArea&, std::istringstream&);
void cmd_CALC(DbArea&, std::istringstream&);
void cmd_CALCWRITE(DbArea&, std::istringstream&);
void cmd_CONCAT(DbArea&, std::istringstream&);
void cmd_REPLACE_MULTI(DbArea&, std::istringstream&);			// DIRECT TABLE WRITES ONLY

//   RMDBS
void cmd_SET_RELATIONS(DbArea&, std::istringstream&);			// SETCMD
void cmd_RELATIONS_REFRESH(DbArea&, std::istringstream&);
void cmd_RELATIONS_LIST(DbArea&, std::istringstream&);
void cmd_CMDREL(DbArea&, std::istringstream&);
void cmd_REL(DbArea&, std::istringstream&);
void cmd_REFRESH(DbArea&, std::istringstream&);

//   TUPLE SYSTEM
void cmd_TUPLE(DbArea&, std::istringstream&);
void cmd_TUPTALK(DbArea&, std::istringstream&);
void cmd_TUPLEDELTA(DbArea&, std::istringstream&);
void cmd_TUPVALIDATE(DbArea&, std::istringstream&);
void cmd_TUPEXPORT(DbArea&, std::istringstream&);


//   HELP
void cmd_HELP(DbArea&, std::istringstream&);
void cmd_FOXHELP(DbArea&, std::istringstream&);
void cmd_DOTHELP(DbArea&, std::istringstream&);

void cmd_PSHELL(DbArea&, std::istringstream&);
void cmd_CMDHELP(DbArea&, std::istringstream&);
void cmd_CMDHELPCHK(DbArea&, std::istringstream&);
void cmd_CMDARGCHK(DbArea&, std::istringstream&);
void cmd_EXITS(DbArea&, std::istringstream&);
void cmd_FOXSTANDARD(DbArea&, std::istringstream&);

void cmd_MCC(DbArea&, std::istringstream&);


//   HOMEGROWN SQL
void cmd_SQL(DbArea&, std::istringstream&);
void cmd_SQLHELP(DbArea&, std::istringstream&);
void cmd_SQL_SELECT(DbArea&, std::istringstream&);

void cmd_SQL_INSERT(DbArea&, std::istringstream&);
void cmd_SQL_SHOW(DbArea&, std::istringstream&);
void cmd_SQL_UPDATE(DbArea&, std::istringstream&);
void cmd_SQL_ERASE(DbArea&, std::istringstream&);

//  TABLE BUFFERING
//
// SECOND DECLARATION, KNOWINGLY. These four are also declared in
// include/cli/table_buffer.hpp, which is where their contract comments live.
// Two headers declaring one function is the shape this tree keeps paying for --
// the field-write baseline drifted nine times on it, datarun held two spellings
// of "where the exe lives" -- and it cost a build here: GROUPCOMMIT was added to
// table_buffer.hpp alone and shell_commands.cpp, which includes only this
// header, failed with C3861.
//
// NOT UNIFIED HERE. Deciding which header owns the command declarations is a
// real change touching every caller of both, and it is not a line to slip into
// a lane about atomic commit. Recorded so the next person who adds a fifth does
// not rediscover it from a compiler error.
void cmd_TABLE_BUFFER(DbArea&, std::istringstream&);
void cmd_COMMIT(DbArea&, std::istringstream&);
void cmd_ROLLBACK(DbArea&, std::istringstream&);
void cmd_SAVEPOINT(DbArea&, std::istringstream&);
void cmd_GROUPCOMMIT(DbArea&, std::istringstream&);   // AIF-160

// SYSTEM
void cmd_VERSION(DbArea&, std::istringstream&);
void cmd_SECURITY(DbArea&, std::istringstream&);
void cmd_ERROR_CLEAR(DbArea&, std::istringstream&);
void cmd_ERROR_STATUS(DbArea&, std::istringstream&);
void cmd_ERROR_TEST(DbArea&, std::istringstream&);
void cmd_STOP_ON_ERROR(DbArea&, std::istringstream&);
void cmd_BELL(DbArea&, std::istringstream&);
void cmd_CLEAR(DbArea&, std::istringstream&);
void cmd_PRN(DbArea&, std::istringstream&);
void cmd_ECHO(DbArea&, std::istringstream&);
void cmd_ZIP(DbArea&, std::istringstream&);
void cmd_DIR(DbArea&, std::istringstream&);
void cmd_BANG(DbArea&, std::istringstream&);
void cmd_TEST(DbArea&, std::istringstream&);
void cmd_EXAMPLE(DbArea&, std::istringstream&);
void cmd_DEFCMD(DbArea&, std::istringstream&);
void cmd_UNDEFCMD(DbArea&, std::istringstream&);
void cmd_DEFFN(DbArea&, std::istringstream&);
void cmd_UNDEFFN(DbArea&, std::istringstream&);
void cmd_BUILDVECTORS(DbArea&, std::istringstream&);
void cmd_USER(DbArea&, std::istringstream&);
void cmd_BBS(DbArea&, std::istringstream&);   // AI-BBS board + agent server (M1/M4)
void cmd_TALK(DbArea&, std::istringstream&);  // AIF-192 house AI talk mode (local model, multi-turn)
void cmd_CONCH(DbArea&, std::istringstream&); // AIF-195 C2 conch lease client (BBS daemon)
void cmd_NET(DbArea&, std::istringstream&);   // NET EGRESS permissioned toggle (M2)

// MSSQL, PostgreSQL et al
void cmd_IMPORTSQL(DbArea&, std::istringstream&);
void cmd_EXPORTSQL(DbArea&, std::istringstream&);
void cmd_EXPORT(DbArea&, std::istringstream&);
void cmd_IMPORT(DbArea&, std::istringstream&);

void cmd_SFTP(DbArea&, std::istringstream&);
void cmd_SMTP(DbArea&, std::istringstream&);
void cmd_MOODLE(DbArea&, std::istringstream&);   // AIF-197: Moodle Web Services, read-only
void cmd_M365(DbArea&, std::istringstream&);     // AIF-199: Microsoft Graph (M365), sign-in + ME
void cmd_GOOGLE(DbArea&, std::istringstream&);   // AIF-223: Google sign-in and a calendar of our own
void cmd_ODBC(DbArea&, std::istringstream&);     // AIF-205 C0: read other databases over ODBC, read-only
void cmd_CANVAS(DbArea&, std::istringstream&);   // AIF-198: Canvas LMS REST, read-only (C1: local verbs)

// DEVELOPMENT
void cmd_SHOWINI(DbArea&, std::istringstream&);
void cmd_TABLEMETA(DbArea&, std::istringstream&);
void cmd_ABOUT(DbArea&, std::istringstream&);
void cmd_BETA(DbArea&, std::istringstream&);
void cmd_MEMO(DbArea&, std::istringstream&);
void cmd_HIER(DbArea&, std::istringstream&);                 // Hierarchical B+Tree Optimizer


// CURSOR FILTERS
void cmd_FIRST(DbArea&, std::istringstream&);
void cmd_NEXT(DbArea&, std::istringstream&);
void cmd_PRIOR(DbArea&, std::istringstream&);
void cmd_LAST(DbArea&, std::istringstream&);

// EDUCATION FEATURES
//    SYSTEM
void cmd_PROJECTS(DbArea&, std::istringstream&);
void cmd_CODASYL(DbArea&, std::istringstream&);              // Emulate Sets and Rings
void cmd_DRAWIO(DbArea&, std::istringstream&);               // Diagrams, Charts
void cmd_LOCK(DbArea&, std::istringstream&);
void cmd_UNLOCK(DbArea&, std::istringstream&);
//    EDUCATION ONLY
void edu_IDX(DbArea&, std::istringstream&);
void edu_BOOLEAN(DbArea&, std::istringstream&);
void edu_FORMULA(DbArea&, std::istringstream&);
void edu_EVALUATE(DbArea&, std::istringstream&);
void edu_NORMALIZE(DbArea&, std::istringstream&);

void edu_TEXT(DbArea&, std::istringstream&);
void cmd_TEXT(DbArea&, std::istringstream&);
void edu_EDIT(DbArea&, std::istringstream&);
void cmd_EDIT(DbArea&, std::istringstream&);

void edu_ERP(DbArea&, std::istringstream&);

// CASE STUDIES
void edu_CASESTUDY(DbArea&, std::istringstream&);


// MISCELLANEOUS
void cmd_EXAMPLE(DbArea&, std::istringstream&);              // Structure of a self-registering Command
void cmd_IMAGE_DISPLAY(DbArea&, std::istringstream&);        // Launch, Display, Store Images
void cmd_WEB(DbArea&, std::istringstream&);		     // Launch, Display, Store URL,SSH,FTP,SFTP
void edu_ASCII_TABLE(DbArea&, std::istringstream&);

// RETRO
void cmd_RETRO(DbArea&, std::istringstream&);                // Retro Splash Screens
void cmd_COLOR(DbArea&, std::istringstream&);
void cmd_VT200(DbArea&, std::istringstream&);

// APPLICATIONS
void edu_COBOL(DbArea&, std::istringstream&);
void cmd_COBOL(DbArea&, std::istringstream&);
void edu_BIBLETALK(DbArea&, std::istringstream&);
void edu_ERP(DbArea&, std::istringstream&);


// DOTSCRIPT
void cmd_DOTSCRIPT(DbArea&, std::istringstream&);
bool dotscript_active();   // OI-050: a DOTSCRIPT is running on this thread
void cmd_REGRESSION(DbArea&, std::istringstream&);
void cmd_LOOP(DbArea&, std::istringstream&);
void cmd_ENDLOOP(DbArea&, std::istringstream&);
void cmd_WHILE(DbArea&, std::istringstream&);
void cmd_ENDWHILE(DbArea&, std::istringstream&);
void cmd_UNTIL(DbArea&, std::istringstream&);
void cmd_ENDUNTIL(DbArea&, std::istringstream&);
void cmd_WHERE(DbArea&, std::istringstream&);
void cmd_WHERECACHE(std::istringstream&);
void cmd_IF(DbArea&, std::istringstream&);
void cmd_ELSE(DbArea&, std::istringstream&);
void cmd_ENDIF(DbArea&, std::istringstream&);
void cmd_WHILE_BUFFER(xbase::DbArea&, std::istringstream&);
void cmd_UNTIL_BUFFER(xbase::DbArea&, std::istringstream&);
void cmd_VAR(DbArea&, std::istringstream&);
void cmd_FUNCTION(DbArea&, std::istringstream&);
void cmd_ENDFUNC(DbArea&, std::istringstream&);
void cmd_LOCAL(DbArea&, std::istringstream&);
void cmd_RETURN(DbArea&, std::istringstream&);
void cmd_QUIT(DbArea&, std::istringstream&);
void cmd_EXIT(DbArea&, std::istringstream&);

// SET COMMANDS AND ENVIRONMENT
void cmd_SET(DbArea&, std::istringstream&);
void cmd_SET_UNIQUE(DbArea&, std::istringstream&);
void cmd_SETFILTER(DbArea&, std::istringstream&);
void cmd_SETPATH(DbArea&, std::istringstream&);
void cmd_PWD(DbArea&, std::istringstream&);
void cmd_CODEPAGE(DbArea&, std::istringstream&);  // DQ-0243
void cmd_DESCRIBE(DbArea&, std::istringstream&);
void cmd_VIEW(DbArea&, std::istringstream&);
void cmd_WORKBENCH(DbArea&, std::istringstream&);
void cmd_AGENT(DbArea&, std::istringstream&);     // AIF-204 agent objects
void cmd_SETCASE(DbArea&, std::istringstream&);
void cmd_SETNEAR(DbArea&, std::istringstream&);

// SQLITE
void cmd_SQLITE(DbArea&, std::istringstream&);
void cmd_DUCKDB(DbArea&, std::istringstream&);   // optional DuckDB library, loaded at run time
void cmd_SQLVER(DbArea&, std::istringstream&);

// RESERVED



void cmd_MAINT(xbase::DbArea&, std::istringstream&);
