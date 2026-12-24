// @dottalk.file v1
// subsystem: tv
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

// ---- TVision uses ----
#define Uses_TRect
#define Uses_TMenuBar
#define Uses_TMenu
#define Uses_TSubMenu
#define Uses_TMenuItem
#define Uses_TKeys

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include "tv/foxtalk_menu.hpp"
#include "tv/foxtalk_menu_bar.hpp"
#include "tv/foxtalk_ids.hpp"
#include "tv/foxtalk_pro_menu_ids.hpp"
#include "tv/foxtalk_util.hpp"
#include "cli/command_registry.hpp"

namespace foxtalk {

namespace {

// Unlink and free the item that sends `command`, at any depth.
bool removeMenuCommand(TMenu* menu, ushort command)
{
    if (!menu)
        return false;
    for (TMenuItem** link = &menu->items; *link; link = &(*link)->next) {
        TMenuItem* const item = *link;
        if (!item->name)
            continue;                       // separator
        if (item->command == 0) {           // submenu
            if (removeMenuCommand(item->subMenu, command))
                return true;
            continue;
        }
        if (item->command == command) {
            *link = item->next;
            if (menu->deflt == item)
                menu->deflt = menu->items;
            item->next = nullptr;
            delete item;
            return true;
        }
    }
    return false;
}

} // namespace

TMenuBar* buildMenuBar(TRect bounds)
{
    bounds.b.y = S(bounds.a.y + 1);

    TMenu* root = new TMenu(
        *new TSubMenu("~S~ys", kbAltS)
            + *new TMenuItem("~A~bout DotTalk++ / ArcticTalk...", cmFtSysAbout, kbNoKey, hcNoContext, "ABOUT")
            + *new TMenuItem("~V~ersion / Build Info", cmFtSysVersion, kbNoKey, hcNoContext, "VERSION")
            + *new TMenuItem("Runtime ~S~tatus", cmFtSysStatus, kbNoKey, hcNoContext, "STATUS")
            + *new TMenuItem("~P~aths / Environment", cmFtSysPaths, kbNoKey, hcNoContext, "SET PATH")
            + (TMenuItem&) (*new TSubMenu("Environment / ~T~ests", kbNoKey)
                + *new TMenuItem("Load x~6~4 Environment (x64.dts)", cmFtSysDotScriptX64, kbNoKey, hcNoContext, "DO x64")
                + *new TMenuItem("Load ~x~32 Environment (x32.dts)", cmFtSysDotScriptX32, kbNoKey, hcNoContext, "DO x32")
                + newLine()
                + *new TMenuItem("~L~ist Regression Tests", cmFtTestRegressionList, kbNoKey, hcNoContext, "REGRESSION LIST")
                + *new TMenuItem("~R~un Regression Test...", cmFtTestRegressionRun, kbNoKey, hcNoContext, "REGRESSION RUN")
                + *new TMenuItem("Run ~C~urated Regression Suite...", cmFtTestRegressionAll, kbNoKey, hcNoContext, "REGRESSION CURATED SUITE")
                + newLine()
                + *new TMenuItem("Run ~i~nit.ini", cmFtSysDotScriptInit, kbNoKey, hcNoContext, "INIT")
                + *new TMenuItem("Run s~h~utdown.ini", cmFtSysDotScriptShutdown, kbNoKey, hcNoContext, "SHUTDOWN")
                + *new TMenuItem("Show ~d~ottalkpp.ini", cmFtSysShowDottalkIni, kbNoKey, hcNoContext, "SHOWINI PATH")
                + newLine()
                + *new TMenuItem("Edit d~o~ttalkpp.ini", cmFtSysEditDottalkIni, kbNoKey, hcNoContext, "TED dottalkpp.ini")
                + *new TMenuItem("Edit i~n~it.ini", cmFtSysEditInitIni, kbNoKey, hcNoContext, "TED init.ini")
                + *new TMenuItem("Edit sh~u~tdown.ini", cmFtSysEditShutdownIni, kbNoKey, hcNoContext, "TED shutdown.ini")
                + *new TMenuItem("Edit Dot~S~cript...", cmFtSysEditDotScript, kbNoKey, hcNoContext, "TED")
                + *new TMenuItem("New Scra~t~ch Text", cmFtSysEditScratch, kbNoKey, hcNoContext, "TED"))
            + newLine()
            + *new TMenuItem("Color ~D~efault", cmFtSysColorDefault, kbNoKey, hcNoContext, "COLOR DEFAULT")
            + *new TMenuItem("Color ~G~reen", cmFtSysColorGreen, kbNoKey, hcNoContext, "COLOR GREEN")
            + *new TMenuItem("Color A~m~ber", cmFtSysColorAmber, kbNoKey, hcNoContext, "COLOR AMBER")
            + newLine()
            + *new TMenuItem("S~h~ell Escape...", cmFtSysShell, kbNoKey, hcNoContext, "!")
            + *new TMenuItem("E~x~it ArcticTalk", cmTalkExit, kbAltX, hcNoContext, "Alt-X")

      + *new TSubMenu("~F~ile", kbAltF)
            + *new TMenuItem("~O~pen Table...", cmFtFileUse, kbNoKey, hcNoContext, "USE")
            + *new TMenuItem("~C~lose Current Table", cmFtFileClose, kbNoKey, hcNoContext, "CLOSE")
            + *new TMenuItem("Close ~A~ll Tables", cmFtFileCloseAll, kbNoKey, hcNoContext, "WORKSPACE CLOSE")
            + *new TMenuItem("~S~elect Work Area...", cmFtFileSelect, kbNoKey, hcNoContext, "SELECT")
            + *new TMenuItem("~D~irectory...", cmFtFileDir, kbNoKey, hcNoContext, "DIR")
            + newLine()
            + *new TMenuItem("~I~mport CSV...", cmFtFileImport, kbNoKey, hcNoContext, "IMPORT")
            + *new TMenuItem("~E~xport CSV...", cmFtFileExport, kbNoKey, hcNoContext, "EXPORT")
            + *new TMenuItem("Ru~n~ DotScript...", cmFtFileDotScript, kbNoKey, hcNoContext, "DOTSCRIPT")
            + *new TMenuItem("Edit ~T~ext / DotScript...", cmFtSysEditDotScript, kbNoKey, hcNoContext, "TED")
            + newLine()
            + *new TMenuItem("Save ~L~ayout", cmWinSave, kbNoKey, hcNoContext, "WIN SAVE")
            + *new TMenuItem("~R~estore Layout", cmWinRestore, kbNoKey, hcNoContext, "WIN RESTORE")
            + *new TMenuItem("De~f~ault Window Layout", cmWinDefaults, kbNoKey, hcNoContext, "WIN DEFAULTS")

      + *new TSubMenu("Wor~k~", kbAltK)
            + *new TMenuItem("Workspace ~S~ummary", cmFtWorkSummary, kbNoKey, hcNoContext, "WORKSPACE")
            + *new TMenuItem("Open ~D~BF Workspace", cmFtWorkOpenDbf, kbNoKey, hcNoContext, "WORKSPACE OPEN DBF")
            + *new TMenuItem("Open Workspace From ~F~older...", cmFtWorkOpenDir, kbNoKey, hcNoContext, "WORKSPACE OPEN")
            + *new TMenuItem("Sa~v~e Workspace...", cmFtWorkSave, kbNoKey, hcNoContext, "WORKSPACE SAVE")
            + *new TMenuItem("~L~oad Workspace...", cmFtWorkLoad, kbNoKey, hcNoContext, "WORKSPACE LOAD")
            + *new TMenuItem("~C~lose Workspace", cmFtWorkClose, kbNoKey, hcNoContext, "WORKSPACE CLOSE")
            + newLine()
            + *new TMenuItem("Current ~A~rea", cmFtWorkArea, kbNoKey, hcNoContext, "AREA")
            + *new TMenuItem("Current D~b~Area Diagnostics", cmFtWorkDbarea, kbNoKey, hcNoContext, "DBAREA")
            + *new TMenuItem("All DbAr~e~as", cmFtWorkDbareas, kbNoKey, hcNoContext, "DBAREAS")
            + *new TMenuItem("Workspace ~R~eport", cmFtWorkReport, kbNoKey, hcNoContext, "WSREPORT")
            + *new TMenuItem("Refres~h~ Workspace View", cmFtWorkRefresh, kbNoKey, hcNoContext, "REFRESH")

      + *new TSubMenu("~E~rz", kbAltE)
            + *new TMenuItem("Restore ~M~CC Demo", cmFtErsatzMcc, kbNoKey, hcNoContext, "ERSATZ MCC")
            + *new TMenuItem("Restore ~E~rsatz...", cmFtErsatzPrompt, kbNoKey, hcNoContext, "ERSATZ")
            + newLine()
            + *new TMenuItem("Show ~B~rowser", cmFtErsatzShow, kbNoKey, hcNoContext, "ERSATZ")
            + *new TMenuItem("~N~ext Root Record", cmFtErsatzNext, kbNoKey, hcNoContext, "ERSATZ NEXT")
            + *new TMenuItem("~P~revious Root Record", cmFtErsatzPrev, kbNoKey, hcNoContext, "ERSATZ PREV")
            + newLine()
            + *new TMenuItem("Show ~W~orkspace", cmFtErsatzWorkspace, kbNoKey, hcNoContext, "WORKSPACE")
            + *new TMenuItem("Show ~R~elations", cmFtErsatzRelAll, kbNoKey, hcNoContext, "ERSATZ TREE")

      + *new TSubMenu("~T~able", kbAltT)
            + *new TMenuItem("~S~tructure", cmFtTableStruct, kbNoKey, hcNoContext, "STRUCT")
            + *new TMenuItem("~F~ields", cmFtTableFields, kbNoKey, hcNoContext, "FIELDS")
            + *new TMenuItem("T~a~ble Status", cmFtTableStatus, kbNoKey, hcNoContext, "STATUS")
            + *new TMenuItem("~M~etadata", cmFtTableMeta, kbNoKey, hcNoContext, "TABLEMETA")
            + *new TMenuItem("~V~alidate", cmFtTableValidate, kbNoKey, hcNoContext, "VALIDATE")
            + *new TMenuItem("Schema / ~D~DL", cmFtTableDDL, kbNoKey, hcNoContext, "DDL")
            + *new TMenuItem("Show ~I~nternal State", cmFtTableShow, kbNoKey, hcNoContext, "SHOW")
            + newLine()
            + *new TMenuItem("Buffering ~O~n", cmFtTableBufferOn, kbNoKey, hcNoContext, "TABLE ON")
            + *new TMenuItem("Bufferin~g~ Off", cmFtTableBufferOff, kbNoKey, hcNoContext, "TABLE OFF")
            + *new TMenuItem("Show Stal~e~ Fields", cmFtTableStale, kbNoKey, hcNoContext, "TABLE")
            + *new TMenuItem("Appl~y~ / Fresh", cmFtTableFresh, kbNoKey, hcNoContext, "TABLE FRESH")
            + newLine()
            + *new TMenuItem("~C~ommit Changes", cmFtTableCommit, kbNoKey, hcNoContext, "COMMIT")
            + *new TMenuItem("~R~ollback Changes...", cmFtTableRollback, kbNoKey, hcNoContext, "ROLLBACK")

      + *new TSubMenu("Recor~d~", kbAltD)
            + *new TMenuItem("~R~ecord View", cmFtRecView, kbF3, hcNoContext, "F3")
            + *new TMenuItem("Di~s~play Current", cmFtRecDisplay, kbNoKey, hcNoContext, "DISPLAY")
            + newLine()
            + *new TMenuItem("~G~o To Record...", cmFtRecGoto, kbNoKey, hcNoContext, "GOTO")
            + *new TMenuItem("~T~op", cmFtRecTop, kbNoKey, hcNoContext, "TOP")
            + *new TMenuItem("~B~ottom", cmFtRecBottom, kbNoKey, hcNoContext, "BOTTOM")
            + *new TMenuItem("Skip ~F~orward", cmFtRecSkipForward, kbNoKey, hcNoContext, "SKIP 1")
            + *new TMenuItem("Skip Bac~k~", cmFtRecSkipBack, kbNoKey, hcNoContext, "SKIP -1")
            + newLine()
            + *new TMenuItem("~A~ppend", cmFtRecAppend, kbNoKey, hcNoContext, "APPEND")
            + *new TMenuItem("Append Bla~n~k", cmFtRecAppendBlank, kbNoKey, hcNoContext, "APPEND_BLANK")
            + *new TMenuItem("~E~dit Current Record", cmFtRecEdit, kbNoKey, hcNoContext, "RECORD")
            + *new TMenuItem("Replace F~i~eld...", cmFtRecReplace, kbNoKey, hcNoContext, "REPLACE")
            + *new TMenuItem("~D~elete", cmFtRecDelete, kbNoKey, hcNoContext, "DELETE")
            + *new TMenuItem("Re~c~all", cmFtRecRecall, kbNoKey, hcNoContext, "RECALL")
            + *new TMenuItem("~P~ack...", cmFtRecPack, kbNoKey, hcNoContext, "PACK")
            + *new TMenuItem("~Z~ap All Records...", cmFtRecZapSafe, kbNoKey, hcNoContext, "ZAP")
            + newLine()
            + *new TMenuItem("~L~ock Record", cmFtRecLock, kbNoKey, hcNoContext, "LOCK")
            + *new TMenuItem("~U~nlock", cmFtRecUnlock, kbNoKey, hcNoContext, "UNLOCK")

      + *new TSubMenu("~I~ndex", kbAltI)
            + *new TMenuItem("Set ~I~ndex Container...", cmFtIdxSetIndex, kbNoKey, hcNoContext, "SET INDEX TO")
            + *new TMenuItem("Set ~O~rder / Tag...", cmFtIdxSetOrder, kbNoKey, hcNoContext, "SET ORDER TO")
            + *new TMenuItem("~P~hysical Order", cmFtIdxPhysical, kbNoKey, hcNoContext, "SET ORDER TO 0")
            + newLine()
            + *new TMenuItem("~S~eek Key...", cmFtIdxSeek, kbNoKey, hcNoContext, "SEEK")
            + *new TMenuItem("~F~ind Key...", cmFtIdxFind, kbNoKey, hcNoContext, "FIND")
            + *new TMenuItem("I~n~dexSeek...", cmFtIdxIndexSeek, kbNoKey, hcNoContext, "INDEXSEEK")
            + newLine()
            + *new TMenuItem("~A~scending", cmFtIdxAscend, kbNoKey, hcNoContext, "ASCEND")
            + *new TMenuItem("~D~escending", cmFtIdxDescend, kbNoKey, hcNoContext, "DESCEND")
            + *new TMenuItem("~R~eindex", cmFtIdxReindex, kbNoKey, hcNoContext, "REINDEX")
            + *new TMenuItem("~B~uild LMDB-CDX", cmFtIdxBuildLmdb, kbNoKey, hcNoContext, "BUILDLMDB")
            + newLine()
            + *new TMenuItem("~C~NX Container", cmFtIdxCnx, kbNoKey, hcNoContext, "CNX")
            + *new TMenuItem("CD~X~ Diagnostics", cmFtIdxCdx, kbNoKey, hcNoContext, "CDX")
            + *new TMenuItem("~L~MDB Diagnostics", cmFtIdxLmdb, kbNoKey, hcNoContext, "LMDB")

      + *new TSubMenu("~L~ists", kbAltL)
            + *new TMenuItem("~L~ist Records", cmFtListList, kbNoKey, hcNoContext, "LIST")
            + *new TMenuItem("List First ~1~0", cmFtListList10, kbNoKey, hcNoContext, "LIST 10")
            + *new TMenuItem("~S~martList", cmFtListSmart, kbNoKey, hcNoContext, "SMARTLIST")
            + *new TMenuItem("SmartList F~O~R...", cmFtListSmartFilter, kbNoKey, hcNoContext, "SMARTLIST FOR")
            + *new TMenuItem("~D~isplay Current", cmFtListDisplay, kbNoKey, hcNoContext, "DISPLAY")
            + newLine()
            + *new TMenuItem("~C~ount", cmFtListCount, kbNoKey, hcNoContext, "COUNT")
            + *new TMenuItem("S~u~m", cmFtListSum, kbNoKey, hcNoContext, "SUM")
            + *new TMenuItem("~A~verage", cmFtListAverage, kbNoKey, hcNoContext, "AVERAGE")
            + newLine()
            + *new TMenuItem("~W~HERE / SQL-like Filter...", cmFtListWhere, kbNoKey, hcNoContext, "WHERE")
            + *new TMenuItem("Set ~F~ilter...", cmFtListSetFilter, kbNoKey, hcNoContext, "SETFILTER TO")
            + *new TMenuItem("Cl~e~ar Filter", cmFtListClearFilter, kbNoKey, hcNoContext, "SETFILTER TO")
            + newLine()
            + *new TMenuItem("~P~redicate Help", cmFtListPredHelp, kbNoKey, hcNoContext, "PREDHELP")

      + *new TSubMenu("~B~rowse", kbAltB)
            + *new TMenuItem("~B~rowse Current Table", cmFtBrowseCurrent, kbNoKey, hcNoContext, "BROWSETV")
            + *new TMenuItem("Browse ~A~ll Records", cmFtBrowseTv, kbNoKey, hcNoContext, "BROWSETV ALL")
            + *new TMenuItem("~R~ecord View", cmFtBrowseRecord, kbNoKey, hcNoContext, "RECORDVIEW")
            + newLine()
            + *new TMenuItem("Related ~C~hildren", cmFtBrowseChildren, kbNoKey, hcNoContext, "ERSATZ")

      + *new TSubMenu("~R~el", kbAltR)
            + *new TMenuItem("~A~dd Relation...", cmFtRelAdd, kbNoKey, hcNoContext, "REL ADD")
            + *new TMenuItem("~C~lear Relations Of...", cmFtRelClear, kbNoKey, hcNoContext, "REL CLEAR")
            + *new TMenuItem("Clear All Rela~t~ions", cmFtRelOffAll, kbNoKey, hcNoContext, "REL CLEAR ALL")
            + newLine()
            + *new TMenuItem("Relation ~L~ist", cmFtRelList, kbNoKey, hcNoContext, "REL LIST")
            + *new TMenuItem("Relation L~i~st All", cmFtRelListAll, kbNoKey, hcNoContext, "REL LIST ALL")
            + *new TMenuItem("Relation Re~f~resh", cmFtRelRefresh, kbNoKey, hcNoContext, "REL REFRESH")
            + newLine()
            + *new TMenuItem("~S~ave Relations...", cmFtRelSave, kbNoKey, hcNoContext, "REL SAVE")
            + *new TMenuItem("L~o~ad Relations...", cmFtRelLoad, kbNoKey, hcNoContext, "REL LOAD")
            + *new TMenuItem("~E~numerate Relation Path...", cmFtRelEnum, kbNoKey, hcNoContext, "REL ENUM")

      + *new TSubMenu("T~u~ple", kbAltU)
            + *new TMenuItem("Tuple ~A~ll Fields", cmFtTupleAll, kbNoKey, hcNoContext, "TUPLE *")
            + *new TMenuItem("Tuple ~F~ields...", cmFtTupleFields, kbNoKey, hcNoContext, "TUPLE")
            + *new TMenuItem("Tuple F~r~om Area...", cmFtTupleArea, kbNoKey, hcNoContext, "TUPLE #n.*")
            + *new TMenuItem("~M~ixed-Area Tuple...", cmFtTupleMixed, kbNoKey, hcNoContext, "TUPLE #9.*,#11.LNAME")
            + newLine()
            + *new TMenuItem("~T~upTalk", cmFtTupleTuptalk, kbNoKey, hcNoContext, "TUPTALK")
            + *new TMenuItem("Tuple ~E~xport", cmFtTupleExport, kbNoKey, hcNoContext, "TUPEXPORT")
            + *new TMenuItem("Tuple ~V~alidate", cmFtTupleValidate, kbNoKey, hcNoContext, "TUPVALIDATE")
            + *new TMenuItem("Relation Tuple E~n~um...", cmFtTupleRelEnum, kbNoKey, hcNoContext, "REL ENUM ... TUPLE")

      + *new TSubMenu("Fu~n~cs", kbAltN)
            + *new TMenuItem("~C~alculator / CALC...", cmFtFuncCalc, kbNoKey, hcNoContext, "CALC")
            + *new TMenuItem("~E~valuate Condition (.T. / .F.)...", cmFtFuncEval, kbNoKey, hcNoContext, "EVALUATE")
            + *new TMenuItem("Expression ~F~unction Catalog", cmFtFuncCatalog, kbNoKey, hcNoContext, "HELP FUNCTIONS")
            + newLine()
            + *new TMenuItem("~P~redicate Help", cmFtFuncPredHelp, kbNoKey, hcNoContext, "PREDHELP")
            + newLine()
            + *new TMenuItem("~U~PPER() Example", cmFtFuncUpper, kbNoKey, hcNoContext, "CALC UPPER()")
            + *new TMenuItem("~D~ATE() Example", cmFtFuncDate, kbNoKey, hcNoContext, "CALC DATE()")
            + *new TMenuItem("~N~umeric Functions Help", cmFtFuncNumericHelp, kbNoKey, hcNoContext, "HELP ABS")
            + *new TMenuItem("~S~tring Functions Help", cmFtFuncStringHelp, kbNoKey, hcNoContext, "HELP UPPER")

      + *new TSubMenu("~C~md", kbAltC)
            + *new TMenuItem("~H~elp", cmFtCmdHelp, kbNoKey, hcNoContext, "HELP")
            + *new TMenuItem("~F~ox Help", cmFtCmdFoxHelp, kbNoKey, hcNoContext, "FOXHELP")
            + *new TMenuItem("Command ~C~atalog", cmFtCmdCatalog, kbNoKey, hcNoContext, "CMDHELP")
            + *new TMenuItem("~B~uild Command Catalog (needs source)...", cmFtCmdBuildCatalog, kbNoKey, hcNoContext, "CMDHELP BUILD")
            + *new TMenuItem("~V~alidate Command Catalog", cmFtCmdValidateCatalog, kbNoKey, hcNoContext, "CMDHELPCHK")
            + *new TMenuItem("~A~rgument Parser Check", cmFtCmdArgCheck, kbNoKey, hcNoContext, "CMDARGCHK")
            + *new TMenuItem("C~o~mmandsHelp", cmFtCmdCommandsHelp, kbNoKey, hcNoContext, "COMMANDSHELP")
            + newLine()
            + *new TMenuItem("Run ~D~otScript...", cmFtCmdDotScript, kbNoKey, hcNoContext, "DOTSCRIPT")
            + *new TMenuItem("~T~est Harness", cmFtCmdTest, kbNoKey, hcNoContext, "TEST")
            + *new TMenuItem("~S~how State", cmFtCmdShow, kbNoKey, hcNoContext, "SHOW")
            + *new TMenuItem("D~u~mp State", cmFtCmdDump, kbNoKey, hcNoContext, "DUMP")
            + *new TMenuItem("Set Variabl~e~...", cmFtCmdSetVar, kbNoKey, hcNoContext, "SET VAR")
            + *new TMenuItem("Fo~r~ce Set Variable...", cmFtCmdSetVarBang, kbNoKey, hcNoContext, "SET VAR!")
            + newLine()
            + *new TMenuItem("S~Q~L Version", cmFtCmdSqlVersion, kbNoKey, hcNoContext, "SQLVER")
            + *new TMenuItem("SQL~i~te Status", cmFtCmdSqlite, kbNoKey, hcNoContext, "SQLITE")
            + *new TMenuItem("SQL Se~l~ect...", cmFtCmdSqlSelect, kbNoKey, hcNoContext, "SQLSEL")
            + *new TMenuItem("Saved Vie~w~s", cmFtCmdViewList, kbNoKey, hcNoContext, "VIEW LIST")
            + newLine()
            + *new TMenuItem("As~k~ TALK...", cmFtCmdTalk, kbNoKey, hcNoContext, "TALK")

      + *new TSubMenu("~W~indow", kbAltW)
            + *new TMenuItem("~O~utput", cmShowOutput, kbF2, hcNoContext, "F2")
            + *new TMenuItem("~C~ommand Bar", cmFocusCmd, kbCtrlQ, hcNoContext, "Ctrl-Q")
            + *new TMenuItem("~W~orkspace", cmWorkspace, kbF4, hcNoContext, "F4")
            + *new TMenuItem("~R~ecord View", cmFtRecView, kbF3, hcNoContext, "F3")
            + *new TMenuItem("~N~ext Window", cmNextWindow, kbF6, hcNoContext, "F6")
            + *new TMenuItem("~P~revious Window", cmPrevWindow, kbShiftF6, hcNoContext, "Shift-F6")
            + newLine()
            + *new TMenuItem("~Z~oom Command", cmZoomCmd, kbAltZ, hcNoContext, "Alt-Z")
            + *new TMenuItem("Re~s~tore Command", cmResetCmdWin, kbCtrlF5, hcNoContext, "Ctrl-F5")
            + *new TMenuItem("Zoom O~u~tput", cmZoomOut, kbAltO, hcNoContext, "Alt-O")
            + *new TMenuItem("R~e~store Output", cmResetOutWin, kbCtrlF6, hcNoContext, "Ctrl-F6")
            + *new TMenuItem("Cle~a~r Output", cmFtWinClearOutput, kbNoKey, hcNoContext, "CLEAR OUTPUT")
            + newLine()
            + *new TMenuItem("Save ~L~ayout", cmWinSave, kbNoKey, hcNoContext, "WIN SAVE")
            + *new TMenuItem("Restore La~y~out", cmWinRestore, kbNoKey, hcNoContext, "WIN RESTORE")
            + *new TMenuItem("~D~efault Layout", cmWinDefaults, kbNoKey, hcNoContext, "WIN DEFAULTS")

      + *new TSubMenu("~H~elp", kbAltH)
            + *new TMenuItem("~H~elp", cmFtHelpMain, kbNoKey, hcNoContext, "HELP")
            + *new TMenuItem("~C~ommand Help...", cmFtHelpCommand, kbNoKey, hcNoContext, "HELP")
            + *new TMenuItem("~F~oxPro Compatibility Help", cmFtHelpFox, kbNoKey, hcNoContext, "FOXHELP")
            + *new TMenuItem("~P~redicate Help", cmFtHelpPred, kbNoKey, hcNoContext, "PREDHELP")
            + newLine()
            + *new TMenuItem("~W~orkspace Help", cmFtHelpWorkspace, kbNoKey, hcNoContext, "HELP WORKSPACE")
            + *new TMenuItem("~R~elations Help", cmFtHelpRelations, kbNoKey, hcNoContext, "HELP REL")
            + *new TMenuItem("~T~uple Help", cmFtHelpTuple, kbNoKey, hcNoContext, "HELP TUPLE")
            + *new TMenuItem("~B~rowser Help", cmFtHelpBrowser, kbNoKey, hcNoContext, "HELP BROWSETV")
            + newLine()
            + *new TMenuItem("~K~eys Cheat Sheet", cmFtHelpKeys, kbNoKey, hcNoContext, "KEYS")
            + *new TMenuItem("~A~bout ArcticTalk...", cmFtHelpAbout, kbNoKey, hcNoContext, "ABOUT")
    );

    // A build without the external-command component has no "!" (the Termux
    // build, for one). Do not offer it there.
    if (!dli::registry().registration_info("!"))
        removeMenuCommand(root, cmFtSysShell);

    return new FoxtalkMenuBar(bounds, root);
}

} // namespace foxtalk
