#ifdef MISHMESH_CHILD
#include <mishmesh/core/AppletRegistry.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/MathGame.h>
#include <mishmesh/locale/Locale.h>
#include <mishmesh/text/Fonts.h>
#include <stdio.h>

namespace mishmesh {
namespace {
using namespace mathgame;
constexpr auto light = DisplayDriver::LIGHT;
constexpr auto center = TextAlign::Center;
constexpr char storageKey[] = "mathv1";
constexpr int Columns = 3;
constexpr int Rows = 4;
constexpr int KeyFive = 4;
constexpr int Delete = 9;
constexpr int Submit = 11;
constexpr char digits[] = "123456789 0";
constexpr int32_t IntroMs = 1400;
constexpr int32_t IntroSlideMs = 400;
constexpr int FeedbackFrameMs = 100;
constexpr int FeedbackFrames = 6;
constexpr int FeedbackMs = FeedbackFrameMs * FeedbackFrames;
// 8 × 6 XBM icons and offsets for a check that hops and an X that shakes.
constexpr uint8_t check[] = {0x80, 0xc0, 0x63, 0x36, 0x1c, 0x08};
constexpr uint8_t cross[] = {0xc3, 0x66, 0x3c, 0x3c, 0x66, 0xc3};
constexpr int8_t hop[FeedbackFrames] = {3, 1, 0, 1, 2, 2};
constexpr int8_t shake[FeedbackFrames] = {0, -2, 2, -1, 1, 0};

[[gnu::noinline]] void formatScore(char* text, size_t size, uint32_t tenths) {
  snprintf(text, size, "%lu.%lu s", (unsigned long)(tenths / 10),
           (unsigned long)(tenths % 10));
}

class MathGameApplet : public Applet {
public:
  MathGameApplet() : Applet("Brain Training") {}

  void onStart(AppletContext& ctx) override {
    _host = ctx.host;
    _storage = ctx.storage;
    if (_storage && _storage->load(storageKey, reinterpret_cast<uint8_t*>(&_best),
                                   sizeof(_best)) != sizeof(_best)) _best = 0;
    _startAt = _host->nowMs() + IntroMs;
    _screen = Screen::Intro;
  }

  bool keepOnWake() const override { return true; }
  uint16_t repeatMask() const override {
    return Applet::repeatMask() | maskBit(InputEvent::NavLeft) | maskBit(InputEvent::NavRight);
  }

  int onRender(Canvas& c) override {
    const int mid = c.width() / 2;
    const int footer = c.height() - c.fontHeight(fontCaption()) - 1;
    const uint32_t now = c.now();
    char text[24];
    if (_screen == Screen::Intro) {
      const int32_t remaining = int32_t(_startAt - now);
      if (remaining > 0) {
        const int32_t slide = remaining - (IntroMs - IntroSlideMs);
        const int y = c.height() / 2 - 14;
        const int offset = slide > 0 ? (slide * 46) / IntroSlideMs : 0;
        c.drawText(fontSubtitle(), mid, y + offset, "Dr. Stöter", light, center);
        if (!offset) c.drawText(fontCaption(), mid, y + 20, L10N("presents"), light, center);
        return 40;
      }
      _screen = Screen::Ready;
    }
    if (_screen == Screen::Ready) {
      c.drawText(fontBody(), mid, 10, L10N("Best time"), light, center);
      formatScore(text, sizeof(text), (_best + 50) / 100);
      c.drawText(fontSubtitle(), mid, 26, _best ? text : "–", light, center);
      c.drawText(fontCaption(), mid, footer, L10N("OK: start"), light, center);
      return 0;
    }
    if (_screen == Screen::Result) {
      c.drawText(fontBody(), mid, 2, L10N("Score"), light, center);
      formatScore(text, sizeof(text), (_scoreMs + 50) / 100);
      c.drawText(fontSubtitle(), mid, 15, text, light, center);
      snprintf(text, sizeof(text), "%d/%d", RoundSize - _mistakes, RoundSize);
      c.drawText(fontBody(), mid, 33, text, light, center);
      formatScore(text, sizeof(text), (_best + 50) / 100);
      c.drawText(fontCaption(), 2, 46, L10N("Best time"), light);
      c.drawText(fontCaption(), c.width() - 2, 46, text, light, TextAlign::Right);
      c.drawText(fontCaption(), mid, footer, L10N("OK: play again"), light, center);
      return drawFeedback(c, c.width() - 12) ? FeedbackFrameMs : 0;
    }
    if (_screen == Screen::Countdown) {
      const int32_t remaining = int32_t(_startAt - now);
      if (remaining > 0) {
        const char countdown[] = {char('0' + (remaining + 999) / 1000), 0};
        c.drawText(fontNum(), mid, (c.height() - c.fontHeight(fontNum())) / 2,
                   countdown, light, center);
        return 100;
      }
      _screen = Screen::Playing;
    }

    snprintf(text, sizeof(text), "%u/%d", unsigned(_index + 1), RoundSize);
    c.drawText(fontCaption(), 2, 2, text, light);
    formatScore(text, sizeof(text), (now - _startAt) / 100);
    c.drawText(fontCaption(), c.width() - 2, 2, text, light, TextAlign::Right);
    drawFeedback(c, mid - 4);
    const Problem& problem = _round[_index];
    const char* op = problem.op() == 'x' ? "×" : problem.op() == '-' ? "–" : "+";
    snprintf(text, sizeof(text), "%u %s %u = %s", unsigned(problem.a), op,
             unsigned(problem.b), _length ? _answer : "?");
    c.drawText(fontSubtitle(), mid, 9, text, light, center);
    drawKeypad(c);
    return FeedbackFrameMs;
  }

  bool onInput(InputEvent ev) override {
    if (ev == InputEvent::Cancel) {
      _host->pop();
      return true;
    }
    if (ev == InputEvent::Back) {
      if (_screen != Screen::Playing || !_length) return false;
      eraseDigit();
      return true;
    }
    if (_screen == Screen::Intro) {
      if (ev == InputEvent::Select || ev == InputEvent::SelectLong) _screen = Screen::Ready;
      return true;
    }
    if (_screen == Screen::Ready || _screen == Screen::Result) {
      if (ev == InputEvent::Select || ev == InputEvent::SelectLong) start();
      return true;
    }
    const uint32_t now = _host->nowMs();
    if (_screen == Screen::Countdown && int32_t(now - _startAt) >= 0) _screen = Screen::Playing;
    if (_screen != Screen::Playing) return true;
    if (ev == InputEvent::SelectLong || (ev == InputEvent::Select && _key == Submit)) {
      submit(now);
      return true;
    }
    switch (ev) {
      case InputEvent::NavLeft: moveKey(-1, 0); break;
      case InputEvent::NavRight: moveKey(1, 0); break;
      case InputEvent::NavUp: moveKey(0, -1); break;
      case InputEvent::NavDown: moveKey(0, 1); break;
      case InputEvent::Select: {
        const int needed = _round[_index].answer() < 10 ? 1 : 2;
        if (_key == Delete) eraseDigit();
        else if (_length < needed) {
          _answer[_length++] = digits[_key];
          _answer[_length] = 0;
          if (_length == needed) _key = Submit;
        }
        break;
      }
      default: break;
    }
    return true;
  }

private:
  enum class Screen { Intro, Ready, Countdown, Playing, Result };
  AppletHost* _host = nullptr;
  AppletStorage* _storage = nullptr;
  Screen _screen = Screen::Ready;
  Problem _round[RoundSize]{};
  uint32_t _scoreMs = 0;
  uint32_t _best = 0;
  uint32_t _startAt = 0;
  uint32_t _feedbackUntil = 0;
  uint8_t _index = 0;
  uint8_t _mistakes = 0;
  uint8_t _key = KeyFive;
  uint8_t _length = 0;
  char _answer[3]{};
  bool _correct = false;

  bool drawFeedback(Canvas& c, int x) const {
    const int32_t remaining = int32_t(_feedbackUntil - c.now());
    if (remaining <= 0 || remaining > FeedbackMs) return false;
    const int frame = (FeedbackMs - remaining) / FeedbackFrameMs;
    if (_correct) c.drawXbm(x, hop[frame], check, 8, 6, light);
    else c.drawXbm(x + shake[frame], 2, cross, 8, 6, light);
    return true;
  }

  void drawKeypad(Canvas& c) const {
    const int width = c.width() / Columns;
    const int height = (c.height() - 24) / Rows;
    for (int i = 0; i < Columns * Rows; ++i) {
      const int x = (i % Columns) * width;
      const int y = 24 + (i / Columns) * height;
      const bool selected = i == _key;
      if (selected) c.fillRect(x + 1, y, width - 2, height, light);
      const auto color = selected ? DisplayDriver::DARK : light;
      const int mid = x + width / 2;
      if (i == Delete || i == Submit) {
        c.drawGlyph(iconFont(), mid - 6, y + (height - 12) / 2,
                    uint16_t(i == Delete ? Icon::Backspace : Icon::Check), color);
      } else {
        const char text[] = {digits[i], 0};
        c.drawTextCentered(fontBody(), x, y, width, height, text, color);
      }
    }
  }

  void moveKey(int dx, int dy) {
    const int x = (_key % Columns + dx + Columns) % Columns;
    const int y = (_key / Columns + dy + Rows) % Rows;
    _key = y * Columns + x;
  }

  void eraseDigit() {
    if (_length) _answer[--_length] = 0;
    if (_key == Submit) _key = KeyFive;
  }

  void submit(uint32_t now) {
    if (!_length) return;
    int value = _answer[0] - '0';
    if (_length == 2) value = value * 10 + _answer[1] - '0';
    _correct = value == _round[_index].answer();
    if (!_correct) ++_mistakes;
    _feedbackUntil = now + FeedbackMs;
    _key = KeyFive;
    _length = 0;
    if (++_index == RoundSize) {
      _scoreMs = (now - _startAt) + _mistakes * PenaltyMs;
      if (!_best || _scoreMs < _best) {
        _best = _scoreMs;
        if (_storage)
          _storage->save(storageKey, reinterpret_cast<const uint8_t*>(&_best), sizeof(_best));
      }
      _screen = Screen::Result;
    }
  }

  [[gnu::noinline]] void start() {
    _index = 0;
    _mistakes = 0;
    _key = KeyFive;
    _length = 0;
    const uint32_t now = _host->nowMs();
    createRound(now, _round);
    _startAt = now + 3000;
    _feedbackUntil = _startAt;
    _screen = Screen::Countdown;
  }
};

MathGameApplet mathApplet;
MISHMESH_REGISTER_APPLET_ICON(&mathApplet, Placement::AppMenu, L10N_MARK("Brain Training"), 7,
                              (uint16_t)Icon::Plus);
}  // namespace
}  // namespace mishmesh
#endif
