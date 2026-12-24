#include "core/scroll_math.h"

#include <algorithm>

Fit fitWindow(SIZE content, SIZE frame, SIZE available, SIZE bars) {
    Fit fit;
    fit.vertical = content.cy + frame.cy > available.cy;
    fit.horizontal = content.cx + frame.cx + (fit.vertical ? bars.cx : 0) > available.cx;
    fit.vertical = content.cy + frame.cy + (fit.horizontal ? bars.cy : 0) > available.cy;
    fit.window.cx = std::min(content.cx + frame.cx + (fit.vertical ? bars.cx : 0), available.cx);
    fit.window.cy = std::min(content.cy + frame.cy + (fit.horizontal ? bars.cy : 0), available.cy);
    return fit;
}

int clampScroll(int offset, int page, int content) {
    return std::clamp(offset, 0, std::max(0, content - page));
}

int revealScroll(int offset, int page, int start, int end, int content) {
    if (end > offset + page) offset = end - page;
    if (start < offset) offset = start;
    return clampScroll(offset, page, content);
}
