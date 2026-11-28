#pragma once

#include <stdint.h>

// Omit MISHMESH_UI_LANGUAGE for the on-device language picker. Fixed builds
// take a lowercase language code, for example -DMISHMESH_UI_LANGUAGE=de.
#define MISHMESH_LANG_en 1
#define MISHMESH_LANG_de 2
#define MISHMESH_LANG_fr 3
#define MISHMESH_LANG_es 4
#define MISHMESH_LANG_pt 5
#define MISHMESH_LANG_JOIN_INNER(code) MISHMESH_LANG_##code
#define MISHMESH_LANG_JOIN(code) MISHMESH_LANG_JOIN_INNER(code)
#ifdef MISHMESH_UI_LANGUAGE
#define MISHMESH_LANG_SELECTED MISHMESH_LANG_JOIN(MISHMESH_UI_LANGUAGE)
#if MISHMESH_LANG_SELECTED < MISHMESH_LANG_en || MISHMESH_LANG_SELECTED > MISHMESH_LANG_pt
#error "MISHMESH_UI_LANGUAGE must be en, de, fr, es, or pt"
#endif
#else
#define MISHMESH_LANG_SELECTED 0
#endif

namespace mishmesh {

// These values are persisted. Append new locales before Count.
enum class DisplayLanguage : uint8_t { English, German, French, Spanish, Portuguese, Count };

extern const char* const DISPLAY_LANGUAGE_NAMES[static_cast<unsigned>(DisplayLanguage::Count)];
const char* languageName(DisplayLanguage language);
#if MISHMESH_LANG_SELECTED == MISHMESH_LANG_en
inline const char* translate(const char* english) { return english; }
#else
const char* translate(const char* english);
#endif

namespace locale {

inline constexpr bool RuntimeLanguage = MISHMESH_LANG_SELECTED == 0;
inline constexpr DisplayLanguage FixedLanguage =
    RuntimeLanguage ? DisplayLanguage::English
                    : static_cast<DisplayLanguage>(MISHMESH_LANG_SELECTED - 1);
static_assert(static_cast<unsigned>(DisplayLanguage::English) + 1 == MISHMESH_LANG_en &&
              static_cast<unsigned>(DisplayLanguage::German) + 1 == MISHMESH_LANG_de &&
              static_cast<unsigned>(DisplayLanguage::French) + 1 == MISHMESH_LANG_fr &&
              static_cast<unsigned>(DisplayLanguage::Spanish) + 1 == MISHMESH_LANG_es &&
              static_cast<unsigned>(DisplayLanguage::Portuguese) + 1 == MISHMESH_LANG_pt);

#if MISHMESH_LANG_SELECTED != MISHMESH_LANG_en
#include <mishmesh/locale/Keys.inc>

static constexpr unsigned keyCount = sizeof(KEYS) / sizeof(KEYS[0]);

constexpr uint32_t hash(const char* text, uint32_t value = SEED) {
  return *text ? hash(text + 1, (value ^ static_cast<uint8_t>(*text)) * 16777619u) : value;
}

constexpr uint16_t key(uint32_t value) {
  return static_cast<uint16_t>((value >> 16) ^ value);
}

constexpr unsigned indexFor(uint16_t k, unsigned first = 0, unsigned last = keyCount) {
  return first >= last ? keyCount :
         k < KEYS[(first + last) / 2] ? indexFor(k, first, (first + last) / 2) :
         k > KEYS[(first + last) / 2] ? indexFor(k, (first + last) / 2 + 1, last) :
         (first + last) / 2;
}

const char* byIndex(unsigned index);

template<unsigned index>
inline const char* literal() {
  static_assert(index < keyCount, "Run mishmesh/locale/generate.py to update translations");
  return byIndex(index);
}
#endif

}  // namespace locale
}  // namespace mishmesh

// Mark static data for extraction; translate at the point where it is displayed.
#define L10N_MARK(text) text
#if MISHMESH_LANG_SELECTED == MISHMESH_LANG_en
#define L10N(text) text
#else
#define L10N(text) ::mishmesh::locale::literal< \
    ::mishmesh::locale::indexFor(::mishmesh::locale::key(::mishmesh::locale::hash(text)))>()
#endif
