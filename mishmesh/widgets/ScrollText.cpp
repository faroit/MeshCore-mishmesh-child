#include <mishmesh/widgets/ScrollText.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/Anim.h>
#include <mishmesh/text/Fonts.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

namespace mishmesh {

bool ScrollableTextPreview::onInput(InputEvent ev) {
  if (!_maxOffset) return false;
  if (ev == InputEvent::NavUp) {
    if (_offset > 0) --_offset;
  } else if (ev == InputEvent::NavDown) {
    if (_offset < _maxOffset) ++_offset;
  } else {
    return false;
  }
  _manualScroll = true;
  return true;
}

bool ScrollableTextPreview::draw(Canvas& c, int x, int y, int w, int h, const char* text) {
  const auto* font = fontBody();
  const int lineHeight = c.lineHeight(font);
  if (w <= 4 || lineHeight <= 0 || h < lineHeight) {
    reset();
    return false;
  }
  const int visibleLines = h / lineHeight;
  const int viewportHeight = visibleLines * lineHeight;
  int textWidth = w;
  int contentHeight = c.measureTextWrapped(font, textWidth, text);
  const bool overflows = contentHeight > viewportHeight;
  if (overflows) {
    textWidth -= 4;
    contentHeight = c.measureTextWrapped(font, textWidth, text);
  }
  _maxOffset = overflows ? contentHeight / lineHeight - visibleLines : 0;
  if (_offset > _maxOffset) _offset = _maxOffset;

  if (overflows) {
    constexpr uint32_t LINE_DWELL_MS = 2000;
    constexpr uint32_t MANUAL_PAUSE_MS = 4000;
    const uint32_t now = c.now();
    if (_manualScroll || !_scheduled) {
      _advanceAt = now + (_manualScroll ? MANUAL_PAUSE_MS : LINE_DWELL_MS);
      _manualScroll = false;
      _scheduled = true;
    } else if (int32_t(now - _advanceAt) >= 0) {
      if (_offset == _maxOffset) {
        // Restart at the top after reading the last line.
        _offset = _scrollY = 0;
      } else {
        ++_offset;
      }
      _advanceAt = now + LINE_DWELL_MS;
    }
  } else {
    reset();
  }

  Canvas view = c.region(x, y, w, viewportHeight);
  const int targetY = _offset * lineHeight;
  const int maxScrollY = _maxOffset * lineHeight;
  if (_scrollY > maxScrollY) _scrollY = maxScrollY;
  _scrollY = approach(_scrollY, targetY, 1);
  _animating = _scrollY != targetY;
  view.drawTextWrapped(font, 0, -_scrollY, textWidth, text, DisplayDriver::LIGHT);
  if (overflows) view.drawScrollbarThumb(w - 2, viewportHeight, contentHeight, _scrollY);
  return overflows;
}

void ScrollText::setLines(const char* const* lines, int count) {
  clear();
  if (lines && count > 0 && count <= MAX_BORROWED_LINES) {
    _borrowed = lines;
    _count = count;
  }
}

void ScrollText::addLine(const char* s) {
  if (_borrowed || _count >= MAX_LINES) return;
  strncpy(_lines[_count], s ? s : "", LINE_LEN - 1);
  _lines[_count][LINE_LEN - 1] = 0;
  _count++;
}

void ScrollText::addf(const char* fmt, ...) {
  if (_borrowed || _count >= MAX_LINES) return;
  va_list ap; va_start(ap, fmt);
  vsnprintf(_lines[_count], LINE_LEN, fmt, ap);
  va_end(ap);
  _count++;
}

bool ScrollText::onInput(InputEvent ev) {
  // Uses the content height cached by the last draw() (wrap-aware); scrolls a line at a time.
  int maxScroll = _contentH > _viewH ? _contentH - _viewH : 0;
  if (ev == InputEvent::NavDown) { _scrollTarget += _lineH; if (_scrollTarget > maxScroll) _scrollTarget = maxScroll; return true; }
  if (ev == InputEvent::NavUp)   { _scrollTarget -= _lineH; if (_scrollTarget < 0) _scrollTarget = 0; return true; }
  return false;
}

int ScrollText::contentHeight(const Canvas& c) const {
  return _headerH + _count * c.lineHeight(fontBody()) + _footerH;
}

void ScrollText::draw(Canvas& c, int x, int y, int w, int h) {
  Canvas view = c.region(x, y, w, h);
  const mf_font_s* font = fontBody();
  int lh = view.lineHeight(font);
  _lineH = lh; _viewH = h;

  int bodyTop = _headerH + (_header && _headerH > 0 ? 2 : 0);   // gap below the header

  // Per-line heights: one row when ellipsizing, the wrapped height when wrapping.
  // In wrap mode reserve the scrollbar gutter unconditionally so the wrap width
  // (and thus the measured heights) don't change when the bar appears/disappears.
  int cwWrap = w - 4;
  int lineHt[MAX_BORROWED_LINES];
  int contentH = bodyTop;
  for (int i = 0; i < _count; i++) {
    if (_wrap) {
      int mh = view.measureTextWrapped(font, cwWrap, line(i));
      lineHt[i] = mh > 0 ? mh : lh;   // keep blank lines one row tall
    } else {
      lineHt[i] = lh;
    }
    contentH += lineHt[i];
  }
  int footerTop = contentH + (_footer && _footerH > 0 ? 2 : 0);   // gap above the footer
  if (_footer && _footerH > 0) contentH = footerTop + _footerH;
  _contentH = contentH;

  int maxScroll = contentH > h ? contentH - h : 0;
  if (_scrollTarget > maxScroll) _scrollTarget = maxScroll;
  if (_scrollTarget < 0) _scrollTarget = 0;
  if (!_animReady) { _scrollPx = _scrollTarget; _animReady = true; }   // opened: snap, don't slide in
  else { int minStep = lh / 2; if (minStep < 3) minStep = 3; _scrollPx = approach(_scrollPx, _scrollTarget, minStep); }
  _animating = (_scrollPx != _scrollTarget);
  bool scroll = contentH > h;
  int cw = _wrap ? cwWrap : (scroll ? w - 4 : w);

  if (_header && _headerH > 0) {
    int hy = -_scrollPx;
    if (hy + _headerH > 0 && hy < h) _header->draw(view, 0, hy, cw, _headerH);  // reserve scrollbar gutter
  }
  int ly = bodyTop - _scrollPx;
  for (int i = 0; i < _count; i++) {
    if (ly + lineHt[i] > 0 && ly < h) {
      if (_wrap) view.drawTextWrapped(font, 0, ly, cw, line(i), DisplayDriver::LIGHT);
      else       view.drawTextEllipsized(font, 0, ly, cw, line(i), DisplayDriver::LIGHT);
    }
    ly += lineHt[i];
  }
  if (_footer && _footerH > 0) {
    int fy = footerTop - _scrollPx;
    if (_footerDivider) {
      int dy = fy - 1;
      if (dy >= 0 && dy < h) view.fillRect(0, dy, cw, 1, DisplayDriver::LIGHT);
    }
    if (fy + _footerH > 0 && fy < h) _footer->draw(view, 0, fy, cw, _footerH);
  }
  if (scroll) {
    view.drawScrollbarThumb(w - 2, h, contentH, _scrollPx);
  }
}

}  // namespace mishmesh
