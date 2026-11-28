#include "LocationSharingPanel.h"
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/locale/Locale.h>
#include <helpers/MessageAccessPolicy.h>

namespace mishmesh {

const char* LocationSharingPanel::title() const {
  return _choosing ? L10N("Recipient") : L10N("Location sharing");
}

void LocationSharingPanel::begin(AppletContext& ctx) {
  begin(ctx.app, ctx.host, ctx.contacts, false);
}

void LocationSharingPanel::begin(AppServices* app, AppletHost* host, ContactsService* contacts, bool parent) {
  _app = app;
  _host = host;
  _contacts = contacts;
  _parent = parent;
  _sharing = app ? app->locationSharing() : nullptr;
  onHide();
  _list.setRowHeight(14);
  _list.setModel(this);
  _list.resetSelection();
}

void LocationSharingPanel::onHide() {
  _choosing = false;
  _pending = NoConfirmation;
}

bool LocationSharingPanel::authorized() const {
  if (!_sharing || !_host) return false;
  auto* policy = _app->messageAccess();
  if (_parent) return policy && policy->unlocked(_host->nowMs());
  return !policy || !policy->restricted();
}

bool LocationSharingPanel::eligibleContact(int rawIndex, ContactView& out) const {
  const auto* policy = _app->messageAccess();
  return _contacts->contactAt(rawIndex, out) && out.type == static_cast<uint8_t>(ContactKind::Chat) &&
         (!policy || policy->allows(out.pubKey));
}

bool LocationSharingPanel::contact(int index, ContactView& out) const {
  if (!_contacts) return false;
  const int count = _contacts->contactCount();
  for (int i = 0; i < count; ++i) {
    if (eligibleContact(i, out) && index-- == 0) return true;
  }
  return false;
}

int LocationSharingPanel::count() const {
  if (!_choosing) return _app->gpsSupported() ? RowCount - !_parent : 1;
  if (!_contacts) return 0;
  int matches = 0;
  const int count = _contacts->contactCount();
  for (int i = 0; i < count; ++i) {
    ContactView view{};
    if (eligibleContact(i, view)) ++matches;
  }
  return matches;
}

const char* LocationSharingPanel::label(int row) const {
  if (_choosing) {
    ContactView v{};
    if (!contact(row, v)) return "";
    snprintf(_text, sizeof(_text), "%.32s [%02X%02X%02X%02X]",
             v.name, v.pubKey[28], v.pubKey[29], v.pubKey[30], v.pubKey[31]);
    return _text;
  }
  static const char* labels[] = {
    L10N_MARK("Auto-advert"), L10N_MARK("Public GPS"),
    L10N_MARK("Live Share"), L10N_MARK("Recipient"), L10N_MARK("Duration"),
    L10N_MARK("Movement"), L10N_MARK("Min. interval"), L10N_MARK("Heartbeat")
  };
  return translate(labels[menuRow(row)]);
}

const char* LocationSharingPanel::value(int row) const {
  if (_choosing || isToggle(row)) return nullptr;
  row = menuRow(row);
  using Share = LocationSharing;
  unsigned number = 0;
  const char* unit = "";
  switch (row) {
    case LiveShare: {
      uint32_t left = _sharing->remainingSeconds(_host->nowMs());
      if (!left) return L10N("Off");
      snprintf(_text, sizeof(_text), "%lu:%02lu:%02lu", (unsigned long)(left / 3600),
               (unsigned long)((left / 60) % 60), (unsigned long)(left % 60));
      return _text;
    }
    case Recipient: {
      const char* name = _app->liveShareRecipientName(_sharing->activeRecipient());
      return name ? name : L10N("None");
    }
    case Duration: number = _sharing->setting(Share::Duration); unit = "h"; break;
    case Movement: number = _sharing->setting(Share::Movement); unit = "m"; break;
    case AutoAdvert: number = _sharing->setting(Share::Advert); break;
    case Interval: number = _sharing->setting(Share::Interval); break;
    case Heartbeat: number = _sharing->setting(Share::Heartbeat); break;
  }
  if (!number) return L10N("Off");
  if (!*unit) {
    if (number >= 3600) { number /= 3600; unit = "h"; }
    else if (number >= 60) { number /= 60; unit = "min"; }
    else unit = "s";
  }
  snprintf(_text, sizeof(_text), "%u %s", number, unit);
  return _text;
}

bool LocationSharingPanel::isToggle(int row) const {
  return !_choosing && menuRow(row) == AdvertPosition;
}

bool LocationSharingPanel::toggleState(int row) const {
  return isToggle(row) && _app->shareLocationInAdvert();
}

const char* LocationSharingPanel::publicGpsPrompt() const {
  return _app->gpsEnabled() ? L10N("Broadcast GPS to anyone?")
                           : L10N("GPS is off. Share publicly when on?");
}

int LocationSharingPanel::renderBody(Canvas& c, int x, int y, int w, int h) {
  if (!authorized()) return 1000;
  _list.draw(c, x, y, w, h);
  if (_pending != NoConfirmation) _confirm.draw(c, 0, 0, c.width(), c.height());
  return _list.needsAnimation() ? ListMenu::TICK_MS : 1000;
}

bool LocationSharingPanel::onInput(InputEvent ev) {
  if (!authorized()) return false;
  if (_pending != NoConfirmation) {
    _confirm.onInput(ev == InputEvent::Cancel ? InputEvent::Back : ev);
    auto result = _confirm.result();
    if (result == ConfirmResult::Confirmed) {
      if (_pending == PublicGps) _app->setShareLocationInAdvert(true);
      else if (!_sharing->cycle(LocationSharing::Advert, _advertDirection, _host->nowMs()))
        _host->postToast(L10N("Not saved"));
    }
    if (result != ConfirmResult::None) _pending = NoConfirmation;
    return true;
  }
  if (_list.onInput(ev)) return true;
  if (_choosing) {
    if (ev == InputEvent::Back || ev == InputEvent::Cancel || ev == InputEvent::Select) {
      ContactView v{};
      if (ev == InputEvent::Select && contact(_list.selected(), v) && !_sharing->selectRecipient(v.pubKey))
        _host->postToast(L10N("Not saved"));
      _choosing = false;
      _list.setSelected(Recipient - !_parent);
    }
    return true;
  }
  const int row = menuRow(_list.selected());
  if (ev != InputEvent::Select && ev != InputEvent::NavLeft && ev != InputEvent::NavRight) return false;
  const int dir = ev == InputEvent::NavLeft ? -1 : 1;
  using Share = LocationSharing;
  const uint32_t now = _host->nowMs();
  if (row == AutoAdvert && !_sharing->setting(Share::Advert) && _app->shareLocationInAdvert()) {
    _confirm.configure(publicGpsPrompt(), 0);
    _pending = StartPublicAdvert;
    _advertDirection = dir;
    return true;
  }
  if (row == AutoAdvert || row >= Duration) {
    auto field = row == AutoAdvert ? Share::Advert : static_cast<Share::Setting>(row - Duration + Share::Duration);
    if (!_sharing->cycle(field, dir, now)) _host->postToast(L10N("Not saved"));
    return true;
  }
  if (ev != InputEvent::Select) return false;
  switch (row) {
    case AdvertPosition:
      if (_app->shareLocationInAdvert()) _app->setShareLocationInAdvert(false);
      else {
        _confirm.configure(publicGpsPrompt(), 0);
        _pending = PublicGps;
      }
      break;
    case LiveShare:
      if (_sharing->active()) _sharing->stop();
      else if (!_app->gpsEnabled()) _host->postToast(L10N("GPS is off"));
      else if (!_app->liveShareRecipientName(_sharing->recipient())) _host->postToast(L10N("Choose a recipient"));
      else _sharing->start(now);
      break;
    case Recipient:
      _choosing = true;
      _list.setEmptyText(L10N("No chat contacts yet"));
      _list.resetSelection();
      break;
  }
  return true;
}

LocationSharingPanel& locationSharingSettings() {
  static LocationSharingPanel panel;
  return panel;
}

}  // namespace mishmesh
