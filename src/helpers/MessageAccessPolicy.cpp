#include "MessageAccessPolicy.h"
#include <Utils.h>
#include <string.h>
#include <stddef.h>

namespace {
const uint8_t MAGIC[4] = {'M', 'A', 'P', MessageAccessPolicy::FORMAT_VERSION};
bool validPin(const char* pin) {
  if (!pin || strlen(pin) != 6) return false;
  for (int i = 0; i < 6; ++i) if (pin[i] < '0' || pin[i] > '9') return false;
  return true;
}
void checksum(const MessageAccessPolicy::Record& r, uint8_t* out) {
  using Record = MessageAccessPolicy::Record;
  size_t length = offsetof(Record, checksum);
  if (r.magic[3] == 1) length = offsetof(Record, remoteTimestamps);
  if (r.magic[3] == 2) length = offsetof(Record, remoteTimestamps) + sizeof(uint32_t);
  mesh::Utils::sha256(out, 32, reinterpret_cast<const uint8_t*>(&r),
                      length);
}

uint32_t adminBit(int index) { return uint32_t{1} << index; }
}

void MessageAccessPolicy::begin(Storage* storage, mesh::RNG* rng, uint32_t now) {
  _storage = storage; _rng = rng;
  _configured = _fault = _unlocked = false;
  memset(&_record, 0, sizeof(_record));
  int result = storage ? storage->loadAccessPolicy(_record) : -1;
  if (result != 0) {
    const uint8_t version = _record.magic[3];
    const int legacyAdmin = _record.reserved[0];
    const int count = _record.count;
    uint8_t hash[32]; checksum(_record, hash);
    _fault = result != 1 || memcmp(_record.magic, MAGIC, 3) != 0 ||
             (version != 1 && version != 2 && version != FORMAT_VERSION) ||
             (version == 1 && legacyAdmin) || (version == 2 && legacyAdmin > count) ||
             _record.enabled > 1 || count > MAX_ALLOWED ||
             (version == FORMAT_VERSION && count < MAX_ALLOWED && (_record.adminMask >> count)) ||
             memcmp(hash, _record.checksum, 32) != 0;
    if (!_fault && version < FORMAT_VERSION) {
      // V2 stored one one-based Admin index and a shared timestamp.
      const uint32_t timestamp = version == 2 ? _record.remoteTimestamps[0] : 0;
      memset(_record.remoteTimestamps, 0, sizeof(_record.remoteTimestamps));
      _record.adminMask = 0;
      if (legacyAdmin) {
        _record.adminMask = adminBit(legacyAdmin - 1);
        _record.remoteTimestamps[legacyAdmin - 1] = timestamp;
      }
      _record.reserved[0] = 0;
    }
    _configured = true;
  }
  // A reboot cannot bypass the retry delay.
  _attemptAt = now + (_configured ? 30000 : 0);
  ++_revision;
}

int MessageAccessPolicy::indexOf(const uint8_t* key) const {
  if (_fault || !key) return -1;
  for (int i = 0; i < _record.count; ++i)
    if (memcmp(key, _record.keys[i], 32) == 0) return i;
  return -1;
}

bool MessageAccessPolicy::contains(const uint8_t* key) const { return indexOf(key) >= 0; }

bool MessageAccessPolicy::unlocked(uint32_t now) const {
  return !_fault && _unlocked && int32_t(_unlockUntil - now) > 0;
}
uint32_t MessageAccessPolicy::waitSeconds(uint32_t now) const {
  int32_t remaining = int32_t(_attemptAt - now);
  return remaining > 0 ? (uint32_t(remaining) + 999) / 1000 : 0;
}
bool MessageAccessPolicy::unlock(const char* pin, uint32_t now) {
  if (!_configured || _fault || waitSeconds(now) || !validPin(pin)) return false;
  _unlocked = false;
  uint8_t hash[32];
  mesh::Utils::sha256(hash, 32, _record.salt, 16, reinterpret_cast<const uint8_t*>(pin), 6);
  uint8_t diff = 0;
  for (int i = 0; i < 32; ++i) diff |= hash[i] ^ _record.pinHash[i];
  memset(hash, 0, sizeof(hash));
  if (diff) {
    _attemptAt = now + 30000;
    return false;
  }
  _unlocked = true;
  _unlockUntil = now + 120000;
  return true;
}
bool MessageAccessPolicy::commit(Record& next, bool notify) {
  memcpy(next.magic, MAGIC, sizeof(MAGIC));
  checksum(next, next.checksum);
  if (!_storage || !_storage->saveAccessPolicy(next)) return false;
  _record = next;
  _configured = true;
  ++_revision;
  if (notify) _storage->accessPolicyChanged();
  return true;
}
bool MessageAccessPolicy::setPin(const char* pin, uint32_t now) {
  if (_fault || !validPin(pin) || !_rng || (_configured && !unlocked(now))) return false;
  Record next = _record;
  memcpy(next.magic, MAGIC, 4);
  if (!_configured) next.enabled = 1;
  _rng->random(next.salt, sizeof(next.salt));
  mesh::Utils::sha256(next.pinHash, 32, next.salt, 16,
                      reinterpret_cast<const uint8_t*>(pin), 6);
  if (!commit(next)) return false;
  _unlocked = true;
  _unlockUntil = now + 120000;
  return true;
}
bool MessageAccessPolicy::setRestricted(bool enabled, uint32_t now) {
  if (!unlocked(now)) return false;
  Record next = _record;
  next.enabled = enabled;
  return commit(next);
}
bool MessageAccessPolicy::setAllowed(const uint8_t* key, bool allowed, uint32_t now) {
  if (!unlocked(now) || !key) return false;
  Record next = _record;
  const int i = indexOf(key);
  if (allowed) {
    if (i >= 0) return true;
    if (next.count == MAX_ALLOWED) return false;
    next.remoteTimestamps[next.count] = 0;
    memcpy(next.keys[next.count++], key, 32);
  } else {
    if (i < 0) return true;
    const uint32_t below = adminBit(i) - 1;
    next.adminMask = (next.adminMask & below) | ((next.adminMask >> 1) & ~below);
    --next.count;
    memmove(next.keys[i], next.keys[i + 1], (next.count - i) * 32);
    memmove(next.remoteTimestamps + i, next.remoteTimestamps + i + 1,
            (next.count - i) * sizeof(uint32_t));
    memset(next.keys[next.count], 0, 32);
    next.remoteTimestamps[next.count] = 0;
  }
  return commit(next);
}

bool MessageAccessPolicy::isRemoteParent(const uint8_t* key) const {
  const int index = indexOf(key);
  return index >= 0 && (_record.adminMask & adminBit(index));
}

bool MessageAccessPolicy::toggleRemoteParent(int index, uint32_t now) {
  if (!unlocked(now) || !keyAt(index)) return false;
  Record next = _record;
  next.adminMask ^= adminBit(index);
  return commit(next);
}

MessageAccessPolicy::RemoteResult MessageAccessPolicy::checkRemoteCommand(
    int index, uint32_t timestamp) const {
  if (index < 0 || !(_record.adminMask & adminBit(index))) return RemoteResult::Denied;
  const uint32_t last = _record.remoteTimestamps[index];
  if (!timestamp || timestamp < last) return RemoteResult::Stale;
  if (timestamp == last) return RemoteResult::Duplicate;
  return RemoteResult::Accepted;
}

MessageAccessPolicy::RemoteResult MessageAccessPolicy::applyRemote(
    const uint8_t* key, bool restricted, uint32_t timestamp) {
  const int index = indexOf(key);
  const auto result = checkRemoteCommand(index, timestamp);
  if (result != RemoteResult::Accepted) return result;
  Record next = _record;
  next.enabled = restricted;
  next.remoteTimestamps[index] = timestamp;
  if (!commit(next)) return RemoteResult::SaveFailed;
  lock();
  return RemoteResult::Accepted;
}

MessageAccessPolicy::RemoteResult MessageAccessPolicy::claimRemoteCommand(
    const uint8_t* key, uint32_t timestamp) {
  const int index = indexOf(key);
  const auto result = checkRemoteCommand(index, timestamp);
  if (result != RemoteResult::Accepted) return result;
  Record next = _record;
  next.remoteTimestamps[index] = timestamp;
  return commit(next, false) ? RemoteResult::Accepted : RemoteResult::SaveFailed;
}
