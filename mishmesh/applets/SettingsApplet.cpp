#include <mishmesh/locale/Locale.h>
#include <mishmesh/applets/SettingsApplet.h>
#include <mishmesh/applets/SettingsDetailApplet.h>
#include <mishmesh/applets/settings/HomeSettingsPanel.h>
#include <mishmesh/applets/settings/DisplaySettingsPanel.h>
#include <mishmesh/applets/settings/BatterySettingsPanel.h>
#include <mishmesh/applets/settings/ContactsSettingsPanel.h>
#include <mishmesh/applets/settings/MessagesSettingsPanel.h>
#include <mishmesh/applets/settings/AdvertSettingsPanel.h>
#include <mishmesh/applets/settings/LocationSharingPanel.h>
#include <mishmesh/applets/settings/SystemInfoPanel.h>
#include <mishmesh/applets/settings/RadioSettingsPanel.h>
#include <mishmesh/applets/settings/ExperimentalSettingsPanel.h>
#include <mishmesh/applets/settings/TimeSettingsPanel.h>
#include <mishmesh/applets/settings/DevResetOnboardingPanel.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/AppletRegistry.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/Metrics.h>
#include <mishmesh/text/Fonts.h>

namespace mishmesh {

static SettingsPanel* homePanelPtr()        { return &homeSettings(); }
static SettingsPanel* displayPanelPtr()      { return &displaySettings(); }
static SettingsPanel* batteryPanelPtr()     { return &batterySettings(); }
static SettingsPanel* contactsPanelPtr()    { return &contactsSettings(); }
static SettingsPanel* messagesPanelPtr()    { return &messagesSettings(); }
static SettingsPanel* advertPanelPtr()      { return &advertSettings(); }
static SettingsPanel* locationSharingPanelPtr() { return &locationSharingSettings(); }
static SettingsPanel* systemInfoPanelPtr()  { return &systemInfoSettings(); }
static SettingsPanel* radioPanelPtr()       { return &radioSettings(); }
static SettingsPanel* experimentalPanelPtr() { return &experimentalSettings(); }
static SettingsPanel* timePanelPtr()        { return &timeSettings(); }
static SettingsPanel* devResetPanelPtr()    { return &devResetOnboardingSettings(); }

static bool always(const AppletContext&) { return true; }
static bool sharingAvailable(const AppletContext& ctx) {
  return ctx.app && ctx.app->locationSharing();
}
static bool devBuildOnly(const AppletContext&) {
#ifdef MISHMESH_DEV_TOOLS
  return true;
#else
  return false;
#endif
}

const SettingsApplet::Entry SettingsApplet::ENTRIES[ENTRY_COUNT] = {
  { L10N_MARK("Home"),        homePanelPtr,       (uint16_t)Icon::Home,      always    },
  { L10N_MARK("Display"),     displayPanelPtr,    (uint16_t)Icon::Sun,       always    },
  { L10N_MARK("Battery"),     batteryPanelPtr,    (uint16_t)Icon::BatteryFull, always },
  { L10N_MARK("Contacts"),    contactsPanelPtr,   (uint16_t)Icon::Users,     always    },
  { L10N_MARK("Messages"),    messagesPanelPtr,   (uint16_t)Icon::Message,   always    },
  { L10N_MARK("Advert"),      advertPanelPtr,     (uint16_t)Icon::Radio,     always    },
  { L10N_MARK("Location sharing"), locationSharingPanelPtr, (uint16_t)Icon::Gps, sharingAvailable },
  { L10N_MARK("Radio"),       radioPanelPtr,      (uint16_t)Icon::Wifi,      always    },
  { L10N_MARK("Time & date"), timePanelPtr,       (uint16_t)Icon::Clock,     always    },
  { L10N_MARK("Experimental"), experimentalPanelPtr, (uint16_t)Icon::Sliders, always   },
  { L10N_MARK("System Info"), systemInfoPanelPtr, (uint16_t)Icon::Chip,      always    },
  { L10N_MARK("Reset onboarding"), devResetPanelPtr, (uint16_t)Icon::Reload, devBuildOnly },
};

int SettingsApplet::Model::count() const { return owner ? owner->_visibleCount : 0; }
const char* SettingsApplet::Model::label(int i) const {
  if (!owner || i < 0 || i >= owner->_visibleCount) return "";
  return translate(ENTRIES[owner->_visible[i]].label);
}
uint16_t SettingsApplet::Model::icon(int i) const {
  if (!owner || i < 0 || i >= owner->_visibleCount) return 0;
  return ENTRIES[owner->_visible[i]].icon;
}

void SettingsApplet::onStart(AppletContext& ctx) {
  _host = ctx.host;
  _app  = ctx.app;
  _visibleCount = 0;
  for (int i = 0; i < ENTRY_COUNT; i++) {
    if (ENTRIES[i].available(ctx)) _visible[_visibleCount++] = i;
  }
  _model.owner = this;
  _list.setRowHeight(14);
  _list.setModel(&_model);
  _list.resetSelection();
}

int SettingsApplet::onRender(Canvas& c) {
  _bar.setTitle(L10N("Settings"));
  int bw = 0, bh = 0; _bar.measure(bw, bh);
  bh = barHeight(c, bh);
  _bar.setBattery(_app ? _app->batteryMillivolts() : 0);
  _bar.draw(c, 0, 0, c.width(), bh);
  _list.draw(c, 0, bh + 1, c.width(), c.height() - (bh + 1));
  return _list.needsAnimation() ? ListMenu::TICK_MS : 1000;
}

bool SettingsApplet::onInput(InputEvent ev) {
  if (_list.onInput(ev)) return true;
  if (ev == InputEvent::Select && _host) {
    int vi = _list.selected();
    if (vi >= 0 && vi < _visibleCount) {
      const Entry& e = ENTRIES[_visible[vi]];
      settingsDetailApplet().setPanel(e.panel());
      _host->push(&settingsDetailApplet());
    }
    return true;
  }
  return false;   // Back bubbles -> host pops to the app menu
}

static SettingsApplet s_settings;
MISHMESH_REGISTER_APPLET_ICON(&s_settings, ::mishmesh::Placement::AppMenu,
                              L10N_MARK("Settings"), 9, (uint16_t)::mishmesh::Icon::Settings);

}  // namespace mishmesh
