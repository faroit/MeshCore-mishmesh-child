#include <mishmesh/locale/Locale.h>
#include <mishmesh/core/WorldClock.h>
#include <mishmesh/core/TimeFormat.h>

namespace mishmesh {

// Append-only (see header). Names kept short for a 128px row.
static const WorldCity kCities[] = {
  { "UTC",          0,    DST_NONE },
  { L10N_MARK("London"),       0,    DST_EU },
  { L10N_MARK("Lisbon"),       0,    DST_EU },
  { L10N_MARK("Reykjavik"),    0,    DST_NONE },
  { L10N_MARK("Paris"),        60,   DST_EU },
  { L10N_MARK("Berlin"),       60,   DST_EU },
  { L10N_MARK("Madrid"),       60,   DST_EU },
  { L10N_MARK("Rome"),         60,   DST_EU },
  { L10N_MARK("Amsterdam"),    60,   DST_EU },
  { L10N_MARK("Stockholm"),    60,   DST_EU },
  { L10N_MARK("Warsaw"),       60,   DST_EU },
  { L10N_MARK("Lagos"),        60,   DST_NONE },
  { L10N_MARK("Athens"),       120,  DST_EU },
  { L10N_MARK("Helsinki"),     120,  DST_EU },
  { L10N_MARK("Kyiv"),         120,  DST_EU },
  { L10N_MARK("Cairo"),        120,  DST_EG },
  { L10N_MARK("Johannesburg"), 120,  DST_NONE },
  { L10N_MARK("Istanbul"),     180,  DST_NONE },
  { L10N_MARK("Moscow"),       180,  DST_NONE },
  { L10N_MARK("Nairobi"),      180,  DST_NONE },
  { L10N_MARK("Tehran"),       210,  DST_NONE },
  { L10N_MARK("Dubai"),        240,  DST_NONE },
  { L10N_MARK("Karachi"),      300,  DST_NONE },
  { L10N_MARK("Delhi"),        330,  DST_NONE },
  { L10N_MARK("Kathmandu"),    345,  DST_NONE },
  { L10N_MARK("Dhaka"),        360,  DST_NONE },
  { L10N_MARK("Yangon"),       390,  DST_NONE },
  { L10N_MARK("Bangkok"),      420,  DST_NONE },
  { L10N_MARK("Jakarta"),      420,  DST_NONE },
  { L10N_MARK("Singapore"),    480,  DST_NONE },
  { L10N_MARK("Hong Kong"),    480,  DST_NONE },
  { L10N_MARK("Beijing"),      480,  DST_NONE },
  { L10N_MARK("Taipei"),       480,  DST_NONE },
  { L10N_MARK("Manila"),       480,  DST_NONE },
  { L10N_MARK("Perth"),        480,  DST_NONE },
  { L10N_MARK("Tokyo"),        540,  DST_NONE },
  { L10N_MARK("Seoul"),        540,  DST_NONE },
  { L10N_MARK("Adelaide"),     570,  DST_AU },
  { L10N_MARK("Brisbane"),     600,  DST_NONE },
  { L10N_MARK("Sydney"),       600,  DST_AU },
  { L10N_MARK("Melbourne"),    600,  DST_AU },
  { L10N_MARK("Auckland"),     720,  DST_NZ },
  { L10N_MARK("Honolulu"),     -600, DST_NONE },
  { L10N_MARK("Anchorage"),    -540, DST_US },
  { L10N_MARK("Los Angeles"),  -480, DST_US },
  { L10N_MARK("Vancouver"),    -480, DST_US },
  { L10N_MARK("Phoenix"),      -420, DST_NONE },
  { L10N_MARK("Denver"),       -420, DST_US },
  { L10N_MARK("Chicago"),      -360, DST_US },
  { L10N_MARK("Mexico City"),  -360, DST_NONE },
  { L10N_MARK("New York"),     -300, DST_US },
  { L10N_MARK("Toronto"),      -300, DST_US },
  { L10N_MARK("Bogota"),       -300, DST_NONE },
  { L10N_MARK("Lima"),         -300, DST_NONE },
  { L10N_MARK("Santiago"),     -240, DST_CL },
  { L10N_MARK("Halifax"),      -240, DST_US },
  { L10N_MARK("Sao Paulo"),    -180, DST_NONE },
  { L10N_MARK("Buenos Aires"), -180, DST_NONE },
};

int worldCityCount() { return (int)(sizeof(kCities) / sizeof(kCities[0])); }

const WorldCity& worldCity(int i) {
  if (i < 0 || i >= worldCityCount()) i = 0;
  return kCities[i];
}

static uint8_t weekdayOf(int16_t year, uint8_t month, uint8_t day) {
  LocalTime lt{};
  lt.year = year; lt.month = month; lt.day = day;
  return applyTz(composeUtc(lt, 0), 0).weekday;
}

// Day-of-month of the nth (1-based) `wd` (0=Sun) in the month.
static uint8_t nthWeekday(int16_t y, uint8_t m, uint8_t wd, int nth) {
  uint8_t w1 = weekdayOf(y, m, 1);
  return (uint8_t)(1 + ((wd + 7 - w1) % 7) + 7 * (nth - 1));
}

static uint8_t lastWeekday(int16_t y, uint8_t m, uint8_t wd) {
  uint8_t dim = daysInMonth(y, m);
  uint8_t wl = weekdayOf(y, m, dim);
  return (uint8_t)(dim - ((wl + 7 - wd) % 7));
}

static bool afterOrAt(const LocalTime& lt, uint8_t mo, uint8_t d, uint8_t h) {
  if (lt.month != mo) return lt.month > mo;
  if (lt.day != d) return lt.day > d;
  return lt.hour >= h;
}

static bool inDst(uint8_t rule, uint32_t epochUtc, int16_t baseOff) {
  if (rule == DST_NONE) return false;
  if (rule == DST_EU) {   // EU switches at a common UTC instant, not local time
    LocalTime u = applyTz(epochUtc, 0);
    return afterOrAt(u, 3, lastWeekday(u.year, 3, 0), 1) &&
           !afterOrAt(u, 10, lastWeekday(u.year, 10, 0), 1);
  }
  LocalTime lt = applyTz(epochUtc, baseOff);   // local standard time
  switch (rule) {
    case DST_US:
      return afterOrAt(lt, 3, nthWeekday(lt.year, 3, 0, 2), 2) &&
             !afterOrAt(lt, 11, nthWeekday(lt.year, 11, 0, 1), 2);
    case DST_AU:   // southern hemisphere: the DST span crosses new year
      return afterOrAt(lt, 10, nthWeekday(lt.year, 10, 0, 1), 2) ||
             !afterOrAt(lt, 4, nthWeekday(lt.year, 4, 0, 1), 3);
    case DST_NZ:
      return afterOrAt(lt, 9, lastWeekday(lt.year, 9, 0), 2) ||
             !afterOrAt(lt, 4, nthWeekday(lt.year, 4, 0, 1), 3);
    case DST_CL:
      return afterOrAt(lt, 9, nthWeekday(lt.year, 9, 0, 1), 0) ||
             !afterOrAt(lt, 4, nthWeekday(lt.year, 4, 0, 1), 0);
    case DST_EG:   // Friday=5, Thursday=4; ends at the end of the last Thursday
      return afterOrAt(lt, 4, lastWeekday(lt.year, 4, 5), 0) &&
             !afterOrAt(lt, 10, (uint8_t)(lastWeekday(lt.year, 10, 4) + 1), 0);
  }
  return false;
}

int16_t worldCityOffsetNow(int i, uint32_t epochUtc) {
  const WorldCity& c = worldCity(i);
  if (epochUtc == 0) return c.baseOffsetMin;   // clock unset: skip rule math
  return (int16_t)(c.baseOffsetMin + (inDst(c.dstRule, epochUtc, c.baseOffsetMin) ? 60 : 0));
}

int16_t resolveTzOffset(int cityIndex, int16_t fixedMinutes, uint32_t epochUtc) {
  if (cityIndex < 0 || cityIndex >= worldCityCount()) return fixedMinutes;
  return worldCityOffsetNow(cityIndex, epochUtc);
}

}  // namespace mishmesh
