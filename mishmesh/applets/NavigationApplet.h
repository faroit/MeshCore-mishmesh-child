#pragma once

#include <mishmesh/core/Applet.h>
#include <mishmesh/core/ContactNavigation.h>
#include <mishmesh/core/MsgTypes.h>
#include <mishmesh/widgets/StatusBar.h>

namespace mishmesh {

struct MessageView;
struct NavigationTarget {
  GpsPosition position;
  uint32_t sent;
  uint32_t received;
  bool waypoint;
};
bool navigationTargetFromMessage(const ConvoKey& key, const MessageView& message, NavigationTarget& target);

class NavigationApplet : public Applet {
public:
  NavigationApplet() : Applet("Navigation") {}
  void setTarget(const ConvoKey& key, const char* name, const NavigationTarget& target);
  bool updateLiveTarget(const ConvoKey& key, const char* text, uint32_t sent, uint32_t received);
  void onStart(AppletContext& ctx) override;
  void onStop() override { _hasTarget = _targetVisible = false; }
  bool keepOnWake() const override { return true; }
  bool blocksSleep() const override { return _targetVisible; }
  int onRender(Canvas& c) override;

private:
  AppServices* _app = nullptr;
  MessagesService* _messages = nullptr;
  StatusBar _bar;
  NavigationCourse _course;
  NavigationApproach _approach;
  bool _hasTarget = false;
  bool _targetVisible = false;
  ConvoKey _key{};
  char _name[40]{};
  NavigationTarget _target{};
};

NavigationApplet& navigationApplet();

}  // namespace mishmesh
