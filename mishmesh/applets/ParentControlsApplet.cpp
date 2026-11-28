#include <mishmesh/locale/Locale.h>
#include "ParentControlsApplet.h"
#include <mishmesh/applets/settings/LocationSharingPanel.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/AppletRegistry.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/text/Fonts.h>
#include <stdio.h>
#include <string.h>

namespace mishmesh {
uint32_t ParentControlsApplet::now() const { return _host ? _host->nowMs() : 0; }
void ParentControlsApplet::resetPin() { memcpy(_pin, "000000", 7); _digit = 0; }
void ParentControlsApplet::close() {
  if (_stage == Sharing) locationSharingSettings().onHide();
  if (_policy) _policy->lock();
  memset(_first, 0, sizeof(_first));
  resetPin();
  _stage = _policy && !_policy->configured() ? NewPin : EnterPin;
  _adding = false;
}
void ParentControlsApplet::onStart(AppletContext& ctx) {
  _host = ctx.host; _app = ctx.app; _contacts = ctx.contacts;
  _policy = _app ? _app->messageAccess() : nullptr;
  close();
  _bar.setTitle(L10N("Parent controls"));
  _list.setRowHeight(14);
  _list.setModel(this);
  _list.resetSelection();
}
void ParentControlsApplet::showMenu() {
  memset(_first, 0, sizeof(_first));
  resetPin();
  _stage = Menu; _adding = false; _list.resetSelection();
}
int ParentControlsApplet::gpsPowerRow() const {
  return LocationSettings + (_app && _app->locationSharing() ? 1 : 0);
}
int ParentControlsApplet::contactStart() const {
  return gpsPowerRow() + (_app && _app->gpsSupported() ? 1 : 0);
}
int ParentControlsApplet::count() const {
  if (!_policy) return 0;
  return _adding ? (_contacts ? _contacts->countByKind(ContactKind::Chat) + _contacts->countDiscovered() : 0) : contactStart() + _policy->count();
}
bool ParentControlsApplet::isToggle(int i) const {
  return !_adding && (i == ChildMode || (i >= gpsPowerRow() && i < count()));
}
bool ParentControlsApplet::toggleState(int i) const {
  if (!_policy || !isToggle(i)) return false;
  if (i == ChildMode) return _policy->restricted();
  if (i < contactStart()) return _app->gpsEnabled();
  return _policy->isRemoteParent(_policy->keyAt(i - contactStart()));
}
const char* ParentControlsApplet::label(int i) const {
  if (!_policy) return "";
  if (!_adding && i < contactStart()) {
    if (i == gpsPowerRow()) return L10N("GPS");
    static const char* labels[] = {L10N_MARK("Child mode"), L10N_MARK("Add allowed contact"), L10N_MARK("Change PIN"), L10N_MARK("Lock parent controls"), L10N_MARK("Location sharing")};
    return i >= 0 ? translate(labels[i]) : "";
  }
  ContactView v;
  const uint8_t* key = nullptr;
  const char* name = L10N("Unknown contact");
  if (_adding) {
    if (!_contacts) return "";
    int known = _contacts->countByKind(ContactKind::Chat);
    bool found = i < known ? _contacts->getByKind(ContactKind::Chat, i, v)
                          : _contacts->getDiscovered(i - known, v);
    if (!found) return "";
    key = v.pubKey; name = v.name;
  } else {
    key = _policy->keyAt(i - contactStart());
    if (!key) return "";
    if (_contacts) for (int j = 0; j < _contacts->countByKind(ContactKind::Chat); ++j) {
      if (_contacts->getByKind(ContactKind::Chat, j, v) && memcmp(key, v.pubKey, 32) == 0) {
        name = v.name; break;
      }
    }
  }
  snprintf(_label, sizeof(_label), "%s%.32s [%02X%02X%02X%02X]",
           _adding ? (_policy->contains(key) ? L10N("Allowed: ") : L10N("Add: ")) : "",
           name, key[28], key[29], key[30], key[31]);
  return _label;
}
int ParentControlsApplet::onRender(Canvas& c) {
  const int barH = c.fontHeight(fontBody()) + 3;
  if ((_stage == Menu || _stage == Sharing) && (!_policy || !_policy->unlocked(now()))) close();
  const bool contactSelected = _stage == Menu && !_adding && _list.selected() >= contactStart();
  _bar.setTitle(_stage == Sharing ? locationSharingSettings().title() : contactSelected ? L10N("Allowed contacts") : L10N("Parent controls"));
  _bar.setBattery(_app ? _app->batteryMillivolts() : 0);
  _bar.draw(c, 0, 0, c.width(), barH);
  if (!_policy || _policy->fault()) {
    // TRANSLATORS: OLED max 124 px (Body).
    c.drawText(fontBody(), 2, barH + 5, L10N("Controls unavailable"), DisplayDriver::LIGHT);
    return 1000;
  }
  if (_stage == Sharing)
    return locationSharingSettings().renderBody(c, 0, barH, c.width(), c.height() - barH);
  if (_stage == Menu) {
    if (_adding && count() == 0)
      // TRANSLATORS: OLED max 124 px (Body).
      c.drawText(fontBody(), 2, barH + 5, L10N("No chat contacts yet"), DisplayDriver::LIGHT);
    else {
      const int footerH = contactSelected ? c.fontHeight(fontCaption()) + 2 : 0;
      _list.draw(c, 0, barH, c.width(), c.height() - barH - footerH);
      if (contactSelected) {
        const int footerY = c.height() - footerH + 1;
        // TRANSLATORS: OLED max 58 px (Caption).
        c.drawText(fontCaption(), 2, footerY, L10N("Right: Admin"), DisplayDriver::LIGHT);
        // TRANSLATORS: OLED max 58 px (Caption).
        c.drawText(fontCaption(), c.width() - 2, footerY, L10N("OK: Remove"), DisplayDriver::LIGHT, TextAlign::Right);
      }
    }
    return 100;
  }
  // TRANSLATORS: OLED max 124 px (Body).
  const char* title = _stage == NewPin ? L10N("Set 6-digit parent PIN") :
                      _stage == ConfirmPin ? L10N("Repeat new PIN") : L10N("Enter parent PIN");
  char prompt[40];
  if (_stage == EnterPin && _policy->waitSeconds(now())) {
    snprintf(prompt, sizeof(prompt), L10N("Try in %lus"), (unsigned long)_policy->waitSeconds(now()));
    title = prompt;
  }
  c.drawText(fontBody(), 2, barH + 2, title, DisplayDriver::LIGHT);
  char masked[] = "* * * * * *";
  masked[2 * _digit] = _pin[_digit];
  int y = barH + c.lineHeight(fontBody()) + 3;
  c.drawText(fontBody(), 8, y, masked, DisplayDriver::LIGHT);
  c.drawText(fontCaption(), 2, y + c.lineHeight(fontBody()) + 4,
             // TRANSLATORS: OLED max 124 px (Caption).
             L10N("↑/↓ digit  OK: next"), DisplayDriver::LIGHT);
  return 250;
}
bool ParentControlsApplet::onInput(InputEvent ev) {
  if (!_policy || _policy->fault()) return false;
  if ((_stage == Menu || _stage == Sharing) && !_policy->unlocked(now())) close();
  if (_stage == Sharing) {
    if (locationSharingSettings().onInput(ev)) return true;
    if (ev == InputEvent::Back || ev == InputEvent::Cancel) {
      locationSharingSettings().onHide();
      _stage = Menu;
    }
    return true;
  }
  if (_stage != Menu) {
    if (ev == InputEvent::Back || ev == InputEvent::Cancel) { close(); return false; }
    if (ev == InputEvent::NavUp) _pin[_digit] = '0' + (_pin[_digit] - '0' + 1) % 10;
    else if (ev == InputEvent::NavDown) _pin[_digit] = '0' + (_pin[_digit] - '0' + 9) % 10;
    else if (ev == InputEvent::NavLeft) { if (_digit > 0) --_digit; }
    else if (ev == InputEvent::NavRight) { if (_digit < 5) ++_digit; }
    else if (ev == InputEvent::Select) {
      if (_digit < 5) { ++_digit; return true; }
      if (_stage == NewPin) {
        memcpy(_first, _pin, 7); resetPin(); _stage = ConfirmPin;
      } else if (_stage == ConfirmPin) {
        bool match = memcmp(_first, _pin, 6) == 0;
        if (match && _policy->setPin(_pin, now())) showMenu();
        else {
          if (_host) _host->postToast(match ? L10N("PIN not saved") : L10N("PINs did not match"));
          memset(_first, 0, sizeof(_first)); resetPin(); _stage = NewPin;
        }
      } else if (_policy->unlock(_pin, now())) showMenu();
      else { resetPin(); if (_host) _host->postToast(L10N("Locked: wait and retry")); }
    }
    return true;
  }
  if (ev == InputEvent::Back && _adding) { showMenu(); return true; }
  if (!_adding && ev == InputEvent::NavRight && _list.selected() >= contactStart()) {
    const int index = _list.selected() - contactStart();
    bool saved = _policy->toggleRemoteParent(index, now());
    if (_host) _host->postToast(!saved ? L10N("Not saved") :
        toggleState(_list.selected()) ? L10N("Admin access on") : L10N("Admin access off"));
    return true;
  }
  if (_list.onInput(ev)) return true;
  if (ev != InputEvent::Select) return false;
  int row = _list.selected();
  bool ok = false;
  if (_adding) {
    ContactView v;
    if (_contacts) {
      int known = _contacts->countByKind(ContactKind::Chat);
      bool found = row < known ? _contacts->getByKind(ContactKind::Chat, row, v)
                               : _contacts->getDiscovered(row - known, v);
      if (found && v.type == (uint8_t)ContactKind::Chat) {
        uint8_t key[32]; memcpy(key, v.pubKey, 32);
        // Discovery rows are transient. Copy the full key before promotion.
        if (row < known || _contacts->addDiscovered(key))
          ok = _policy->setAllowed(key, true, now());
      }
    }
  } else if (row == ChildMode) ok = _policy->setRestricted(!_policy->restricted(), now());
  else if (row == AddContact) { _adding = true; _list.resetSelection(); return true; }
  else if (row == ChangePin) { resetPin(); _stage = NewPin; return true; }
  else if (row == LockControls) { close(); return true; }
  else if (row == LocationSettings && row < gpsPowerRow()) {
    locationSharingSettings().begin(_app, _host, _contacts, true);
    _stage = Sharing;
    return true;
  }
  else if (row == gpsPowerRow() && row < contactStart()) {
    _app->setGpsEnabled(!_app->gpsEnabled());
    return true;
  }
  else {
    const uint8_t* key = _policy->keyAt(row - contactStart());
    if (key) ok = _policy->setAllowed(key, false, now());
    _list.resetSelection();
  }
  if (_host) _host->postToast(ok ? L10N("Saved") : L10N("Not saved / list full"));
  return true;
}

static ParentControlsApplet s_parentControls;
MISHMESH_REGISTER_APPLET_ICON(&s_parentControls, Placement::AppMenu, L10N_MARK("Parent controls"), 10,
                              (uint16_t)Icon::Lock);
}
