#pragma once

#include <mishmesh/core/LocationSharing.h>

namespace mishmesh {
namespace remote {

struct ShareRequest {
  enum Action { Status, Configure, PublicGps, Start, Stop } action = Status;
  LocationSharing::Setting field = LocationSharing::Advert;
  uint16_t value = 0;
};

inline bool parseShareRequest(const char* text, ShareRequest& request) {
  using Share = LocationSharing;
  constexpr const char* space = " \t\r\n";
  text += strspn(text, space);
  const size_t operationSize = strcspn(text, space);
  const char* argument = text + operationSize;
  argument += strspn(argument, space);
  const size_t argumentSize = strcspn(argument, space);
  const char* end = argument + argumentSize;
  if (end[strspn(end, space)]) return false;
  const auto isOperation = [&](const char* word) {
    return strlen(word) == operationSize && strncmp(text, word, operationSize) == 0;
  };
  const auto isArgument = [&](const char* word) {
    return strlen(word) == argumentSize && strncmp(argument, word, argumentSize) == 0;
  };

  request = {};
  if (!operationSize || isOperation("status")) return !argumentSize;
  if (isOperation("public")) {
    request.action = ShareRequest::PublicGps;
    request.value = isArgument("on");
    return request.value || isArgument("off");
  }
  if (isOperation("live")) {
    if (isArgument("off")) {
      request.action = ShareRequest::Stop;
      return true;
    }
    request.action = ShareRequest::Start;
    request.field = Share::Duration;
    if (isArgument("on")) return true;
  } else {
    request.action = ShareRequest::Configure;
    static const char* const names[] = {"advert", "duration", "movement", "interval", "heartbeat"};
    static_assert(sizeof(names) / sizeof(names[0]) == Share::SettingCount, "Share setting names must match");
    unsigned field = 0;
    while (field < Share::SettingCount && !isOperation(names[field])) ++field;
    if (field == Share::SettingCount) return false;
    request.field = static_cast<Share::Setting>(field);
    if (isArgument("off")) return Share::optionIndex(request.field, 0) >= 0;
  }

  uint32_t value = 0;
  const char* digit = argument;
  for (; digit < end && *digit >= '0' && *digit <= '9'; ++digit) {
    value = value * 10 + (*digit - '0');
    if (value > 3600) return false;
  }
  if (digit == argument || end - digit != 1 || !value) return false;
  switch (request.field) {
    case Share::Duration: if (*digit != 'h') return false; break;
    case Share::Movement: if (*digit != 'm') return false; break;
    default:
      if (*digit == 'h') value *= 3600;
      else if (*digit == 'm') value *= 60;
      else if (*digit != 's') return false;
      break;
  }
  if (value > 3600 || Share::optionIndex(request.field, value) < 0) return false;
  request.value = value;
  return true;
}

}  // namespace remote
}  // namespace mishmesh
