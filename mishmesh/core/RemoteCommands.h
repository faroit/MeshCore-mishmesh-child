#pragma once

namespace mishmesh {
namespace remote {

enum Command { Child, Parent, Pin, Timezone, Preset, Name, Retry, Gps, Sound, Brightness, Alarm, Timer, Time, Share, Help, Count };

struct CommandHelp {
  const char* name;
  const char* usage;
};

constexpr CommandHelp commands[] = {
  {"!child",  "!child on|off"},
  {"!parent", "!parent lock|unlock"},
  {"!pin",    "!pin <old PIN> <new PIN> (6 digits each)"},
  {"!tz",     "!tz <UTC offset in minutes> (e.g. +60)"},
  {"!preset", "!preset <1-10> [reply text] (omit text to remove)"},
  {"!name",   "!name <name to show on the pager>"},
  {"!retry",  "!retry on|off"},
  {"!gps",    "!gps on|off"},
  {"!sound",  "!sound low|mid|high|mute"},
  {"!brightness", "!brightness low|mid|high"},
  {"!alarm",  "!alarm HH:MM [days] or !alarm days <days>\n"
              "!alarm off or !alarm status\n"
              "Days: daily, weekdays, weekends, or mon,wed,fri."},
  {"!timer",  "!timer stop\n%%%Please come in | 5m (start immediately)"},
  {"!time",   "!time (read the pager clock)"},
  {"!share",  "!share status\n!share live on|<hours>h|off\n!share advert <time>|off\n!share public on|off\n"
              "!share duration|movement|interval|heartbeat <value>"},
  {"!help",   "!help [command] (e.g. !help alarm)"},
};

static_assert(sizeof(commands) / sizeof(commands[0]) == Count, "Every remote command needs help text");

}  // namespace remote
}  // namespace mishmesh
