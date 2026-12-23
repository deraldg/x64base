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
#define Uses_TStatusLine
#define Uses_TStatusItem
#define Uses_TStatusDef
#define Uses_TKeys

#if DOTTALK_TV_AVAILABLE
#include <tvision/tv.h>
#endif

#include "tv/foxtalk_status.hpp"
#include "tv/foxtalk_ids.hpp"
#include "tv/foxtalk_util.hpp"

namespace foxtalk {

TStatusLine* buildStatusLine(TRect bounds)
{
    bounds.a.y = S(bounds.b.y - 1);

    return new TStatusLine(
        bounds,
        *new TStatusDef(0, 0xFFFF)
            + *new TStatusItem("~F10~ Menu",            kbF10,    cmMenu)
            + *new TStatusItem("~F6~ Next",             kbF6,     cmNextWindow)
            + *new TStatusItem("~Ctrl-Q~ Command",      kbCtrlQ,  cmFocusCmd)
            + *new TStatusItem("~F2~ Output",           kbF2,     cmShowOutput)
            + *new TStatusItem("~F3~ Record",           kbF3,     cmRecordView)
            + *new TStatusItem("~F4~ Workspace",        kbF4,     cmWorkspace)
            + *new TStatusItem("~Alt-Z~ Zoom Cmd",      kbAltZ,   cmZoomCmd)
            + *new TStatusItem("~Ctrl-F5~ Restore Cmd", kbCtrlF5, cmResetCmdWin)
            + *new TStatusItem("~Alt-O~ Zoom Out",      kbAltO,   cmZoomOut)
            + *new TStatusItem("~Ctrl-F6~ Restore Out", kbCtrlF6, cmResetOutWin)
            // Hints only, so no key: the status line sees every key first, and a key
            // named here never reaches the window it was meant for.
            + *new TStatusItem("~Up/Dn~ History",       kbNoKey,  0)
            + *new TStatusItem("~Esc/Ctrl-U/K~ Edit",   kbNoKey,  0)
            + *new TStatusItem("~Alt-X~ Close",         kbAltX,   cmTalkExit)
    );
}

} // namespace foxtalk
