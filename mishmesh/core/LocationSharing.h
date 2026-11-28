#pragma once

#include <mishmesh/core/AppletStorage.h>
#include <mishmesh/core/ContactNavigation.h>

namespace mishmesh {

// Solo's interval choices, with a RAM-only live session so a reboot cannot
// restart the session clock or silently resume private tracking.
class LocationSharing {
public:
  enum Setting { Advert, Duration, Movement, Interval, Heartbeat, SettingCount };
  struct Options { const uint16_t* values; uint8_t count; };
  static Options options(Setting setting) {
    static constexpr uint16_t advert[] = {0, 30, 60, 120, 300, 600, 1800, 3600};
    static constexpr uint16_t duration[] = {1, 2, 4, 8, 12};
    static constexpr uint16_t movement[] = {50, 100, 250, 500};
    static constexpr uint16_t interval[] = {30, 60, 120, 300};
    static constexpr uint16_t heartbeat[] = {0, 300, 900};
    static constexpr Options choices[] = {
      {advert, 8}, {duration, 5}, {movement, 4}, {interval, 4}, {heartbeat, 3}
    };
    return choices[setting];
  }

  void begin(AppletStorage& storage, uint32_t now) {
    _storage = &storage;
    Record saved{};
    if (storage.load("locshare", reinterpret_cast<uint8_t*>(&saved), sizeof(saved)) == sizeof(saved) &&
        saved.version == 1) {
      for (unsigned i = 0; i < SettingCount; ++i) {
        if (saved.index[i] >= options(static_cast<Setting>(i)).count) return;
      }
      _config = saved;
      _advertAt = now;
    }
  }

  uint16_t setting(Setting field) const { return options(field).values[_config.index[field]]; }
  bool cycle(Setting field, int direction, uint32_t now) {
    Record next = _config;
    const int count = options(field).count;
    next.index[field] = (next.index[field] + count + direction) % count;
    if (!save(next)) return false;
    if (field == Advert) _advertAt = now;
    return true;
  }
  const uint8_t* recipient() const { return _config.key; }
  bool selectRecipient(const uint8_t* key) {
    if (memcmp(key, recipient(), sizeof(_config.key)) == 0) return true;
    Record next = _config;
    memcpy(next.key, key, sizeof(next.key));
    if (!save(next)) return false;
    stop();
    return true;
  }

  bool advertDue(uint32_t now) {
    const uint32_t interval = setting(Advert) * 1000UL;
    if (!interval || now - _advertAt < interval) return false;
    _advertAt = now;
    return true;
  }

  void start(uint32_t now) {
    _active = true;
    _sent = false;
    _startedAt = now;
    _length = setting(Duration) * 3600000UL;
    _checkAt = now;
  }
  void stop() { _active = false; }
  bool active() const { return _active; }
  uint32_t remainingSeconds(uint32_t now) const {
    const uint32_t elapsed = now - _startedAt;
    return _active && elapsed < _length ? (_length - elapsed + 999) / 1000 : 0;
  }
  bool checkLiveShare(uint32_t now) {
    if (!remainingSeconds(now)) stop();
    if (!_active || static_cast<int32_t>(now - _checkAt) < 0) return false;
    _checkAt = now + 2000;
    return true;
  }
  bool shouldSend(GpsPosition position, uint32_t now) const {
    if (!validGpsPosition(position)) return false;
    if (!_sent) return true;
    const uint32_t elapsed = now - _sentAt;
    if (elapsed < setting(Interval) * 1000UL) return false;
    const uint32_t heartbeat = setting(Heartbeat) * 1000UL;
    if (heartbeat && elapsed >= heartbeat) return true;
    return navigationDistanceKm(_last, position) * 1000.0f >= setting(Movement);
  }
  void sent(GpsPosition position, uint32_t now) {
    _sent = true;
    _last = position;
    _sentAt = now;
  }

private:
  struct Record {
    uint8_t version = 1;
    uint8_t index[SettingCount] = {};
    uint8_t key[32] = {};
  } _config;
  bool save(const Record& next) {
    if (!_storage || !_storage->save("locshare", reinterpret_cast<const uint8_t*>(&next), sizeof(next)))
      return false;
    _config = next;
    return true;
  }

  AppletStorage* _storage = nullptr;
  GpsPosition _last{};
  bool _active = false, _sent = false;
  uint32_t _advertAt = 0, _startedAt = 0, _length = 0, _checkAt = 0, _sentAt = 0;
};

}  // namespace mishmesh
