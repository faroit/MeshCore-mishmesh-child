#include <mishmesh/locale/Locale.h>
#include <mishmesh/applets/settings/AdvertSettingsPanel.h>
#include <mishmesh/applets/KeypadApplet.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/NameValidation.h>
#include <string.h>

namespace mishmesh {

void AdvertSettingsPanel::begin(AppletContext& ctx) {
  _app = ctx.app;
  _host = ctx.host;
  _confirmShare = false;
  _model.bind(_app);
  _list.setRowHeight(14);
  _list.setModel(&_model);
  _list.resetSelection();
}

int AdvertSettingsPanel::renderBody(Canvas& c, int x, int y, int w, int h) {
  _list.draw(c, x, y, w, h);
  if (_confirmShare) _confirm.draw(c, 0, 0, c.width(), c.height());
  return _list.needsAnimation() ? ListMenu::TICK_MS : 1000;
}

// Keypad confirm: validate then persist. Empty/invalid keeps the old name
// (mirrors ContactDetailApplet::onRenameDone). Save only - no advert is sent.
void AdvertSettingsPanel::onNameDone(void* ctx, const char* text) {
  auto* self = static_cast<AdvertSettingsPanel*>(ctx);
  if (!self->_app || !isValidNodeName(text)) return;
  self->_app->setNodeName(text);
}

bool AdvertSettingsPanel::onInput(InputEvent ev) {
  if (_confirmShare) {
    _confirm.onInput(ev == InputEvent::Cancel ? InputEvent::Back : ev);
    const auto result = _confirm.result();
    if (result == ConfirmResult::Confirmed) _app->setShareLocationInAdvert(true);
    if (result != ConfirmResult::None) _confirmShare = false;
    return true;
  }
  if (_list.onInput(ev)) return true;
  if (ev == InputEvent::Select && _app) {
    int i = _list.selected();
    if (i == Model::DeviceName) {
      const char* cur = _app->nodeName();
      strncpy(_nameBuf, cur ? cur : "", sizeof(_nameBuf) - 1);   // seed with current name
      _nameBuf[sizeof(_nameBuf) - 1] = 0;
      keypadApplet().configure(_nameBuf, sizeof(_nameBuf) - 1, L10N("Device name"),
                               &AdvertSettingsPanel::onNameDone, this);
      if (_host) _host->push(&keypadApplet());
    } else if (!_app->shareLocationInAdvert() && _app->gpsSupported() && !_app->gpsEnabled()) {
      _confirm.configure(L10N("GPS is off. Share publicly when on?"), 0);
      _confirmShare = true;
    } else {
      _app->setShareLocationInAdvert(!_app->shareLocationInAdvert());
    }
    return true;
  }
  return false;   // Back bubbles to the host
}

AdvertSettingsPanel& advertSettings() {
  static AdvertSettingsPanel s;
  return s;
}

}  // namespace mishmesh
