#include "NavigationApplet.h"
#include "AppletChrome.h"
#include <mishmesh/core/AppletRegistry.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/ContactFormat.h>
#include <mishmesh/core/MessagesService.h>
#include <mishmesh/core/StrUtil.h>
#include <mishmesh/locale/Locale.h>

namespace mishmesh {

namespace {
constexpr auto INK = DisplayDriver::LIGHT;

const char* compassDirection(int degrees) {
  static const char* const directions[] = {
    "N", L10N_MARK("NE"), L10N_MARK("E"), L10N_MARK("SE"),
    "S", L10N_MARK("SW"), L10N_MARK("W"), L10N_MARK("NW")
  };
  return translate(directions[((degrees + 22) % 360) / 45]);
}

void drawArrow(Canvas& c, int cx, int cy, int bearing) {
  constexpr float RAD = 3.14159265358979323846f / 180.0f;
  const float s = sinf(bearing * RAD);
  const float co = cosf(bearing * RAD);
  // Draw a filled arrow in local coordinates, rotated around its centre.
  for (int forward = -10; forward <= 12; ++forward) {
    const int halfWidth = forward < 2 ? 2 : (12 - forward) * 3 / 5;
    for (int across = -halfWidth; across <= halfWidth; ++across) {
      const int x = cx + lroundf(forward * s + across * co);
      const int y = cy + lroundf(-forward * co + across * s);
      c.fillRect(x, y, 1, 1, INK);
    }
  }
}
}  // namespace

bool navigationTargetFromMessage(const ConvoKey& key, const MessageView& message, NavigationTarget& target) {
  if (key.type != 0 || message.outbound || message.kind != KIND_INBOUND || message.isRoom ||
      !parseLocationShare(message.text, target.position, &target.waypoint)) return false;
  target.sent = message.senderTime;
  target.received = message.localTime;
  return true;
}

void NavigationApplet::setTarget(const ConvoKey& key, const char* name, const NavigationTarget& target) {
  _course.reset();
  _approach.reset();
  _hasTarget = _targetVisible = true;
  _key = key;
  copyStr(_name, sizeof(_name), name);
  _target = target;
}

bool NavigationApplet::updateLiveTarget(const ConvoKey& key, const char* text, uint32_t sent, uint32_t received) {
  GpsPosition position;
  if (!_hasTarget || _target.waypoint || !_key.equals(key) ||
      !text || strncmp(text, "[LOC]", 5) != 0 || !parseLocationShare(text, position)) return false;
  // Match the wire tag only. A regular message quoting a share, or a newly
  // sent meetup point, should leave the current guidance in place.
  if (sent <= _target.sent) return true;
  if (_target.position.lat != position.lat || _target.position.lon != position.lon)
    _approach.reset();
  _target = {position, sent, received, false};
  return true;
}

void NavigationApplet::onStart(AppletContext& ctx) {
  _app = ctx.app;
  _messages = ctx.messages;
}

int NavigationApplet::onRender(Canvas& c) {
  // Reapply the message store's visibility filter if Child mode was switched
  // on remotely while this screen was open.
  _targetVisible = _hasTarget && _messages && _messages->messageCount(_key) > 0;
  const char* title = _targetVisible ? _name : L10N("GPS location");
  const int top = drawTopBar(c, _bar, title, _app, c.width()) + 1;
  const int height = c.height() - top;
  const auto drawStatus = [&](const char* text) {
    c.drawTextCentered(fontBody(), 0, top, c.width(), height, text, INK);
  };

  if (_hasTarget && !_targetVisible) {
    drawStatus(L10N("Location unavailable"));
    return 1000;
  }
  if (!_app || !_app->gpsEnabled()) {
    _course.reset();
    _approach.reset();
    drawStatus(L10N("GPS - off"));
    return 1000;
  }
  const GpsDetails details = _app->currentGpsDetails();
  char satellites[12];
  formatGpsSatellites(satellites, sizeof(satellites), details.satellites);
  GpsPosition own;
  if (!_app->currentGpsPosition(own.lat, own.lon) || !validGpsPosition(own)) {
    _approach.reset();
    if (*satellites) {
      const int captionHeight = c.lineHeight(fontCaption());
      c.drawTextCentered(fontBody(), 0, top, c.width(), height - captionHeight,
                         L10N("GPS - searching"), INK);
      c.drawTextCentered(fontCaption(), 0, c.height() - captionHeight, c.width(),
                         captionHeight, satellites, INK);
    } else {
      drawStatus(L10N("GPS - searching"));
    }
    return 1000;
  }

  if (!_hasTarget) {
    char location[28];
    formatGpsCoordinates(location, sizeof(location), own);
    const auto* font = c.textWidth(fontBody(), location) <= c.width() ? fontBody() : fontCaption();
    const bool showAltitude = details.altitudeMm != INT32_MIN;
    const double speedKmh = details.speedMilliKnots * 0.001852;
    const bool showMotion = speedKmh >= 1.0;   // ignore stationary GPS drift
    const int rows = 1 + showAltitude + showMotion + (*satellites != 0);
    const int naturalStep = c.lineHeight(fontBody()) + 3;
    const int step = height / rows < naturalStep ? height / rows : naturalStep;
    int y = top + (height - step * rows) / 2;
    const int center = c.width() / 2;
    c.drawText(font, center, y, location, INK, TextAlign::Center);
    y += step;
    char detail[36];
    if (showAltitude) {
      snprintf(detail, sizeof(detail), "%s %.0f m", L10N("Altitude"), details.altitudeMm / 1000.0);
      c.drawText(fontBody(), center, y, detail, INK, TextAlign::Center);
      y += step;
    }
    if (showMotion) {
      if (details.courseMilliDegrees >= 0 && details.courseMilliDegrees <= 360000) {
        const int degrees = ((details.courseMilliDegrees + 500) / 1000) % 360;
        snprintf(detail, sizeof(detail), "%.1f km/h  %s %d°", speedKmh, compassDirection(degrees), degrees);
      } else {
        snprintf(detail, sizeof(detail), "%.1f km/h", speedKmh);
      }
      c.drawText(fontBody(), center, y, detail, INK, TextAlign::Center);
      y += step;
    }
    if (*satellites) c.drawText(fontCaption(), center, y, satellites, INK, TextAlign::Center);
    return 1000;
  }

  own = _course.sample(own, c.now());
  const float distance = navigationDistanceKm(own, _target.position);
  const unsigned etaMinutes = _approach.sample(distance * 1000.0f, c.now());
  const int course = _course.bearing();
  const int leftWidth = c.width() * 5 / 8;
  const int leftCenter = leftWidth / 2;
  const int footer = c.height() - c.lineHeight(fontCaption());
  const int body = footer - top - 2;
  const int center = _approach.nearby() ? c.width() / 2 : leftCenter;
  char value[40];
  if (distance < 1.0f) snprintf(value, sizeof(value), "%u m", (unsigned)lroundf(distance * 1000));
  else snprintf(value, sizeof(value), "%.1f km", (double)distance);
  c.drawText(fontSubtitle(), center, top + body / 10, value, INK, TextAlign::Center);

  const char* status;
  if (_approach.nearby()) {
    status = L10N("You're close");
  } else if (course < 0) {
    // TRANSLATORS: OLED max 76 px (Caption)
    status = L10N("Walk a little");
  } else {
    const int targetBearing = navigationBearing(own, _target.position);
    const int turn = navigationTurn(targetBearing, course);
    // Like Solo's turn dial, point straight ahead when the goal is nearly aligned.
    drawArrow(c, (leftWidth + c.width()) / 2, top + body / 2, abs(turn) <= 10 ? 0 : turn);
    // TRANSLATORS: OLED max 76 px (Caption)
    status = L10N("Follow arrow");
  }
  const int statusY = top + body / 2;
  c.drawText(fontCaption(), center, statusY, status, INK, TextAlign::Center);
  if (course >= 0 && etaMinutes) {
    snprintf(value, sizeof(value), "~%u min", etaMinutes);
    c.drawText(fontCaption(), leftCenter, statusY + c.lineHeight(fontCaption()), value, INK, TextAlign::Center);
  }

  const uint32_t now = _app->epochSeconds();
  const char* ageText = L10N("Age unknown");
  if (_target.received && now >= _target.received) {
    char age[12];
    contactFormatAge(now - _target.received, age, sizeof(age));
    snprintf(value, sizeof(value), L10N("Received %s ago"), age);
    ageText = value;
  }
  const auto* caption = fontCaption();
  const int satelliteWidth = *satellites ? c.textWidth(caption, satellites) + 4 : 0;
  c.drawTextEllipsized(caption, 2, footer, c.width() - 4 - satelliteWidth, ageText, INK);
  if (*satellites) c.drawText(caption, c.width() - 2, footer, satellites, INK, TextAlign::Right);
  return 1000;
}

NavigationApplet& navigationApplet() {
  static NavigationApplet applet;
  return applet;
}

MISHMESH_REGISTER_APPLET_ICON(&navigationApplet(), Placement::AppMenu, L10N_MARK("GPS location"), 8, Icon::Gps);

}  // namespace mishmesh
