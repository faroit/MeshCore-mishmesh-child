#pragma once

// Bearing and GPS course estimation adapted from MeshCore Solo (3178b436).
// Copyright (c) 2025 Scott Powell / rippleradios.com. MIT, see /license.txt.
// https://github.com/MarekZegare4/MeshCore-Solo

#include <mishmesh/core/Geo.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace mishmesh {

struct GpsPosition {
  int32_t lat, lon;   // degrees * 1e6, matching the MeshCore GPS provider
};

inline bool validGpsPosition(GpsPosition p) {
  return p.lat >= -90000000 && p.lat <= 90000000 &&
         p.lon >= -180000000 && p.lon <= 180000000;
}

inline bool parseLocationShare(const char* text, GpsPosition& out, bool* waypoint = nullptr) {
  if (!text) return false;
  // Solo shares can have a prefix or a trailing name. The coordinates must
  // immediately follow the tag so a malformed first pair can't select another.
  const char* tag = strstr(text, "[LOC]");
  const char* way = strstr(text, "[WAY]");
  const bool fixed = way && (!tag || way < tag);
  if (fixed) tag = way;
  auto parseCoordinate = [](const char*& p, double max, double& value, bool& decimal) {
    while (*p == ' ') ++p;
    const char* start = p;
    if (*p == '-' || *p == '+') ++p;
    const char* digits = p;
    while (isdigit(static_cast<unsigned char>(*p))) ++p;
    bool hasDigits = p != digits;
    if (*p == '.') {
      decimal = true;
      digits = ++p;
      while (isdigit(static_cast<unsigned char>(*p))) ++p;
      hasDigits = hasDigits || p != digits;
    }
    if (!hasDigits) return false;
    char* end = nullptr;
    value = strtod(start, &end);
    return end == p && value >= -max && value <= max;
  };
  const char* p = tag ? tag + 5 : text;
  if (!tag) while (isspace(static_cast<unsigned char>(*p))) ++p;
  double lat, lon;
  bool latDecimal = false, lonDecimal = false;
  if (!parseCoordinate(p, 90, lat, latDecimal)) return false;
  while (*p == ' ') ++p;
  if (*p != ',') return false;
  ++p;
  if (!parseCoordinate(p, 180, lon, lonDecimal)) return false;
  if (tag) {
    if ((!latDecimal && !lonDecimal) || (*p && !isspace(static_cast<unsigned char>(*p)))) return false;
  } else {
    // Untagged shares occupy the whole message and use two decimal values.
    while (isspace(static_cast<unsigned char>(*p))) ++p;
    if (!latDecimal || !lonDecimal || *p) return false;
  }
  out = {static_cast<int32_t>(lround(lat * 1e6)), static_cast<int32_t>(lround(lon * 1e6))};
  if (waypoint) *waypoint = fixed;
  return true;
}

inline void formatLocationShare(char* out, size_t size, GpsPosition p) {
  snprintf(out, size, "[LOC]%.5f,%.5f", p.lat / 1e6, p.lon / 1e6);
}

inline void formatGpsCoordinates(char* out, size_t size, GpsPosition p) {
  snprintf(out, size, "%.6f, %.6f", p.lat / 1e6, p.lon / 1e6);
}

inline void formatGpsSatellites(char* out, size_t size, int satellites) {
  if (!size) return;
  if (satellites < 0) out[0] = 0;
  else snprintf(out, size, "%u sat", unsigned(satellites));
}

inline float navigationDistanceKm(GpsPosition from, GpsPosition to) {
  return geoDistanceKm(from.lat, from.lon, to.lat, to.lon);
}

inline int navigationBearing(GpsPosition from, GpsPosition to) {
  constexpr float radiansPerDegree = 3.14159265358979323846f / 180.0f;
  const float lat1 = from.lat * (1e-6f * radiansPerDegree);
  const float lat2 = to.lat * (1e-6f * radiansPerDegree);
  const float dLat = (to.lat - from.lat) * (1e-6f * radiansPerDegree);
  const float dLon = (to.lon - from.lon) * (1e-6f * radiansPerDegree);
  // Half-angle form avoids cancellation when the two fixes are close together.
  const float s = sinf(dLon / 2);
  const float angle = atan2f(sinf(dLon) * cosf(lat2),
                            sinf(dLat) + 2 * sinf(lat1) * cosf(lat2) * s * s);
  return (static_cast<int>(lroundf(angle / radiansPerDegree)) + 360) % 360;
}

// Solo's closing-speed ETA, sampled over roughly 15 seconds. Avoid showing
// an estimate from GPS jitter, when walking away, or just after a target moves.
class NavigationApproach {
  struct Sample { float metres; uint32_t ms; };
  static constexpr unsigned CAPACITY = 4;
  Sample _samples[CAPACITY];
  unsigned _next = 0;
  unsigned _count = 0;
  bool _nearby = false;

public:
  void reset() { _next = _count = 0; _nearby = false; }
  bool nearby() const { return _nearby; }

  unsigned sample(float metres, uint32_t now) {
    _nearby = metres <= (_nearby ? 40.0f : 25.0f);
    if (_count && now - _samples[(_next + CAPACITY - 1) % CAPACITY].ms > 15000)
      _next = _count = 0;

    unsigned minutes = 0;
    for (unsigned i = _count; i > 0 && !_nearby; --i) {
      const Sample& past = _samples[(_next + CAPACITY - i) % CAPACITY];
      const uint32_t elapsed = now - past.ms;
      if (elapsed > 20000) continue;
      if (elapsed < 10000) break;
      const float progress = past.metres - metres;
      const float speed = progress * 1000.0f / elapsed;
      if (progress >= 5.0f && speed >= 0.4f && speed <= 50.0f)
        minutes = static_cast<unsigned>(ceilf(metres / (speed * 60.0f)));
      break;
    }

    if (!_count || now - _samples[(_next + CAPACITY - 1) % CAPACITY].ms >= 5000) {
      _samples[_next] = {metres, now};
      _next = (_next + 1) % CAPACITY;
      if (_count < CAPACITY) ++_count;
    }
    return minutes <= 120 ? minutes : 0;
  }
};

inline int navigationTurn(int target, int course) {
  return (target - course + 540) % 360 - 180;
}

// A rolling window of GPS fixes gives both a stable position for the target
// bearing and a course over the shortest consistent stretch of at least 12 m.
class NavigationCourse {
  static constexpr unsigned CAPACITY = 30;
  struct Fix { GpsPosition pos; uint32_t ms; };
  Fix _fixes[CAPACITY];
  unsigned _next = 0;
  unsigned _count = 0;
  int _bearing = -1;

  const Fix& previous(unsigned back) const {
    return _fixes[(_next + CAPACITY - 1 - back) % CAPACITY];
  }

  static int32_t longitudeDelta(int32_t a, int32_t b) {
    const int32_t delta = b - a;
    if (delta > 180000000) return delta - 360000000;
    if (delta < -180000000) return delta + 360000000;
    return delta;
  }

  static bool onTheWay(GpsPosition from, GpsPosition middle, GpsPosition to) {
    constexpr float microDegreesToRadians = 3.14159265358979323846f / 180e6f;
    const float scale = cosf(from.lat * microDegreesToRadians);
    const float dx = longitudeDelta(from.lon, to.lon) * scale;
    const float dy = to.lat - from.lat;
    const float mx = longitudeDelta(from.lon, middle.lon) * scale;
    const float my = middle.lat - from.lat;
    const float progress = (mx * dx + my * dy) / (dx * dx + dy * dy);
    return progress >= 0.25f && progress <= 0.75f;
  }

  // A short, weighted average reduces target-arrow jitter without making the
  // position lag more than a few fixes behind a turn.
  GpsPosition position() const {
    const auto latest = previous(0).pos;
    int32_t lat = 0, lon = 0;
    int weight = 0;
    for (unsigned i = 0; i < _count && i < 3; ++i) {
      const auto& point = previous(i).pos;
      const int w = 3 - i;
      lat += (point.lat - latest.lat) * w;
      lon += longitudeDelta(latest.lon, point.lon) * w;
      weight += w;
    }
    lon = latest.lon + lon / weight;
    if (lon > 180000000) lon -= 360000000;
    if (lon < -180000000) lon += 360000000;
    return {latest.lat + lat / weight, lon};
  }

public:
  void reset() { _next = _count = 0; _bearing = -1; }
  int bearing() const { return _bearing; }

  GpsPosition sample(GpsPosition fix, uint32_t now) {
    if (_count) {
      const Fix& last = previous(0);
      const uint32_t elapsed = now - last.ms;
      if (elapsed < 1000) return position();
      // Drop old positions after a fix gap, retaining the last reliable
      // heading until new movement establishes another.
      if (elapsed > 15000) _next = _count = 0;
      else if (navigationDistanceKm(last.pos, fix) * 1e6f > 50.0f * elapsed) return position();
    }
    _fixes[_next] = {fix, now};
    _next = (_next + 1) % CAPACITY;
    if (_count < CAPACITY) ++_count;

    for (unsigned i = 2; i < _count; ++i) {
      const GpsPosition start = previous(i).pos;
      if (navigationDistanceKm(start, fix) < 0.012f) continue;
      if (!onTheWay(start, previous(i / 2).pos, fix)) break;
      const int next = navigationBearing(start, fix);
      const int turn = _bearing < 0 ? 0 : navigationTurn(next, _bearing);
      // Respond to real turns promptly, damping smaller heading fluctuations.
      _bearing = _bearing < 0 || abs(turn) >= 45 ? next : (_bearing + turn / 2 + 360) % 360;
      break;
    }
    return position();
  }
};

}  // namespace mishmesh
