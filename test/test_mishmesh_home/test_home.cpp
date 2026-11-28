#include <gtest/gtest.h>
#include <algorithm>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/AppletRegistry.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/UiPrefs.h>
#include <mishmesh/applets/HomeApplet.h>
#include <mishmesh/core/ClockService.h>
#include "FakeDisplayDriver.h"

using namespace mishmesh;

namespace {

struct FakeApp : AppServices {
  bool ble = false, conn = false, gps = false, fix = false;
  bool repeater = false;
  bool brightnessSupported = false;
  uint8_t brightness = 2;
  GpsDetails gpsDetails{};
  const char* nodeName() const override { return "alice"; }
  uint16_t batteryMillivolts() const override { return 4000; }
  uint32_t epochSeconds() const override { return 13 * 3600 + 37 * 60; }
  bool bleSupported() const override { return true; }
  bool bleEnabled() const override { return ble; }
  bool bleConnected() const override { return conn; }
  bool gpsSupported() const override { return true; }
  bool gpsEnabled() const override { return gps; }
  bool gpsHasFix() const override { return fix; }
  GpsDetails currentGpsDetails() const override { return gpsDetails; }
  bool currentGpsPosition(int32_t& lat, int32_t& lon) const override {
    if (!fix) return false;
    lat = 50203786;
    lon = 8576806;
    return true;
  }
  bool repeaterMode() const override { return repeater; }
  bool screenBrightnessSupported() const override { return brightnessSupported; }
  uint8_t screenBrightnessIndex() const override { return brightness; }
  void setScreenBrightnessIndex(uint8_t idx) override { brightness = idx; }
};

struct StubApplet : Applet {
  StubApplet() : Applet("stub") {}
  int onRender(Canvas&) override { return 1000; }
};

StubApplet leftTarget, rightTarget;
AppletRegistration regL{&leftTarget, "Contacts", 0, Placement::AppMenu, 1, nullptr};
AppletRegistration regR{&rightTarget, "Messages", 0, Placement::AppMenu, 0, nullptr};

void primeRegistry() {
  resetRegistry();
  registerApplet(&regL);
  registerApplet(&regR);
  uiPrefs().resetForTest();
  uiPrefs().begin(nullptr);
}

}  // namespace

TEST(HomeApplet, LoneBackSleepsOnceTheLockWindowCloses) {
  primeRegistry();
  FakeDisplayDriver d;
  FakeApp app;
  AppletContext ctx; ctx.app = &app;
  AppletHost host(&d, ctx);
  host.setAutoOffMillis(0);          // isolate the manual gesture from auto-off
  HomeApplet home;
  host.setRoot(&home);

  host.loop(1000);
  host.dispatch(InputEvent::Back);
  host.loop(1000);
  EXPECT_TRUE(d.on);                 // still open for a second and third tap

  host.loop(1000 + 800);             // past the tap window: sleep is requested
  host.loop(1000 + 900);             // honoured on the next pass
  EXPECT_FALSE(d.on);
}

TEST(HomeApplet, AnyOtherKeyCancelsThePendingSleep) {
  primeRegistry();
  FakeDisplayDriver d;
  FakeApp app;
  AppletContext ctx; ctx.app = &app;
  AppletHost host(&d, ctx);
  host.setAutoOffMillis(0);
  HomeApplet home;
  host.setRoot(&home);

  host.loop(1000);
  host.dispatch(InputEvent::Back);
  host.dispatch(InputEvent::NavDown);   // opens the drawer, breaks the sequence
  for (uint32_t t = 1100; t <= 3000; t += 100) host.loop(t);
  EXPECT_TRUE(d.on);
}

TEST(HomeApplet, NavLeftAndRightPushConfiguredApplets) {
  primeRegistry();
  FakeDisplayDriver d;
  FakeApp app;
  AppletContext ctx; ctx.app = &app;
  AppletHost host(&d, ctx);
  HomeApplet home;
  host.setRoot(&home);

  host.dispatch(InputEvent::NavRight);
  EXPECT_EQ(&rightTarget, host.foreground());
  host.pop();
  host.dispatch(InputEvent::NavLeft);
  EXPECT_EQ(&leftTarget, host.foreground());
}

TEST(HomeApplet, NavDownOpensDrawerWithoutPushing) {
  primeRegistry();
  FakeDisplayDriver d;
  FakeApp app;
  AppletContext ctx; ctx.app = &app;
  AppletHost host(&d, ctx);
  HomeApplet home;
  host.setRoot(&home);

  host.dispatch(InputEvent::NavDown);
  host.loop(0);                               // one render: _h goes 0 -> 18
  EXPECT_EQ(1, host.depth());                 // drawer is an overlay, not a push
  EXPECT_TRUE(home.drawerForTest().isOpen());
  EXPECT_EQ(5, home.drawerForTest().tileCount());

  // While open, gestures go to the drawer, not to shortcuts.
  host.dispatch(InputEvent::NavRight);
  EXPECT_EQ(1, host.depth());
  EXPECT_EQ(1, home.drawerForTest().selected());

  host.dispatch(InputEvent::Back);            // close instead of bubbling
  EXPECT_TRUE(home.drawerForTest().isOpen()); // _open=false but _h=18 -> slide-out engaged
  for (uint32_t t = 1000; t <= 1400; t += 33) host.loop(t);
  EXPECT_FALSE(home.drawerForTest().isOpen());
  EXPECT_EQ(1, host.depth());
}

TEST(HomeApplet, DrawerCyclesSupportedBrightness) {
  primeRegistry();
  FakeDisplayDriver d;
  FakeApp app;
  app.brightnessSupported = true;
  AppletContext ctx; ctx.app = &app;
  AppletHost host(&d, ctx);
  HomeApplet home;
  host.setRoot(&home);

  host.dispatch(InputEvent::NavDown);
  EXPECT_EQ(6, home.drawerForTest().tileCount());
  host.dispatch(InputEvent::NavRight);
  host.dispatch(InputEvent::NavRight);
  ASSERT_EQ(QuickDrawer::Brightness, home.drawerForTest().selectedTile());
  Canvas canvas(&d);
  while (home.drawerForTest().animating()) home.drawerForTest().draw(canvas);
  for (uint8_t level : {0, 1, 2}) {
    host.dispatch(InputEvent::Select);
    EXPECT_EQ(level, app.brightness);
    d.fills.clear();
    d.litPixels.clear();
    home.drawerForTest().draw(canvas);
    EXPECT_TRUE(d.hasLit(49, 7));  // Upper-left ray of the sun in the third tile.
    int marks = 0;
    for (const auto& rect : d.fills) {
      if (rect.y == 18 && rect.w == 3 && rect.h == 2) ++marks;
    }
    EXPECT_EQ(level + 1, marks);
  }
}

TEST(HomeApplet, DrawerClosesWhenHomeLosesForeground) {
  primeRegistry();
  FakeDisplayDriver d;
  FakeApp app;
  AppletContext ctx; ctx.app = &app;
  AppletHost host(&d, ctx);
  StubApplet other;
  HomeApplet home;
  host.setRoot(&home);
  host.dispatch(InputEvent::NavDown);
  EXPECT_TRUE(home.drawerForTest().isOpen());
  host.push(&other);                           // e.g. notification applet
  EXPECT_FALSE(home.drawerForTest().isOpen());
}

TEST(HomeApplet, GpsFixDrawsInvertedChip) {
  primeRegistry();
  FakeApp app;
  app.gps = true;

  // Render once searching, once with a fix.
  size_t fills[2];
  for (int pass = 0; pass < 2; pass++) {
    app.fix = pass == 1;
    FakeDisplayDriver d;
    AppletContext ctx; ctx.app = &app;
    AppletHost host(&d, ctx);
    HomeApplet home;
    host.setRoot(&home);
    host.loop(0);
    fills[pass] = d.fills.size();
  }
  EXPECT_GT(fills[1], fills[0]);
}

TEST(HomeApplet, ShowsCoordinatesBelowTheDateOnlyWithGpsEnabledAndFixed) {
  primeRegistry();
  FakeApp app;
  FakeDisplayDriver display, expected;
  Canvas canvas(&display), reference(&expected);
  AppletContext ctx; ctx.app = &app;
  HomeApplet home;
  home.onStart(ctx);

  reference.drawText(fontCaption(), 4, 43, "50.203786, 8.576806", DisplayDriver::LIGHT);
  auto rendered = [&] {
    display.fills.clear();
    home.onRender(canvas);
    return std::search(display.fills.begin(), display.fills.end(), expected.fills.begin(),
                       expected.fills.end(), [](const auto& left, const auto& right) {
      return left.x == right.x && left.y == right.y && left.w == right.w && left.h == right.h;
    }) != display.fills.end();
  };
  app.fix = true;
  EXPECT_FALSE(rendered());
  app.gps = true;
  EXPECT_TRUE(rendered());
  app.gpsDetails.satellites = 12;
  EXPECT_TRUE(rendered());  // The typical GPS coordinate pair still fits on the OLED.
  expected.fills.clear();
  reference.drawText(fontCaption(), 124, 43, "12 sat", DisplayDriver::LIGHT, TextAlign::Right);
  EXPECT_TRUE(rendered());
  app.fix = false;
  EXPECT_TRUE(rendered());
  app.gps = false;
  EXPECT_FALSE(rendered());
}

TEST(HomeApplet, RepeaterModeDrawsExtraIcon) {
  primeRegistry();
  FakeApp app;
  size_t lit[2];
  for (int pass = 0; pass < 2; pass++) {
    app.repeater = pass == 1;
    FakeDisplayDriver d;
    AppletContext ctx; ctx.app = &app;
    AppletHost host(&d, ctx);
    HomeApplet home;
    host.setRoot(&home);
    host.loop(0);
    lit[pass] = d.litPixels.size();
  }
  EXPECT_GT(lit[1], lit[0]);   // repeater icon lights additional pixels
}

TEST(HomeApplet, PomodoroSessionDrawsExtraIcon) {
  primeRegistry();
  FakeApp app;
  // Count total draw ops (fills + 1x1 lit pixels): the tomato is a solid glyph
  // rendered mostly as horizontal runs, so litPixels alone would miss it.
  size_t ops[2];
  for (int pass = 0; pass < 2; pass++) {
    clockService().resetForTest();
    if (pass == 1) clockService().pmStart(0);   // active session -> tomato indicator
    FakeDisplayDriver d;
    AppletContext ctx; ctx.app = &app;
    AppletHost host(&d, ctx);
    HomeApplet home;
    host.setRoot(&home);
    host.loop(0);
    ops[pass] = d.fills.size() + d.litPixels.size();
  }
  clockService().resetForTest();
  EXPECT_GT(ops[1], ops[0]);   // pomodoro session adds the tomato indicator
}

TEST(HomeApplet, HintLabelTruncatesToFourChars) {
  char out[5];
  HomeApplet::hintLabel("Contacts", out);      // hint = plain 4-char prefix
  EXPECT_STREQ("Cont", out);
  HomeApplet::hintLabel("2048", out);
  EXPECT_STREQ("2048", out);
}

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
