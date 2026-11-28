#pragma once

#include <stdint.h>
#include <mishmesh/widgets/Widget.h>

namespace mishmesh {

// A wrapped message that scrolls automatically and pauses after manual input.
class ScrollableTextPreview {
public:
  static constexpr int FRAME_MS = 33;
  void reset() {
    _offset = _maxOffset = _scrollY = 0;
    _scheduled = _manualScroll = _animating = false;
  }
  bool overflows() const { return _maxOffset > 0; }
  bool needsAnimation() const { return _animating; }
  bool onInput(InputEvent ev);
  bool draw(Canvas& c, int x, int y, int w, int h, const char* text);

private:
  int _offset = 0;
  int _maxOffset = 0;
  int _scrollY = 0;
  uint32_t _advanceAt = 0;
  bool _scheduled = false;
  bool _manualScroll = false;
  bool _animating = false;
};

// Reusable scrollable panel of plain text lines, with an optional header widget
// (e.g. a Card) that scrolls together with the lines. NavUp/Down scroll; a thin
// scrollbar appears when content overflows. Fixed storage, no heap.
class ScrollText : public Widget {
  static const int MAX_LINES = 16;
public:
  static const int LINE_LEN = 64;
  static const int MAX_BORROWED_LINES = 32;
private:
  char        _lines[MAX_LINES][LINE_LEN];
  int         _count;
  const char* const* _borrowed = nullptr;
  Widget*     _header;
  int         _headerH;
  Widget*     _footer = nullptr;   // optional widget below the lines, scrolls with them
  int         _footerH = 0;
  bool        _footerDivider = false;   // 1px line above the footer
  int         _scrollPx, _scrollTarget;   // animated offset eases toward the target
  bool        _animReady;   // false => snap on the next draw (opened/cleared)
  bool        _animating;
  bool        _wrap = false;    // true => word-wrap each line instead of ellipsizing
  mutable int _lineH;       // from the last draw, for input scrolling
  mutable int _viewH;
  mutable int _contentH = 0;    // total content height from the last draw (wrap-aware)
public:
  ScrollText() : _count(0), _header(nullptr), _headerH(0), _scrollPx(0), _scrollTarget(0),
                 _animReady(false), _animating(false), _lineH(9), _viewH(0) {}
  // keepScroll retains the current scroll offset (for live content refreshes
  // that shouldn't jump the user back to the top); default snaps to the top.
  void clear(bool keepScroll = false) {
    _count = 0;
    _borrowed = nullptr;
    if (!keepScroll) { _scrollPx = _scrollTarget = 0; _animReady = false; }
  }
  void setHeader(Widget* hdr, int height) { _header = hdr; _headerH = height; }
  // Optional widget rendered after the last line, scrolling together with the
  // content (e.g. action rows that belong at the end of the text, not pinned to
  // the viewport). `divider` draws a 1px separator above it.
  void setFooter(Widget* ftr, int height, bool divider = false) {
    _footer = ftr; _footerH = height; _footerDivider = divider;
  }
  // Word-wrap each line to the panel width instead of truncating with an ellipsis.
  // Opt-in (default off) so existing single-line callers are unchanged. For consoles
  // / long-form text where full readability matters more than one row per entry.
  void setWrap(bool on) { _wrap = on; }
  // Read from caller-owned lines until clear(); no text is copied.
  void setLines(const char* const* lines, int count);
  void addLine(const char* s);
  void addf(const char* fmt, ...);
  // Snap the view to the bottom on the next draw (e.g. after appending output).
  // draw() clamps the oversized target to the real max scroll.
  void scrollToEnd() { _scrollTarget = (1 << 20); _animReady = false; }
  int  count() const { return _count; }
  const char* lineForTest(int i) const { return (i >= 0 && i < _count) ? line(i) : ""; }
  bool needsAnimation() const { return _animating; }
  // Unwrapped height of the current lines plus header/footer - what a modal
  // frame around this panel should size itself to. A setWrap(true) caller can
  // exceed it, and then the frame just keeps its full inset and scrolls.
  int contentHeight(const Canvas& c) const;
  // True when the scroll position is at or past the bottom of the content.
  // Uses state cached by the last draw(); returns true before the first draw
  // (content fits in a zero-height view - no overshoot possible).
  bool atBottom() const {
    int maxScroll = _contentH > _viewH ? _contentH - _viewH : 0;
    return _scrollTarget >= maxScroll;
  }
  bool onInput(InputEvent ev) override;     // NavUp/Down scroll; else false
  void draw(Canvas& c, int x, int y, int w, int h) override;

private:
  const char* line(int i) const { return _borrowed ? _borrowed[i] : _lines[i]; }
};

}  // namespace mishmesh
