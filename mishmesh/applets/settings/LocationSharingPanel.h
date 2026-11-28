#pragma once

#include <mishmesh/core/ContactsService.h>
#include <mishmesh/core/LocationSharing.h>
#include <mishmesh/core/SettingsPanel.h>
#include <mishmesh/widgets/ConfirmDialog.h>
#include <mishmesh/widgets/ListMenu.h>

namespace mishmesh {

class LocationSharingPanel : public SettingsPanel, private ListModel {
public:
  const char* title() const override;
  void begin(AppletContext& ctx) override;
  void begin(AppServices* app, AppletHost* host, ContactsService* contacts, bool parent);
  void onHide() override;
  bool modalActive() const override { return _pending != NoConfirmation; }
  int renderBody(Canvas& c, int x, int y, int w, int h) override;
  bool onInput(InputEvent ev) override;

private:
  enum Row { AutoAdvert, AdvertPosition, LiveShare, Recipient, Duration, Movement, Interval, Heartbeat, RowCount };
  int menuRow(int index) const { return index + (!_parent && index >= AdvertPosition); }
  bool authorized() const;
  bool eligibleContact(int rawIndex, ContactView& out) const;
  bool contact(int index, ContactView& out) const;
  int count() const override;
  const char* label(int row) const override;
  const char* value(int row) const override;
  bool isToggle(int row) const override;
  bool toggleState(int row) const override;
  const char* publicGpsPrompt() const;

  AppServices* _app = nullptr;
  AppletHost* _host = nullptr;
  ContactsService* _contacts = nullptr;
  LocationSharing* _sharing = nullptr;
  bool _parent = false, _choosing = false;
  enum Confirmation { NoConfirmation, PublicGps, StartPublicAdvert } _pending = NoConfirmation;
  int _advertDirection = 1;
  ListMenu _list;
  ConfirmDialog _confirm;
  mutable char _text[44];
};

LocationSharingPanel& locationSharingSettings();

}  // namespace mishmesh
