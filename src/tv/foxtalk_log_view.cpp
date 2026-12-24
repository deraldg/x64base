// @dottalk.file v1
// subsystem: tv
// layer: helper
// owns: 
// project: project.x64base.runtime
// lane: 
// owner: member.derald
// status: supported

#include "tv/foxtalk_log_view.hpp"
#include "tv/foxtalk_util.hpp"

#include <algorithm>

namespace foxtalk {

FoxtalkLogView::FoxtalkLogView(const TRect& bounds, TScrollBar* hScroll, TScrollBar* vScroll)
    : TScroller(bounds, hScroll, vScroll)
{
    options |= ofFramed | ofSelectable;
    growMode = gfGrowHiX | gfGrowHiY;
    setLimit(S(1), S(1));
}

void FoxtalkLogView::setMaxLines(std::size_t n)
{
    maxLines_ = std::max<std::size_t>(4096, n);
}

void FoxtalkLogView::appendBatch(const std::vector<std::string>& chunks)
{
    for (const auto& s : chunks)
        appendInternal(s);

    finalizeAppend();
}

void FoxtalkLogView::clearAll()
{
    lines_.clear();
    lineOpen_ = false;
    maxWidth_ = 0;
    setLimit(S(1), S(1));
    scrollTo(S(0), S(0));
    updateScrollBars();
    drawView();
}

void FoxtalkLogView::wheel(TEvent& ev)
{
    for (TScrollBar* bar : {vScrollBar, hScrollBar})
        if (bar && ev.what == evMouseWheel)
            bar->handleEvent(ev);
}

void FoxtalkLogView::draw()
{
    TDrawBuffer b;
    const ushort color = getColor(0x0301);

    for (short row = 0; row < size.y; ++row) {
        const int idx = delta.y + row;

        std::string text =
            (idx >= 0 && idx < static_cast<int>(lines_.size()))
                ? lines_[static_cast<std::size_t>(idx)]
                : std::string();

        const int sx = static_cast<int>(size.x);
        const int scrollX = std::max<int>(0, delta.x);

        if (scrollX > 0) {
            if (scrollX < static_cast<int>(text.size()))
                text.erase(0, static_cast<std::size_t>(scrollX));
            else
                text.clear();
        }

        if (static_cast<int>(text.size()) < sx)
            text.append(static_cast<std::size_t>(sx - static_cast<int>(text.size())), ' ');
        else if (static_cast<int>(text.size()) > sx)
            text.resize(static_cast<std::size_t>(sx));

        b.moveStr(0, text.c_str(), color);
        writeLine(S(0), row, size.x, S(1), b);
    }
}

void FoxtalkLogView::handleEvent(TEvent& ev)
{
    TScroller::handleEvent(ev);

    if (ev.what == evKeyDown) {
        switch (ev.keyDown.keyCode) {
        case kbPgUp:
            scrollTo(delta.x, std::max<int>(0, delta.y - (size.y > 1 ? size.y - 1 : 1)));
            clearEvent(ev);
            break;

        case kbPgDn:
            scrollTo(delta.x, std::min<int>(limit.y - size.y, delta.y + (size.y > 1 ? size.y - 1 : 1)));
            clearEvent(ev);
            break;

        case kbHome:
            scrollTo(delta.x, S(0));
            clearEvent(ev);
            break;

        case kbEnd:
            scrollTo(delta.x, std::max<int>(0, limit.y - size.y));
            clearEvent(ev);
            break;
        }
    }
}

namespace {

// Commands color their console output (ERSATZ TREE does). This view draws plain
// text, so the codes, ESC [ digits and semicolons m, would show as litter.
void dropColorCodes(std::string& line)
{
    std::size_t at = 0;
    while ((at = line.find("\x1b[", at)) != std::string::npos) {
        const std::size_t end = line.find_first_not_of("0123456789;", at + 2);
        if (end != std::string::npos && line[end] == 'm')
            line.erase(at, end - at + 1);
        else
            at += 2;
    }
}

} // namespace

void FoxtalkLogView::appendInternal(const std::string& s)
{
    std::size_t start = 0;

    while (start <= s.size()) {
        const std::size_t nl = s.find('\n', start);
        const std::string line =
            (nl == std::string::npos)
                ? s.substr(start)
                : s.substr(start, nl - start);

        if (!line.empty() || nl != std::string::npos) {
            // Chunks do not end where lines do: text and its newline often
            // arrive separately, and used to show as an extra blank line.
            if (lineOpen_ && !lines_.empty())
                lines_.back() += line;
            else
                lines_.push_back(line);
            // The whole line, not the chunk: a code can be split between two.
            dropColorCodes(lines_.back());
            lineOpen_ = (nl == std::string::npos);

            while (lines_.size() > maxLines_)
                lines_.pop_front();

            const int w = static_cast<int>(lines_.back().size());
            if (w > maxWidth_)
                maxWidth_ = w;
        }

        if (nl == std::string::npos)
            break;

        start = nl + 1;
    }
}

void FoxtalkLogView::changeBounds(const TRect& bounds)
{
    // Keep the newest output in view when the window changes size (a phone
    // rotation or the soft keyboard): TScroller keeps delta.y, so the tail
    // used to scroll out of sight when the view got taller or shorter.
    const int n = static_cast<int>(lines_.size());
    const bool atEnd = delta.y + size.y >= n;
    TScroller::changeBounds(bounds);
    if (atEnd)
        scrollTo(delta.x, std::max<int>(0, n - size.y));
    updateScrollBars();
}

void FoxtalkLogView::setState(ushort aState, Boolean enable)
{
    TScroller::setState(aState, enable);
    if ((aState & (sfActive | sfSelected)) != 0)
        updateScrollBars();
}

void FoxtalkLogView::updateScrollBars()
{
    const auto showIf = [](TScrollBar* bar, bool needed) {
        if (!bar || needed == bool(bar->getState(sfVisible)))
            return;
        if (needed)
            bar->show();
        else
            bar->hide();
    };
    showIf(hScrollBar, maxWidth_ > size.x);
    showIf(vScrollBar, static_cast<int>(lines_.size()) > size.y);
}

void FoxtalkLogView::finalizeAppend()
{
    // int, not short: the log keeps up to 100000 lines, and a short wrapped
    // past 32767, which cut the scrolling range to nothing.
    const int n = static_cast<int>(lines_.size());
    setLimit(std::max(1, maxWidth_), std::max(1, n));
    scrollTo(0, std::max<int>(0, n - size.y));
    updateScrollBars();
    drawView();
}

} // namespace foxtalk