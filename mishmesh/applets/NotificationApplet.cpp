// mishmesh/applets/NotificationApplet.cpp
#include <mishmesh/locale/Locale.h>
#include "NotificationApplet.h"
#include "MessageThreadApplet.h"
#include "NavigationApplet.h"
#include "QuestionApplet.h"
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/Question.h>
#include <mishmesh/core/TimerRequest.h>
#include <mishmesh/text/Fonts.h>
#include <cstdio>

namespace mishmesh {

static const uint32_t AUTO_MS = 8000;   // auto-dismiss when left untouched

void NotificationApplet::raise(MessagesService* svc, const ConvoKey& key) {
  _question = false;
  _hasLocation = false;
  _svc = svc;
  _key = key;
  _name[0] = _sender[0] = _preview[0] = 0;
  _isChannel = (key.type == 1);
  _previewScroll.reset();
  _raisedAt = 0;   // restart the auto-dismiss timer on the next render
  if (!svc) return;

  // Find the subject's display name.
  ConvoView v;
  int n = svc->convoCount();
  for (int i = 0; i < n; i++) {
    if (!svc->getConvo(i, v)) continue;
    if (v.key.equals(key)) {
      snprintf(_name, sizeof(_name), "%s", v.name ? v.name : "");
      _isChannel = v.isChannel;
      break;
    }
  }

  // Latest message: body for the preview, and (channels only) the sender name.
  int mc = svc->messageCount(key);
  if (mc > 0) {
    MessageView m;
    if (svc->getMessage(key, mc - 1, m)) {
      const char* preview = m.text ? m.text : "";
      Question question;
      if (key.type == 0 && !m.outbound && m.kind == KIND_INBOUND &&
          parseQuestion(preview, question)) {
        _question = true;
        _questionTime = m.senderTime;
        preview = question.prompt();
      }
      char timerName[161];
      uint32_t seconds;
      if (!_question && key.type == 0 && !m.outbound && m.kind == KIND_INBOUND &&
          parseTimerRequest(preview, timerName, seconds)) {
        preview = timerName;
      } else if (!_question && navigationTargetFromMessage(key, m, _location)) {
        _hasLocation = true;
      }
      snprintf(_preview, sizeof(_preview), "%s", preview);
      if (m.senderName) snprintf(_sender, sizeof(_sender), "%s", m.senderName);
    }
  }
}

void NotificationApplet::onStart(AppletContext& ctx) {
  _open = true;
  _host = ctx.host;
  _app = ctx.app;
  if (!_svc) _svc = ctx.messages;   // raise() normally sets it first
  _raisedAt = 0;
}

void NotificationApplet::onForeground() { _raisedAt = 0; }   // restart timer when re-shown

int NotificationApplet::onRender(Canvas& c) {
  uint32_t now = c.now();
  if (_raisedAt == 0) _raisedAt = now ? now : 1;

  // The host renders the covered screen first (isOverlay), so dim it with a
  // scrim and paint only the inset card.
  c.fillStipple(0, 0, c.width(), c.height(), DisplayDriver::DARK);
  const int MX = 8, MY = 6;
  Canvas card = c.region(MX, MY, c.width() - 2 * MX, c.height() - 2 * MY);
  const int W = card.width(), H = card.height();
  card.fillRect(0, 0, W, H, DisplayDriver::DARK);

  // For channels the header names the group and the first body line names the sender.
  const int HDR = 13;
  card.fillRect(1, 1, W - 2, HDR - 1, DisplayDriver::LIGHT);
  int gh = card.fontHeight(iconFont());  if (gh <= 0) gh = 12;
  int fb = card.fontHeight(fontBody());  if (fb <= 0) fb = 8;
  const bool navigate = offersNavigation();
  int hIcon = (uint16_t)(navigate ? Icon::Gps : _isChannel ? Icon::Users : Icon::Message);
  card.drawGlyph(iconFont(), 3, 1 + (HDR - 1 - gh) / 2, (uint16_t)hIcon, DisplayDriver::DARK);
  const char* hdr = (_isChannel && _name[0]) ? _name : (_question ? L10N("Question") : L10N("New message"));
  card.drawTextEllipsized(fontBody(), 18, 1 + (HDR - 1 - fb) / 2, W - 18 - 3, hdr, DisplayDriver::DARK);

  int lh = card.lineHeight(fontBody());  if (lh <= 0) lh = 10;

  // Sender line: DM => contact; channel => the person who posted.
  const char* who = _isChannel ? (_sender[0] ? _sender : L10N("Someone"))
                               : (_name[0]   ? _name   : L10N("Unknown"));
  int y = HDR + 2;
  card.drawTextEllipsized(fontBody(), 3, y, W - 6, who, DisplayDriver::LIGHT);
  y += lh;

  // Give Navigate its own line. Other alerts use the full height with a corner arrow.
  const char* openArrow = ">";
  const int arrowWidth = card.textWidth(fontBody(), openArrow);
  const int footerY = H - 3 - fb;
  const int previewWidth = navigate ? W - 6 : W - 10 - arrowWidth;
  const int previewBottom = navigate ? footerY : H - 3;
  const bool scrollable = _previewScroll.draw(card, 3, y, previewWidth, previewBottom - y, _preview);
  if (navigate) {
    card.drawText(fontBody(), W - 7 - arrowWidth, footerY, L10N("Navigate"),
                  DisplayDriver::LIGHT, TextAlign::Right);
  }
  card.drawText(fontBody(), W - 4, footerY, openArrow, DisplayDriver::LIGHT, TextAlign::Right);

  card.drawRoundRect(0, 0, W, H, DisplayDriver::LIGHT);   // rounded outer frame on top

  if (scrollable) return _previewScroll.needsAnimation() ? ScrollableTextPreview::FRAME_MS : 250;
  if (_question) return 1000;
  const uint32_t shown = now ? now - _raisedAt : 0;
  if (shown >= AUTO_MS) {
    if (_host) _host->pop();
    return 0;
  }
  return (int)(AUTO_MS - shown);
}

bool NotificationApplet::onInput(InputEvent ev) {
  if (_previewScroll.onInput(ev)) return true;
  if (ev == InputEvent::Select || ev == InputEvent::SelectLong || ev == InputEvent::NavRight) {
    if (_question) {
      if (_host && _svc) {
        for (int i = _svc->messageCount(_key) - 1; i >= 0; --i) {
          MessageView message;
          if (_svc->getMessage(_key, i, message) && message.senderTime == _questionTime &&
              questionApplet().setQuestion(_key, message, _name, QuestionApplet::Origin::Notification)) {
            _host->popTo(&questionApplet());   // a newer question takes over the open picker
            _host->replace(&questionApplet());
            return true;
          }
        }
        _host->postToast(L10N("Question unavailable"));
      }
      return true;
    }
    if (offersNavigation() && _host && _svc) {
      if (_svc->messageCount(_key) > 0) {
        auto& navigator = navigationApplet();
        const bool alreadyOpen = _host->popTo(&navigator);
        navigator.setTarget(_key, _name[0] ? _name : L10N("Unknown"), _location);
        if (!alreadyOpen) _host->replace(&navigator);
      } else {
        _host->postToast(L10N("Location unavailable"));
        _host->pop();
      }
      return true;
    }
    messageThreadApplet().setTarget(_key);
    if (_host) _host->replace(&messageThreadApplet());   // banner -> chat, in place
    return true;
  }
  if (ev == InputEvent::Back || (!_question && ev == InputEvent::Cancel)) return false;  // bubble -> host pops (dismiss)
  return true;   // modal: swallow nav etc. so stray presses don't leak through
}

NotificationApplet& notificationApplet() {
  static NotificationApplet a;
  return a;
}

}  // namespace mishmesh
