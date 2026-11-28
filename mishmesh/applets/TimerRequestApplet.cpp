#include <mishmesh/locale/Locale.h>
#include "TimerRequestApplet.h"

#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/TimerRequest.h>
#include <mishmesh/sound/SoundEngine.h>
#include <mishmesh/sound/Sounds.h>
#include <mishmesh/text/Fonts.h>
#include <stdio.h>
#include <string.h>

namespace mishmesh {
bool TimerRequestApplet::enqueue(const ConvoKey& key, uint32_t senderTime, const char* text, bool admin) {
  if (key.type != 0 || !text || *text != '%') return false;
  const bool immediate = strncmp(text, "%%%", 3) == 0;
  if (immediate && !admin) return false;
  for (int i = 0; i < _count; ++i)
    if (_requests[i].key.equals(key) && _requests[i].senderTime == senderTime) return true;
  if (!immediate && _count == 4) return false;
  Request& request = immediate ? _automatic : _requests[_count];
  if (!parseTimerRequest(text, request.prompt, request.seconds, &request.alert,
                         &request.mode)) return false;
  request.key = key;
  request.senderTime = senderTime;
  if (immediate) _automaticQueued = true;
  else ++_count;
  return true;
}

void TimerRequestApplet::bind(AppletContext& ctx) {
  _host = ctx.host;
  _messages = ctx.messages;
  _sound = ctx.sound;
}

void TimerRequestApplet::onStart(AppletContext& ctx) {
  bind(ctx);
  _open = true;
}

bool TimerRequestApplet::available() const {
  if (!_count || !_messages) return false;
  const Request& request = _requests[0];
  for (int i = _messages->messageCount(request.key) - 1; i >= 0; --i) {
    MessageView message;
    if (_messages->getMessage(request.key, i, message) &&
        message.kind == KIND_INBOUND && message.senderTime == request.senderTime &&
        message.text[0] == '%') return true;
  }
  return false;
}

void TimerRequestApplet::removeRequest() {
  if (_count) {
    --_count;
    for (int i = 0; i < _count; ++i) _requests[i] = _requests[i + 1];
  }
  _announce = true;
  _prompt.reset();
}

void TimerRequestApplet::advance() {
  removeRequest();
  if (!_count) _host->pop();
  else _host->requestRender();
}

void TimerRequestApplet::sendStatus(const ConvoKey& key, const char* name, const char* status,
                                   uint32_t now) {
  char text[MAX_TEXT + 1];
  const int prefix = snprintf(text, sizeof(text), "Timer %s: ", status);
  size_t nameBytes = strlen(name);
  // Use the same title in every update, even when it needs to be shortened.
  constexpr size_t limit = MAX_TEXT - (sizeof("Timer dismissed: ") - 1);
  if (nameBytes > limit) {
    nameBytes = limit;
    while (nameBytes && (static_cast<uint8_t>(name[nameBytes]) & 0xc0) == 0x80) --nameBytes;
  }
  memcpy(text + prefix, name, nameBytes);
  text[prefix + nameBytes] = 0;

  if (!_replyCount && _messages->sendText(key, text)) return;
  if (_replyCount == static_cast<int>(sizeof(_replies) / sizeof(_replies[0]))) {
    _host->postToast(L10N("Timer reply queue full"));
    return;
  }
  if (!_replyCount) _nextReplyAttempt = now + 1000;
  StatusReply& reply = _replies[_replyCount++];
  reply.key = key;
  reply.expiresAt = now + 180000;
  memcpy(reply.text, text, prefix + nameBytes + 1);
}

void TimerRequestApplet::retryStatusReplies(uint32_t now) {
  if (!_replyCount || int32_t(now - _nextReplyAttempt) < 0) return;
  _nextReplyAttempt = now + 1000;
  // After the normal send succeeds, the mesh's DM retry engine owns delivery.
  int consumed = 0;
  while (consumed < _replyCount) {
    const StatusReply& reply = _replies[consumed];
    if (int32_t(now - reply.expiresAt) < 0 && !_messages->sendText(reply.key, reply.text)) break;
    ++consumed;
  }
  if (!consumed) return;
  for (int i = consumed; i < _replyCount; ++i) _replies[i - consumed] = _replies[i];
  _replyCount -= consumed;
}

bool TimerRequestApplet::tick(uint32_t now) {
  retryStatusReplies(now);
  bool wake = false;
  if (_state == State::Running && int32_t(now - _deadline) >= 0) {
    _state = State::Done;
    sendStatus(_timerSender, _timerName, "finished", now);
    _ringed = false;
    _prompt.reset();
    wake = true;
  }
  if (_automaticQueued) {
    if (_state == State::Running) sendStatus(_timerSender, _timerName, "stopped", now);
    stopAlarm();
    startCountdown(_automatic, now);
    if (_sound && _automatic.alert.volume != 0) _sound->play(sound::SoundId::MsgChime);
    _automaticQueued = false;
    _showRunning = !_open;
    _host->requestRender();
    wake = true;
  }
  return wake;
}

void TimerRequestApplet::startCountdown(const Request& request, uint32_t now) {
  _timerSender = request.key;
  memcpy(_timerName, request.prompt, sizeof(_timerName));
  _timerSound = request.alert;
  _deadline = now + request.seconds * 1000u;
  _state = State::Running;
  _prompt.reset();
  sendStatus(_timerSender, _timerName, "started", now);
}

void TimerRequestApplet::stopAlarm() {
  if (_sound && _state == State::Done && _ringed && _host->foreground() == this) _sound->stop();
  _ringed = false;
}

bool TimerRequestApplet::stopRemote(const ConvoKey& admin, uint32_t now) {
  const auto stopped = [&](const ConvoKey& sender, const char* name) {
    sendStatus(admin, name, "stopped", now);
    if (!sender.equals(admin)) sendStatus(sender, name, "stopped", now);
  };
  if (_state != State::Idle) {
    stopped(_timerSender, _timerName);
    stopAlarm();
    _state = State::Idle;
    _showRunning = false;
    _prompt.reset();
  } else if (_automaticQueued) {
    stopped(_automatic.key, _automatic.prompt);
    _automaticQueued = false;
  } else if (_count) {
    stopped(_requests[0].key, _requests[0].prompt);
    removeRequest();
  } else {
    return false;
  }
  _host->requestRender();
  return true;
}

uint32_t TimerRequestApplet::remainingSeconds(uint32_t now) const {
  if (_state != State::Running) return 0;
  const int32_t remaining = int32_t(_deadline - now);
  return remaining > 0 ? (uint32_t(remaining) + 999) / 1000 : 0;
}

int TimerRequestApplet::onRender(Canvas& c) {
  const uint32_t now = c.now();
  const char* name = _timerName;
  // TRANSLATORS: OLED max 124 px (Caption).
  const char* footer = L10N("Back: hide timer");
  uint32_t seconds = 0;
  if (_state == State::Idle) {
    if (!available()) {
      if (_host->foreground() == this) advance();
      return 0;
    }
    if (_announce && _host->foreground() == this) {
      if (_sound && _requests[0].alert.volume != 0) _sound->play(sound::SoundId::MsgChime);
      _announce = false;
    }
    name = _requests[0].prompt;
    seconds = _requests[0].seconds;
    footer = _requests[0].mode == TimerRequestMode::Required
                 // TRANSLATORS: OLED max 124 px (Caption).
                 ? L10N("OK: start")
                 // TRANSLATORS: OLED max 124 px (Caption).
                 : L10N("OK Accept / Back Dismiss");
  } else if (_state == State::Running) {
    seconds = remainingSeconds(now);
  } else {
    // TRANSLATORS: OLED max 124 px (Caption).
    footer = L10N("OK or Back: dismiss");
    if (_sound && _host->foreground() == this && !_sound->isPlaying() &&
        (!_ringed || (now - _ringStarted < 60000 && now - _lastRing >= 4000))) {
      if (!_ringed) _ringStarted = now;
      _ringed = true;
      _lastRing = now;
      _timerSound.play(*_sound, sound::clockToneId(clockService().timerToneIdx()));
    }
  }

  const int center = c.width() / 2;
  const bool scrollable = _prompt.draw(c, 2, 2, c.width() - 4, 15, name);
  if (scrollable && _state == State::Idle) {
    footer = _requests[0].mode == TimerRequestMode::Required
                 // TRANSLATORS: OLED max 124 px (Caption).
                 ? L10N("↑/↓ scroll  OK start")
                 // TRANSLATORS: OLED max 124 px (Caption).
                 : L10N("↑/↓ scroll  OK start  Back");
  }

  const auto* font = _state == State::Done ? fontSubtitle() : fontNum();
  char time[12];
  snprintf(time, sizeof(time), "%lu:%02lu", (unsigned long)(seconds / 60),
           (unsigned long)(seconds % 60));
  const char* headline = _state == State::Done ? L10N("Time's up!") : time;
  const int bottom = c.height() - c.fontHeight(fontCaption()) - 2;
  const int maxScale = bottom - 18 >= c.fontHeightScaled(font, 2) ? 2 : 1;
  const int scale = c.fitScale(font, headline, c.width() - 4, maxScale);
  const int timerY = 18 + (bottom - 18 - c.fontHeightScaled(font, scale)) / 2;
  c.drawTextScaled(font, center, timerY, headline, DisplayDriver::LIGHT,
                   scale, TextAlign::Center);
  c.drawTextEllipsized(fontCaption(), 2, bottom, c.width() - 4, footer, DisplayDriver::LIGHT);
  return _prompt.needsAnimation() ? ScrollableTextPreview::FRAME_MS : 250;
}

bool TimerRequestApplet::onInput(InputEvent ev) {
  if (_prompt.onInput(ev)) return true;
  if (_state == State::Running) {
    if (ev == InputEvent::Back) _host->pop();
    return true;
  }
  if (_state == State::Done) {
    if (ev == InputEvent::Select || ev == InputEvent::Back) {
      stopAlarm();
      _state = State::Idle;
      _prompt.reset();
      _host->pop();
    }
    return true;
  }
  if (ev == InputEvent::Back || ev == InputEvent::Cancel || ev == InputEvent::NavLeft) {
    if (available()) {
      if (_requests[0].mode == TimerRequestMode::Required) return true;
      sendStatus(_requests[0].key, _requests[0].prompt, "dismissed", _host->nowMs());
    }
    advance();
  } else if (ev == InputEvent::Select) {
    if (!available()) { advance(); return true; }
    startCountdown(_requests[0], _host->nowMs());
    removeRequest();
    _host->requestRender();
  }
  return true;
}

TimerRequestApplet& timerRequestApplet() {
  static TimerRequestApplet applet;
  return applet;
}

}  // namespace mishmesh
