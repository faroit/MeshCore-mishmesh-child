#include <mishmesh/locale/Locale.h>
#include <mishmesh/applets/settings/DisplaySettingsPanel.h>
#include <mishmesh/applets/SettingsDetailApplet.h>
#include <mishmesh/core/Actions.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/ScreenSleep.h>
#include <mishmesh/core/SleepScreen.h>
#include <mishmesh/core/WakeHome.h>
#include <mishmesh/text/Fonts.h>
#include <helpers/MessageAccessPolicy.h>
#include <stdio.h>

namespace mishmesh {

static void sleepStepLabel(int idx, char* out, uint16_t cap) {
  snprintf(out, cap, "%s", screenSleepLabel(idx));
}

static void wakeHomeStepLabel(int idx, char* out, uint16_t cap) {
  snprintf(out, cap, "%s", wakeHomeLabel(idx));
}

static void brightnessStepLabel(int idx, char* out, uint16_t cap) {
  snprintf(out, cap, "%s", brightnessLevelName(idx));
}

// Quarter turns clockwise from the variant's landscape default.
static const char* const ROTATION_LABELS[UiPrefs::ROTATIONS] = {
  L10N_MARK("Landscape"), L10N_MARK("Portrait"), L10N_MARK("Landscape flipped"), L10N_MARK("Portrait flipped")
};
// Auto first: following the screen is what rotating it is for.
static const char* const INPUT_LABELS[UiPrefs::ROTATIONS + 1] = {
  L10N_MARK("Auto"), L10N_MARK("Landscape"), L10N_MARK("Portrait"), L10N_MARK("Landscape flipped"), L10N_MARK("Portrait flipped")
};

void ChoicePickerPanel::configure(const char* title, const char* const* labels, int count,
                                  int current, Commit commit) {
  _title = title; _labels = labels; _count = count; _current = current; _commit = commit;
}

void ChoicePickerPanel::begin(AppletContext& ctx) {
  _host = ctx.host;
  _list.setRowHeight(14);
  _list.setModel(this);
  _list.resetSelection();
  for (int i = 0; i < _current; i++) _list.onInput(InputEvent::NavDown);   // open on the current choice
}

int ChoicePickerPanel::renderBody(Canvas& c, int x, int y, int w, int h) {
  _list.draw(c, x, y, w, h);
  return _list.needsAnimation() ? ListMenu::TICK_MS : 500;
}

bool ChoicePickerPanel::onInput(InputEvent ev) {
  if (_list.onInput(ev)) return true;
  if (ev == InputEvent::Select && _count > 0) {
    const int choice = _list.selected();
    if (!_commit || _commit(choice)) _current = choice;
    else if (_host) _host->postToast(L10N("Not saved"));
    return true;
  }
  return false;   // Back bubbles -> host pops back to Display
}

ChoicePickerPanel& choicePicker() {
  static ChoicePickerPanel s;
  return s;
}

bool DisplaySettingsPanel::Model::sizeSupported() const {
  return host != nullptr && host->displaySupportsUiScale();
}

bool DisplaySettingsPanel::Model::rotateSupported() const {
  return host != nullptr && host->displaySupportsOrientation();
}

int DisplaySettingsPanel::Model::rowAt(int visible) const {
  int n = 0;
  if (sizeSupported() && n++ == visible) return InterfaceSize;
  if (rotateSupported() && n++ == visible) return Orientation;
  if (rotateSupported() && n++ == visible) return InputRotation;
  if (n++ == visible) return ScreenSleep;
  if (n++ == visible) return WakeHome;
  if (sleepFaceSupported && n++ == visible) return SleepFace;
  if (sleepOrientChoosable() && n++ == visible) return SleepOrientation;
  if (app && app->screenBrightnessSupported() && n++ == visible) return ScreenBrightness;
  return Language;
}

bool DisplaySettingsPanel::Model::sleepOrientChoosable() const {
  if (!sleepFaceSupported || !rotateSupported() || app == nullptr) return false;
  const SleepScreen* face = sleepScreenAt(app->sleepScreenIndex());
  return face != nullptr && face->orient == SleepOrient::Either;
}

int DisplaySettingsPanel::Model::count() const {
  int n = 2 + int(locale::RuntimeLanguage);   // sleep, return-to-home, optional language
  if (sizeSupported()) n++;
  if (rotateSupported()) n += 2;   // orientation + the input override that follows it
  if (sleepFaceSupported) n++;
  if (sleepOrientChoosable()) n++;
  if (app && app->screenBrightnessSupported()) n++;
  return n;
}

const char* DisplaySettingsPanel::Model::label(int i) const {
  switch (rowAt(i)) {
    case InterfaceSize:    return L10N("Interface size");
    case Orientation:      return L10N("Orientation");
    case InputRotation:    return L10N("Controls");
    case ScreenSleep:      return L10N("Screen sleep");
    case WakeHome:         return L10N("Return to home");
    case SleepFace:        return L10N("Sleep screen");
    case SleepOrientation: return L10N("Sleep orientation");
    case ScreenBrightness: return L10N("Screen brightness");
    case Language:         return locale::RuntimeLanguage ? L10N("Display language") : "";
  }
  return "";
}

uint16_t DisplaySettingsPanel::Model::icon(int i) const {
  return rowAt(i) == ScreenBrightness ? static_cast<uint16_t>(Icon::Sun) : 0;
}

const char* DisplaySettingsPanel::Model::value(int i) const {
  switch (rowAt(i)) {
    case InterfaceSize:    return uiPrefs().uiScale() > 1 ? L10N("Large") : L10N("Standard");
    case Orientation:      return translate(ROTATION_LABELS[uiPrefs().rotation()]);
    case InputRotation:    return uiPrefs().inputRotation() == UiPrefs::INPUT_AUTO
                                    ? L10N("Auto") : translate(ROTATION_LABELS[uiPrefs().inputRotation()]);
    case ScreenSleep:      return app ? screenSleepLabel(app->screenSleepIndex()) : "";
    case WakeHome:         return app ? wakeHomeLabel(app->wakeHomeIndex()) : "";
    case SleepFace:        return app ? sleepScreenLabel(app->sleepScreenIndex()) : "";
    case SleepOrientation: return app ? translate(sleepOrientLabels()[app->sleepOrientation()]) : "";
    case ScreenBrightness: return app ? brightnessLevelName(app->screenBrightnessIndex()) : "";
    case Language:         return locale::RuntimeLanguage ? languageName(uiPrefs().displayLanguage()) : "";
  }
  return "";
}

void DisplaySettingsPanel::begin(AppletContext& ctx) {
  _host = ctx.host;
  _model.app = ctx.app;
  _model.host = _host;
  _model.sleepFaceSupported = ctx.app && ctx.app->sleepScreenSupported();
  _editingSleep = _editingBrightness = _editingWakeHome = false;
  _stepper.reset();
  _list.setRowHeight(14);
  _list.setModel(&_model);
  _list.resetSelection();
}

int DisplaySettingsPanel::renderBody(Canvas& c, int x, int y, int w, int h) {
  _list.draw(c, x, y, w, h);
  if (modalActive()) {
    _stepper.draw(c, x, y, w, h);   // overlay, like every other panel's modal
    return 100;
  }
  return _list.needsAnimation() ? ListMenu::TICK_MS : 500;
}

bool DisplaySettingsPanel::onInput(InputEvent ev) {
  if (modalActive()) {
    if (_stepper.onInput(ev)) {
      StepperResult r = _stepper.result();
      if (r == StepperResult::None) {
        // Live preview so the level is judged on the panel, not from its name.
        if (_editingBrightness && _model.app)
          _model.app->previewScreenBrightnessIndex((uint8_t)_stepper.value());
      } else {
        if (_model.app) {
          if (_editingSleep) {
            if (r == StepperResult::Confirmed)
              _model.app->setScreenSleepIndex((uint8_t)_stepper.value());
          } else if (_editingWakeHome) {
            if (r == StepperResult::Confirmed)
              _model.app->setWakeHomeIndex((uint8_t)_stepper.value());
          } else if (r == StepperResult::Confirmed) {
            _model.app->setScreenBrightnessIndex((uint8_t)_stepper.value());
          } else {
            _model.app->previewScreenBrightnessIndex(_model.app->screenBrightnessIndex());
          }
        }
        _editingSleep = _editingBrightness = _editingWakeHome = false;
        _stepper.reset();
      }
    }
    return true;   // swallow everything while modal
  }

  if (_list.onInput(ev)) return true;
  if (ev == InputEvent::Select) {
    switch (_model.rowAt(_list.selected())) {
      case Model::InterfaceSize: {
        // Two settings, so Select toggles rather than opening a stepper for a
        // choice of two. The relayout is immediate: the list redraws at the new
        // size under the cursor, which is the clearest preview there is.
        const int next = uiPrefs().uiScale() > 1 ? 1 : 2;
        uiPrefs().setUiScale(next);
        if (_host) _host->applyUiScale(next);
        break;
      }
      case Model::Orientation:
        pushPicker(L10N_MARK("Orientation"), ROTATION_LABELS, UiPrefs::ROTATIONS,
                   uiPrefs().rotation(), &commitRotation);
        break;
      case Model::InputRotation:
        pushPicker(L10N_MARK("Controls"), INPUT_LABELS, UiPrefs::ROTATIONS + 1,
                   uiPrefs().inputRotation() == UiPrefs::INPUT_AUTO
                       ? 0 : uiPrefs().inputRotation() + 1,
                   &commitInputRotation);
        break;
      case Model::ScreenSleep:
        if (_model.app) {
          _stepper.configure(L10N("Screen sleep"), _model.app->screenSleepIndex(),
                             0, SCREEN_SLEEP_COUNT - 1, sleepStepLabel);
          _editingSleep = true;
        }
        break;
      case Model::WakeHome:
        if (_model.app) {
          _stepper.configure(L10N("Return to home"), _model.app->wakeHomeIndex(),
                             0, WAKE_HOME_COUNT - 1, wakeHomeStepLabel);
          _editingWakeHome = true;
        }
        break;
      case Model::SleepFace:
        if (_model.app) {
          pushPicker(L10N_MARK("Sleep screen"), sleepScreenLabels(), SLEEP_SCREEN_COUNT,
                     _model.app->sleepScreenIndex(), &commitSleepFace);
        }
        break;
      case Model::SleepOrientation:
        if (_model.app) {
          pushPicker(L10N_MARK("Sleep orientation"), sleepOrientLabels(), SLEEP_ORIENT_COUNT,
                     _model.app->sleepOrientation(), &commitSleepOrientation);
        }
        break;
      case Model::ScreenBrightness:
        if (_model.app) {
          _stepper.configure(L10N("Screen brightness"), _model.app->screenBrightnessIndex(),
                             0, 2, brightnessStepLabel, static_cast<uint16_t>(Icon::Sun));
          _editingBrightness = true;
        }
        break;
      case Model::Language:
        if constexpr (locale::RuntimeLanguage) {
          pushPicker(L10N_MARK("Display language"), DISPLAY_LANGUAGE_NAMES,
                     static_cast<int>(DisplayLanguage::Count),
                     static_cast<int>(uiPrefs().displayLanguage()), &commitLanguage);
        }
        break;
    }
    return true;
  }
  return false;   // Back bubbles
}

// The picker commits through the singleton, which is also how the Display panel
// reaches the host - the callback has no context of its own.
static AppletHost* s_host = nullptr;
static AppServices* s_app = nullptr;

bool DisplaySettingsPanel::commitRotation(int choice) {
  uiPrefs().setRotation(choice);
  if (s_host) {
    s_host->applyDisplayRotation(choice);
    s_host->setInputRotation(uiPrefs().effectiveInputRotation());
  }
  return true;
}

bool DisplaySettingsPanel::commitSleepFace(int choice) {
  if (s_app) s_app->setSleepScreenIndex((uint8_t)choice);
  return s_app != nullptr;
}

bool DisplaySettingsPanel::commitSleepOrientation(int choice) {
  if (s_app) s_app->setSleepOrientation((uint8_t)choice);
  return s_app != nullptr;
}

bool DisplaySettingsPanel::commitInputRotation(int choice) {
  uiPrefs().setInputRotation(choice == 0 ? UiPrefs::INPUT_AUTO : choice - 1);
  if (s_host) s_host->setInputRotation(uiPrefs().effectiveInputRotation());
  return true;
}

bool DisplaySettingsPanel::commitLanguage(int choice) {
  const auto* access = s_app ? s_app->messageAccess() : nullptr;
  if (access && access->restricted()) return false;
  return uiPrefs().setDisplayLanguage(static_cast<DisplayLanguage>(choice));
}

void DisplaySettingsPanel::pushPicker(const char* title, const char* const* labels,
                                      int count, int current, ChoicePickerPanel::Commit commit) {
  if (!_host) return;
  s_host = _host;
  s_app = _model.app;
  static SettingsDetailApplet detail;   // one level below the shared detail
  choicePicker().configure(title, labels, count, current, commit);
  detail.setPanel(&choicePicker());
  _host->push(&detail);
}

DisplaySettingsPanel& displaySettings() {
  static DisplaySettingsPanel s;
  return s;
}

}  // namespace mishmesh
