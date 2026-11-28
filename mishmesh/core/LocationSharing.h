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
  static int optionIndex(Setting field, uint16_t value) {
    const auto choices = options(field);
    for (uint8_t i = 0; i < choices.count; ++i)
      if (choices.values[i] == value) return i;
    return -1;
  }
  bool set(Setting field, uint16_t value, uint32_t now) {
    const int index = optionIndex(field, value);
    return index >= 0 && setIndex(field, index, now);
  }
  bool cycle(Setting field, int direction, uint32_t now) {
    const int count = options(field).count;
    return setIndex(field, (_config.index[field] + count + direction) % count, now);
  }
  const uint8_t* recipient() const { return _config.key; }
  const uint8_t* activeRecipient() const { return _remote ? _remoteKey : _config.key; }
  bool remoteSession() const { return _active && _remote; }
  bool selectRecipient(const uint8_t* key) {
    const bool changedActiveRecipient = memcmp(key, activeRecipient(), sizeof(_config.key)) != 0;
    if (memcmp(key, recipient(), sizeof(_config.key)) != 0) {
      Record next = _config;
      memcpy(next.key, key, sizeof(next.key));
      if (!save(next)) return false;
    }
    if (changedActiveRecipient) stop();
    return true;
  }

  bool advertDue(uint32_t now) {
    const uint32_t interval = setting(Advert) * 1000UL;
    if (!interval || now - _advertAt < interval) return false;
    _advertAt = now;
    return true;
  }

  void start(uint32_t now) {
    startSession(setting(Duration), now);
    _remote = false;
  }
  bool startRemote(const uint8_t* key, uint16_t hours, uint32_t now) {
    if (optionIndex(Duration, hours) < 0) return false;
    if (remainingSeconds(now) && memcmp(key, activeRecipient(), sizeof(_remoteKey)) != 0) return false;
    memcpy(_remoteKey, key, sizeof(_remoteKey));
    startSession(hours, now);
    _remote = true;
    return true;
  }
  void stop() { _active = _remote = false; }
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
  void startSession(uint16_t hours, uint32_t now) {
    _active = true;
    _sent = false;
    _startedAt = now;
    _length = hours * 3600000UL;
    _checkAt = now;
  }
  bool setIndex(Setting field, uint8_t index, uint32_t now) {
    if (_config.index[field] == index) return true;
    Record next = _config;
    next.index[field] = index;
    if (!save(next)) return false;
    if (field == Advert) _advertAt = now;
    return true;
  }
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
  uint8_t _remoteKey[32] = {};
  bool _active = false, _sent = false, _remote = false;
  uint32_t _advertAt = 0, _startedAt = 0, _length = 0, _checkAt = 0, _sentAt = 0;
};

}  // namespace mishmesh
