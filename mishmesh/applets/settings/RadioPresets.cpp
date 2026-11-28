// mishmesh/applets/settings/RadioPresets.cpp
// Single definition of the community radio-preset table. Declared extern in the header so
// the ~830B table is emitted once, not once per including TU (RepeaterRadioPanel,
// RadioPresetPickerApplet, RadioSettingsPanel) - the BLE firmware build is flash-tight.
#include <mishmesh/locale/Locale.h>
#include <mishmesh/applets/settings/RadioPresets.h>

namespace mishmesh {

// Deprecated entries dropped; "USA/Canada" carries no "(Recommended)" suffix.
const RadioPreset PRESETS[] = {
  { L10N_MARK("Australia"),               915.800f, 10, 250.0f, 5 },
  { L10N_MARK("Australia (Narrow)"),      916.575f,  7,  62.5f, 8 },
  { L10N_MARK("Australia (Mid)"),         915.075f,  9, 125.0f, 5 },
  { L10N_MARK("Australia: SA, WA"),       923.125f,  8,  62.5f, 8 },
  { L10N_MARK("Australia: QLD"),          923.125f,  8,  62.5f, 5 },
  { L10N_MARK("Brazil"),                  923.125f,  8,  62.5f, 8 },
  { L10N_MARK("EU/UK (Narrow)"),          869.618f,  8,  62.5f, 8 },
  { L10N_MARK("Czech Republic (Narrow)"), 869.432f,  7,  62.5f, 5 },
  { L10N_MARK("EU 433MHz (Long Range)"),  433.650f,  8,  62.5f, 8 },
  { L10N_MARK("Netherlands"),             869.618f,  7,  62.5f, 5 },
  { L10N_MARK("New Zealand"),             917.375f, 11, 250.0f, 5 },
  { L10N_MARK("New Zealand (Narrow)"),    917.375f,  7,  62.5f, 5 },
  { L10N_MARK("Portugal 433"),            433.375f,  9,  62.5f, 6 },
  { L10N_MARK("Portugal 868"),            869.618f,  7,  62.5f, 6 },
  { L10N_MARK("Switzerland"),             869.618f,  8,  62.5f, 8 },
  { L10N_MARK("USA/Canada"),              910.525f,  7,  62.5f, 5 },
  { L10N_MARK("Vietnam (Narrow)"),        920.250f,  8,  62.5f, 5 },
};
const int PRESET_COUNT = (int)(sizeof(PRESETS) / sizeof(PRESETS[0]));

}  // namespace mishmesh
