#include <gtest/gtest.h>
#include <mishmesh/core/Question.h>
#include <mishmesh/core/CallBell.h>
#include <mishmesh/applets/QuestionApplet.h>
#include <mishmesh/applets/CallBellApplet.h>
#include <mishmesh/applets/HomeApplet.h>
#include <mishmesh/applets/TimerRequestApplet.h>
#include <mishmesh/applets/MessageThreadApplet.h>
#include <mishmesh/applets/NotificationApplet.h>
#include <mishmesh/applets/NavigationApplet.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/LocationSharing.h>
#include <mishmesh/core/RemoteLocationSharing.h>
#include "FakeMessagesService.h"
#include "FakeDisplayDriver.h"
#include <array>
#include <map>
#include <vector>
using namespace mishmesh;

namespace {
struct Storage : AppletStorage {
  std::map<std::string, std::vector<uint8_t>> data;
  uint8_t load(const char* key, uint8_t* dst, uint8_t cap) override {
    auto& v = data[key]; int n = std::min<int>(cap, v.size());
    if (n) memcpy(dst, v.data(), n); return n;
  }
  bool save(const char* key, const uint8_t* src, uint8_t len) override {
    data[key] = std::vector<uint8_t>(src, src + len); return true;
  }
};
struct TestRoot : Applet {
  TestRoot() : Applet("Test root") {}
  int onRender(Canvas&) override { return 0; }
};
struct Messages : FakeMessagesService {
  bool fail = false;
  bool room = false;
  bool getMessage(const ConvoKey& k, int index, MessageView& message) const override {
    if (!FakeMessagesService::getMessage(k, index, message)) return false;
    message.isRoom = room;
    return true;
  }
  bool sendText(const ConvoKey& k, const char* text) override {
    return !fail && FakeMessagesService::sendText(k, text);
  }
};
struct NavigationDevice : AppServices {
  bool supported = true;
  bool enabled = true;
  bool fixed = true;
  mutable int positionReads = 0;
  mutable int detailReads = 0;
  GpsDetails gpsDetails{};
  GpsPosition position{52345000, 13001000};
  const char* nodeName() const override { return "Pager"; }
  uint16_t batteryMillivolts() const override { return 3900; }
  uint32_t epochSeconds() const override { return 1234; }
  bool gpsSupported() const override { return supported; }
  bool gpsEnabled() const override { return enabled; }
  bool currentGpsPosition(int32_t& lat, int32_t& lon) const override {
    ++positionReads;
    if (!fixed) return false;
    lat = position.lat;
    lon = position.lon;
    return true;
  }
  GpsDetails currentGpsDetails() const override {
    ++detailReads;
    return gpsDetails;
  }
};
const ConvoKey dad = directKey((const uint8_t*)"DAD123");
const ConvoKey mom = directKey((const uint8_t*)"MOM123");
void receive(Messages& s, const ConvoKey& k, const char* text, uint32_t time = 123) {
  s.store.appendInbound(k, text, strlen(text), time, time, 0, nullptr, 0);
}
}

TEST(LocationSharing, AdvertCadencePersistsAcrossRestart) {
  Storage storage;
  LocationSharing sharing;
  sharing.begin(storage, 1000);
  EXPECT_FALSE(sharing.advertDue(61000));
  ASSERT_TRUE(sharing.cycle(LocationSharing::Advert, 1, 61000));
  EXPECT_FALSE(sharing.advertDue(90999));
  EXPECT_TRUE(sharing.advertDue(91000));
  EXPECT_FALSE(sharing.advertDue(91000));
  ASSERT_TRUE(sharing.cycle(LocationSharing::Advert, -1, 92000));
  EXPECT_FALSE(sharing.advertDue(800000));
  ASSERT_TRUE(sharing.cycle(LocationSharing::Advert, -1, 800000));
  EXPECT_EQ(3600, sharing.setting(LocationSharing::Advert));

  LocationSharing rebooted;
  rebooted.begin(storage, 100);
  EXPECT_FALSE(rebooted.advertDue(3600099));
  EXPECT_TRUE(rebooted.advertDue(3600100));
}

TEST(LocationSharing, LiveSessionUsesFreshCandidatesMovementAndHeartbeat) {
  Storage storage;
  LocationSharing sharing;
  sharing.begin(storage, 0);
  ASSERT_TRUE(sharing.cycle(LocationSharing::Heartbeat, 1, 0));
  const GpsPosition first{52100000, 13100000};
  const GpsPosition nearby{52100010, 13100000};
  const GpsPosition moved{52100600, 13100000};
  const uint32_t start = UINT32_MAX - 1000;
  sharing.start(start);
  EXPECT_TRUE(sharing.checkLiveShare(start));
  EXPECT_FALSE(sharing.checkLiveShare(start + 1999));
  EXPECT_TRUE(sharing.checkLiveShare(start + 2000));
  EXPECT_FALSE(sharing.shouldSend({91000000, 13100000}, start));
  EXPECT_TRUE(sharing.shouldSend(first, start));
  sharing.sent(first, start);
  EXPECT_FALSE(sharing.shouldSend(moved, start + 29999));
  EXPECT_FALSE(sharing.shouldSend(nearby, start + 30000));
  EXPECT_TRUE(sharing.shouldSend(moved, start + 30000));
  sharing.sent(moved, start + 30000);
  EXPECT_FALSE(sharing.shouldSend(moved, start + 329999));
  EXPECT_TRUE(sharing.shouldSend(moved, start + 330000));
  EXPECT_FALSE(sharing.checkLiveShare(start + 3600000));
  EXPECT_FALSE(sharing.active());
}

TEST(LocationSharing, ChangingRecipientStopsSessionAndRebootStaysOff) {
  Storage storage;
  LocationSharing sharing;
  sharing.begin(storage, 0);
  uint8_t parent[32] = {1}, other[32] = {1};
  other[31] = 2;
  ASSERT_TRUE(sharing.selectRecipient(parent));
  sharing.start(5);
  ASSERT_TRUE(sharing.selectRecipient(parent));
  EXPECT_TRUE(sharing.active());
  ASSERT_TRUE(sharing.selectRecipient(other));
  EXPECT_FALSE(sharing.active());
  sharing.start(5);
  LocationSharing rebooted;
  rebooted.begin(storage, 0);
  EXPECT_EQ(0, memcmp(other, rebooted.recipient(), 32));
  EXPECT_FALSE(rebooted.active());
}

TEST(LocationSharing, RemotelySetValuesPersistAndInvalidValuesLeaveSettingsUnchanged) {
  Storage storage;
  LocationSharing sharing;
  sharing.begin(storage, 1000);
  ASSERT_TRUE(sharing.set(LocationSharing::Advert, 300, 2000));
  ASSERT_TRUE(sharing.set(LocationSharing::Movement, 100, 2000));
  EXPECT_FALSE(sharing.set(LocationSharing::Advert, 45, 3000));
  EXPECT_TRUE(sharing.set(LocationSharing::Advert, 300, 4000));
  EXPECT_FALSE(sharing.advertDue(301999));
  EXPECT_TRUE(sharing.advertDue(302000));  // Repeating an unchanged setting keeps the schedule.
  LocationSharing rebooted;
  rebooted.begin(storage, 5);
  EXPECT_EQ(300, rebooted.setting(LocationSharing::Advert));
  EXPECT_EQ(100, rebooted.setting(LocationSharing::Movement));
  EXPECT_FALSE(rebooted.advertDue(300004));
  EXPECT_TRUE(rebooted.advertDue(300005));
}

TEST(LocationSharing, RemoteSessionPinsTheExactRecipientAndKeepsLocalDefaults) {
  Storage storage;
  LocationSharing sharing;
  uint8_t firstAdmin[32] = {1}, secondAdmin[32] = {1}, saved[32] = {2};
  secondAdmin[31] = 1;
  sharing.begin(storage, 0);
  ASSERT_TRUE(sharing.selectRecipient(saved));
  ASSERT_TRUE(sharing.startRemote(firstAdmin, 2, 1000));
  EXPECT_EQ(7200u, sharing.remainingSeconds(1000));
  EXPECT_TRUE(sharing.remoteSession());
  EXPECT_EQ(0, memcmp(firstAdmin, sharing.activeRecipient(), 32));
  EXPECT_FALSE(sharing.startRemote(secondAdmin, 2, 1001));
  EXPECT_EQ(0, memcmp(firstAdmin, sharing.activeRecipient(), 32));
  EXPECT_EQ(0, memcmp(saved, sharing.recipient(), 32));
  EXPECT_EQ(1, sharing.setting(LocationSharing::Duration));
  EXPECT_FALSE(sharing.checkLiveShare(7201000));
  EXPECT_FALSE(sharing.remoteSession());
  ASSERT_TRUE(sharing.startRemote(secondAdmin, 4, 7201000));
  ASSERT_TRUE(sharing.selectRecipient(saved));
  EXPECT_FALSE(sharing.active());

  ASSERT_TRUE(sharing.startRemote(firstAdmin, 2, 7300000));
  LocationSharing rebooted;
  rebooted.begin(storage, 0);
  EXPECT_FALSE(rebooted.active());
  EXPECT_EQ(0, memcmp(saved, rebooted.recipient(), 32));
}

TEST(LocationSharing, ParsesRemoteSettingsUsingOnlySupportedValuesAndUnits) {
  using remote::ShareRequest;
  ShareRequest request;
  const struct {
    const char* text; ShareRequest::Action action; LocationSharing::Setting field; uint16_t value;
  } examples[] = {
    {" status \t", ShareRequest::Status, LocationSharing::Advert, 0},
    {"public on", ShareRequest::PublicGps, LocationSharing::Advert, 1},
    {"public off", ShareRequest::PublicGps, LocationSharing::Advert, 0},
    {"live on", ShareRequest::Start, LocationSharing::Duration, 0},
    {"live 2h", ShareRequest::Start, LocationSharing::Duration, 2},
    {"live off", ShareRequest::Stop, LocationSharing::Advert, 0},
    {"advert 1h", ShareRequest::Configure, LocationSharing::Advert, 3600},
    {"advert off", ShareRequest::Configure, LocationSharing::Advert, 0},
    {"duration 8h", ShareRequest::Configure, LocationSharing::Duration, 8},
    {"movement 100m", ShareRequest::Configure, LocationSharing::Movement, 100},
    {"interval 30s", ShareRequest::Configure, LocationSharing::Interval, 30},
    {"heartbeat 15m", ShareRequest::Configure, LocationSharing::Heartbeat, 900},
    {"heartbeat off", ShareRequest::Configure, LocationSharing::Heartbeat, 0},
  };
  for (const auto& example : examples) {
    ASSERT_TRUE(remote::parseShareRequest(example.text, request)) << example.text;
    EXPECT_EQ(example.action, request.action);
    EXPECT_EQ(example.field, request.field);
    EXPECT_EQ(example.value, request.value);
  }
  for (const char* text : {"status now", "public", "public yes", "live 0h", "live 3h",
                           "live 2h other", "live 5m", "advert 55s", "advert 5",
                           "advert 65536h", "interval off", "movement 100s", "heartbeat 1m"})
    EXPECT_FALSE(remote::parseShareRequest(text, request)) << text;
}

TEST(ContactNavigation, ParsesSoloSharesAndRejectsInvalidCoordinates) {
  GpsPosition position{};
  ASSERT_TRUE(parseLocationShare("Here: [LOC]-52.123456, 13.00100 Dad", position));
  EXPECT_EQ(-52123456, position.lat);
  EXPECT_EQ(13001000, position.lon);
  char text[28];
  formatLocationShare(text, sizeof(text), position);
  EXPECT_STREQ("[LOC]-52.12346,13.00100", text);
  EXPECT_TRUE(parseLocationShare("[LOC]0.0,0", position));
  bool waypoint = false;
  ASSERT_TRUE(parseLocationShare("[WAY]52.52000,13.40500 Gate", position, &waypoint));
  EXPECT_TRUE(waypoint);
  EXPECT_EQ(52520000, position.lat);
  EXPECT_EQ(13405000, position.lon);
  for (const char* invalid : {"[WAY]91.0,13.0", "[LOC]", "[LOC]5,6",
                              "[LOC]91.0,13.0", "[LOC]52.0,181.0", "[LOC]52.0,nan",
                              "[LOC]52.0,13.0x", "[LOC]91.0,13.0 then 52.0,13.0"})
    EXPECT_FALSE(parseLocationShare(invalid, position)) << invalid;
}

TEST(ContactNavigation, ParsesPlainDecimalCoordinatesAsTheEntireMessage) {
  GpsPosition position{};
  ASSERT_TRUE(parseLocationShare("50.203786, 8.576806", position));
  EXPECT_EQ(50203786, position.lat);
  EXPECT_EQ(8576806, position.lon);
  ASSERT_TRUE(parseLocationShare("\n -90.000000, +180.000000 \r\n", position));
  EXPECT_EQ(-90000000, position.lat);
  EXPECT_EQ(180000000, position.lon);
  for (const char* invalid : {"5, 6", "5, 6.0", "50.2, 8", "Here: 50.2, 8.5",
                              "50.2, 8.5 Dad", "50.2, 8.5, 3.0", "90.1, 8.5", "50.2, 180.1"})
    EXPECT_FALSE(parseLocationShare(invalid, position)) << invalid;
}

TEST(ContactNavigation, KeepsTheLastHeadingButDropsOldPositionsAfterAFixGap) {
  NavigationCourse course;
  for (unsigned second = 0; second < 6; ++second)
    course.sample({52000000, 13000000}, second * 1000);
  EXPECT_EQ(-1, course.bearing());
  for (unsigned second = 6; second <= 20; ++second)
    course.sample({52000000 + static_cast<int>(second - 5) * 9, 13000000}, second * 1000);
  EXPECT_EQ(0, course.bearing());
  EXPECT_EQ(90, navigationBearing({52000000, 13000000}, {52000000, 13001000}));
  const auto reacquired = course.sample({52000200, 13000000}, 50000);
  EXPECT_EQ(52000200, reacquired.lat);
  EXPECT_EQ(0, course.bearing());
  for (unsigned second = 51; second <= 65; ++second)
    course.sample({52000200, 13000000 + static_cast<int>(second - 50) * 14}, second * 1000);
  EXPECT_EQ(90, course.bearing());
}

TEST(ContactNavigation, SmoothsPositionAcrossRecentFixesAndRejectsJumps) {
  NavigationCourse course;
  course.sample({100, 179999988}, 1000);
  course.sample({100, 179999998}, 2000);
  const auto averaged = course.sample({112, -179999998}, 3000);
  EXPECT_EQ(106, averaged.lat);
  EXPECT_EQ(179999999, averaged.lon);
  const auto rejected = course.sample({10000000, 0}, 4000);
  EXPECT_EQ(averaged.lat, rejected.lat);
  EXPECT_EQ(averaged.lon, rejected.lon);
  EXPECT_EQ(-1, course.bearing());
  EXPECT_EQ(5, navigationTurn(2, 357));
  EXPECT_EQ(-5, navigationTurn(357, 2));
}

TEST(ContactNavigation, KeepsDisplayAwakeAndRestoresArrowAfterExplicitSleep) {
  Messages messages;
  receive(messages, dad, "[LOC]52.35000,13.00100");
  NavigationDevice device;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.app = &device; ctx.messages = &messages;
  AppletHost host(&display, ctx);
  NavigationApplet applet;
  TestRoot root;
  host.setRoot(&root);
  host.setAutoOffMillis(3000);
  applet.setTarget(dad, "Dad", {{52350000, 13001000}, 123, 123, false});
  host.push(&applet);
  ASSERT_EQ(&applet, host.foreground());
  auto arrowVisible = [&]() {
    return std::any_of(display.litPixels.begin(), display.litPixels.end(), [](const auto& px) {
      return px.first >= 90 && px.second >= 22 && px.second <= 44;
    });
  };
  host.loop(1);
  EXPECT_TRUE(display.isOn());
  EXPECT_FALSE(arrowVisible());
  for (uint32_t i = 1; i <= 17; ++i) {
    device.position.lat += 9;
    display.litPixels.clear();
    host.loop(1 + i * 1000);
  }
  EXPECT_TRUE(display.isOn());
  ASSERT_TRUE(arrowVisible());

  host.requestSleep();
  host.loop(18001);
  EXPECT_FALSE(display.isOn());
  host.loop(40001);
  host.wakeDisplay();
  display.litPixels.clear();
  host.loop(40002);
  EXPECT_EQ(&applet, host.foreground());
  EXPECT_TRUE(arrowVisible());

  host.dispatch(InputEvent::Back);
  EXPECT_EQ(&root, host.foreground());
  host.loop(44002);
  EXPECT_FALSE(display.isOn());
}

TEST(ContactNavigation, EstimatesArrivalOnlyWhileClosingTheGap) {
  NavigationApproach approach;
  EXPECT_EQ(0u, approach.sample(90, 0));
  EXPECT_EQ(0u, approach.sample(85, 5000));
  EXPECT_EQ(2u, approach.sample(80, 10000));
  EXPECT_EQ(0u, approach.sample(90, 15000));
  EXPECT_EQ(0u, approach.sample(60, 35000));  // GPS gap discards the old window.
  approach.reset();
  EXPECT_EQ(0u, approach.sample(89, 40000));
  EXPECT_EQ(0u, approach.sample(86, 55000));  // Slow drift gives no ETA.
}

TEST(ContactNavigation, NearbyCueDoesNotFlickerAroundThreshold) {
  NavigationApproach approach;
  approach.sample(28, 1000);
  EXPECT_FALSE(approach.nearby());
  approach.sample(25, 2000);
  EXPECT_TRUE(approach.nearby());
  approach.sample(30, 3000);
  EXPECT_TRUE(approach.nearby());
  approach.sample(41, 4000);
  EXPECT_FALSE(approach.nearby());
}

TEST(ContactNavigation, FollowsNewerLiveSharesFromTheSameChatButKeepsWaypointsFixed) {
  Messages messages;
  receive(messages, dad, "[LOC]52.35000,13.00100", 123);
  NavigationDevice device;
  FakeDisplayDriver display;
  Canvas canvas(&display);
  NavigationApplet applet;
  AppletContext ctx; ctx.app = &device; ctx.messages = &messages;
  applet.onStart(ctx);
  auto frame = [&]() {
    display.litPixels.clear();
    applet.onRender(canvas);
    return display.litPixels;
  };
  const char* close = "[LOC]52.34500,13.00100";
  applet.setTarget(dad, "Dad", {{52350000, 13001000}, 123, 123, false});
  const auto original = frame();
  EXPECT_FALSE(applet.updateLiveTarget(mom, close, 124, 124));
  EXPECT_FALSE(applet.updateLiveTarget(dad, "Meet at [LOC]52.34500,13.00100", 124, 124));
  EXPECT_FALSE(applet.updateLiveTarget(dad, "[LOC]91.0,13.0", 124, 124));
  EXPECT_TRUE(applet.updateLiveTarget(dad, close, 122, 124));
  EXPECT_EQ(original, frame());
  EXPECT_TRUE(applet.updateLiveTarget(dad, close, 124, 124));
  EXPECT_NE(original, frame());
  applet.setTarget(dad, "Dad", {{52350000, 13001000}, 123, 123, true});
  EXPECT_FALSE(applet.updateLiveTarget(dad, close, 125, 125));
  EXPECT_EQ(original, frame());
  applet.onStop();
  EXPECT_FALSE(applet.updateLiveTarget(dad, close, 126, 126));
}

TEST(ContactNavigation, LocationMenuUsesVisibleInboundDirectMessages) {
  for (int scenario = 0; scenario < 4; ++scenario) {
    Messages svc;
    NavigationDevice device;
    FakeDisplayDriver display;
    const ConvoKey key = scenario == 2 ? channelKey(0) : dad;
    svc.room = scenario == 1;
    if (scenario == 3) svc.sendText(key, "50.203786, 8.576806");
    else receive(svc, key, "50.203786, 8.576806");
    AppletContext ctx; ctx.messages = &svc; ctx.app = &device;
    AppletHost host(&display, ctx);
    MessageThreadApplet thread;
    thread.setTarget(key, "Dad");
    host.setRoot(&thread);
    host.loop(1);
    host.dispatch(InputEvent::Select);
    host.dispatch(InputEvent::Select);
    EXPECT_EQ(scenario == 0, host.foreground() == &navigationApplet()) << scenario;
    if (scenario == 0) {
      host.loop(1001);
      ASSERT_EQ(1, device.positionReads);
      svc.store.setVisibilityFilter([](const ConvoKey&, void*) { return false; }, nullptr);
      host.loop(2001);
      EXPECT_EQ(1, device.positionReads);
      host.dispatch(InputEvent::Back);
      ASSERT_EQ(&thread, host.foreground());
      svc.store.setVisibilityFilter(nullptr, nullptr);
      host.dispatch(InputEvent::Select);
      svc.store.setVisibilityFilter([](const ConvoKey&, void*) { return false; }, nullptr);
      host.dispatch(InputEvent::Select);
      EXPECT_EQ(&thread, host.foreground());
    }
  }
}

TEST(ContactNavigation, DisplaysLiveLocationOnlyWithGpsEnabled) {
  NavigationDevice device;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.app = &device;
  NavigationApplet location;
  location.onStart(ctx);
  Canvas canvas(&display);
  device.enabled = false;
  location.onRender(canvas);
  EXPECT_EQ(0, device.positionReads);
  EXPECT_EQ(0, device.detailReads);
  device.enabled = true;
  device.fixed = false;
  display.fills.clear();
  location.onRender(canvas);
  const auto searching = display.fills.size();
  EXPECT_EQ(1, device.detailReads);
  device.gpsDetails.satellites = 0;
  display.fills.clear();
  location.onRender(canvas);
  EXPECT_NE(searching, display.fills.size());
  device.fixed = true;
  display.fills.clear();
  location.onRender(canvas);
  EXPECT_EQ(3, device.positionReads);
  EXPECT_EQ(3, device.detailReads);
  EXPECT_NE(searching, display.fills.size());
  EXPECT_LE(canvas.textWidth(fontCaption(), "-90.000000, -180.000000"), canvas.width());

  device.gpsDetails.satellites = -1;
  display.fills.clear();
  location.onRender(canvas);
  const auto positionOnly = display.fills.size();
  device.gpsDetails = {0, 300, 45000};   // Sea level; speed below the motion threshold.
  display.fills.clear();
  location.onRender(canvas);
  const auto withAltitude = display.fills.size();
  EXPECT_GT(withAltitude, positionOnly);
  device.gpsDetails.speedMilliKnots = 2600;
  display.fills.clear();
  location.onRender(canvas);
  const auto withCourse = display.fills.size();
  EXPECT_GT(withCourse, withAltitude);
  device.gpsDetails.courseMilliDegrees = -1;
  display.fills.clear();
  location.onRender(canvas);
  EXPECT_GT(display.fills.size(), withAltitude);
  EXPECT_LT(display.fills.size(), withCourse);
}

TEST(ContactNavigation, ShowsSatellitesWithoutReplacingTheLocationAge) {
  Messages messages;
  receive(messages, dad, "[LOC]52.35000,13.00100");
  NavigationDevice device;
  device.gpsDetails.satellites = 12;
  FakeDisplayDriver display, expected;
  Canvas canvas(&display), reference(&expected);
  AppletContext ctx; ctx.app = &device; ctx.messages = &messages;
  NavigationApplet location;
  location.setTarget(dad, "Dad", {{52350000, 13001000}, 123, 123, false});
  location.onStart(ctx);
  location.onRender(canvas);
  const int y = canvas.height() - canvas.lineHeight(fontCaption());
  reference.drawText(fontCaption(), canvas.width() - 2, y, "12 sat", DisplayDriver::LIGHT, TextAlign::Right);
  EXPECT_TRUE(std::search(display.fills.begin(), display.fills.end(), expected.fills.begin(),
                          expected.fills.end(), [](const auto& a, const auto& b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
  }) != display.fills.end());
  EXPECT_TRUE(std::any_of(display.fills.begin(), display.fills.end(), [y](const auto& fill) {
    return fill.y >= y && fill.x < 10;
  }));
}

TEST(Questions, ParseTrimsAndPreservesUtf8) {
  Question q;
  ASSERT_TRUE(parseQuestion(" ?Dinner | Pizza | Pasta ", q));
  EXPECT_STREQ("Dinner", q.prompt()); EXPECT_EQ(2, q.count);
  EXPECT_STREQ("Pasta", q.answer(1));
  ASSERT_TRUE(parseQuestion("?Hungry? | 🍕 | | Gemüse", q));
  EXPECT_STREQ("🍕", q.answer(0)); EXPECT_STREQ("Gemüse", q.answer(1));
}
TEST(Questions, RejectsMalformedAndOversizedInput) {
  Question q;
  for (const char* s : {"", "hello", "?Dinner", "?Dinner | Pizza", "? | A | B",
                       "?Q|1|2|3|4|5|6|7", "Dad: ?Q|A|B"}) EXPECT_FALSE(parseQuestion(s, q)) << s;
  std::string s = "?" + std::string(157, 'x') + "|a|b";
  EXPECT_FALSE(parseQuestion(s.c_str(), q));
  EXPECT_FALSE(parseQuestion(nullptr, q));
}
TEST(Questions, SelectedAnswerTargetsSenderAndSurvivesReopening) {
  Messages svc; Storage storage; receive(svc, dad, "?Dinner | Pizza | Pasta");
  MessageView m; ASSERT_TRUE(svc.getMessage(dad, 0, m));
  QuestionApplet q; ASSERT_TRUE(q.setQuestion(dad, m, "Dad"));
  AppletContext ctx; ctx.messages = &svc; ctx.storage = &storage; q.onStart(ctx);
  q.onInput(InputEvent::NavDown); q.onInput(InputEvent::Select);
  EXPECT_EQ(1, svc.sends); EXPECT_STREQ("Pasta", svc.lastSent.c_str());
  EXPECT_TRUE(dad.equals(svc.lastSentKey));
  q.onInput(InputEvent::Select); EXPECT_EQ(1, svc.sends);
  ASSERT_TRUE(svc.getMessage(dad, 0, m));
  QuestionApplet reopened; ASSERT_TRUE(reopened.setQuestion(dad, m, "Dad"));
  reopened.onStart(ctx); reopened.onInput(InputEvent::Select);
  EXPECT_EQ(1, svc.sends);
}
TEST(Questions, FailedSendCanRetryAndRevokedQuestionCannotReply) {
  Messages svc; receive(svc, dad, "?Dinner|Pizza|Pasta");
  MessageView m; ASSERT_TRUE(svc.getMessage(dad, 0, m));
  QuestionApplet q; ASSERT_TRUE(q.setQuestion(dad, m, "Dad"));
  AppletContext ctx; ctx.messages = &svc; q.onStart(ctx);
  svc.fail = true; q.onInput(InputEvent::Select); EXPECT_EQ(0, svc.sends);
  svc.fail = false; q.onInput(InputEvent::Select); EXPECT_EQ(1, svc.sends);
  svc.store.setVisibilityFilter([](const ConvoKey&, void*) { return false; }, nullptr);
  q.onInput(InputEvent::Select); EXPECT_EQ(1, svc.sends);
}
TEST(Questions, DoesNotInterpretChannelOrOutboundMessages) {
  QuestionApplet q; MessageView m{}; m.kind = KIND_INBOUND; m.text = "?Q|A|B";
  EXPECT_FALSE(q.setQuestion(channelKey(0), m, "Dad"));
  m.outbound = true; EXPECT_FALSE(q.setQuestion(dad, m, "Dad"));
}
TEST(Questions, ReplyFromThreadReturnsAfterBriefConfirmation) {
  Messages svc; receive(svc, dad, "?Dinner|Pizza|Pasta");
  FakeDisplayDriver display; AppletContext ctx; ctx.messages = &svc;
  AppletHost host(&display, ctx); MessageThreadApplet thread;
  thread.setTarget(dad, "Dad"); host.setRoot(&thread);
  EXPECT_EQ(&questionApplet(), host.foreground());
  host.loop(1);
  host.dispatch(InputEvent::NavDown); host.dispatch(InputEvent::Select);
  EXPECT_STREQ("Pasta", svc.lastSent.c_str());
  host.loop(2);
  ASSERT_EQ(&questionApplet(), host.foreground());
  host.loop(1502);
  EXPECT_EQ(&thread, host.foreground());
  EXPECT_EQ(1, svc.sends);
}

TEST(Questions, ReplyFromBannerReturnsToSenderWithoutDuplicatingThread) {
  Messages svc; receive(svc, dad, "?Dinner|Pizza|Pasta");
  receive(svc, mom, "Hi", 124);
  FakeDisplayDriver display; AppletContext ctx; ctx.messages = &svc;
  TestRoot root; AppletHost host(&display, ctx);
  host.setRoot(&root);
  auto& thread = messageThreadApplet();
  thread.setTarget(mom);
  host.push(&thread);
  NotificationApplet notification;
  notification.raise(&svc, dad);
  host.push(&notification);
  host.dispatch(InputEvent::NavRight);
  ASSERT_EQ(&questionApplet(), host.foreground());
  host.loop(1000);
  host.dispatch(InputEvent::Select);
  EXPECT_STREQ("Pizza", svc.lastSent.c_str());
  host.loop(1100);
  ASSERT_EQ(&questionApplet(), host.foreground());
  host.loop(2500);
  EXPECT_EQ(&thread, host.foreground());
  EXPECT_TRUE(thread.shows(dad));
  EXPECT_EQ(1, thread.focusedIndexForTest());
  EXPECT_EQ(2, host.depth());
  host.dispatch(InputEvent::Back);
  EXPECT_EQ(&root, host.foreground());
}

TEST(Questions, FailedReplyStaysOpenUntilRetryIsQueued) {
  Messages svc; receive(svc, dad, "?Dinner|Pizza|Pasta");
  FakeDisplayDriver display; AppletContext ctx; ctx.messages = &svc;
  TestRoot root; AppletHost host(&display, ctx);
  host.setRoot(&root);
  NotificationApplet notification;
  notification.raise(&svc, dad);
  host.push(&notification);
  host.dispatch(InputEvent::Select);
  host.loop(1000);
  svc.fail = true;
  host.dispatch(InputEvent::Select);
  host.loop(3000);
  ASSERT_EQ(&questionApplet(), host.foreground());
  EXPECT_EQ(0, svc.sends);
  svc.fail = false;
  host.dispatch(InputEvent::Select);
  host.loop(3100);
  host.loop(4500);
  EXPECT_EQ(&messageThreadApplet(), host.foreground());
  EXPECT_EQ(1, svc.sends);
}
TEST(CallBell, OnlySingleBellIsSpecial) {
  EXPECT_TRUE(isCallBell("🔔")); EXPECT_TRUE(isCallBell(" \t🔔️\n"));
  for (const char* s : {"", "🔔🔔", "Dad: 🔔", "Hello 🔔", "🔔 hello", "🔕"})
    EXPECT_FALSE(isCallBell(s)) << s;
  EXPECT_FALSE(isCallBell(nullptr));
}
TEST(CallBell, AnyKeyRepliesToFrozenCallerAndDuplicateDoesNotQueueTwice) {
  Messages svc; receive(svc, dad, "🔔"); receive(svc, mom, "🔔", 124);
  CallBellApplet bell;
  ASSERT_TRUE(bell.enqueue(dad, 123, "Dad")); ASSERT_TRUE(bell.enqueue(dad, 123, "Dad"));
  ASSERT_TRUE(bell.enqueue(mom, 124, "Mom"));
  AppletContext ctx; ctx.messages = &svc; bell.onStart(ctx);
  bell.onInput(InputEvent::None); EXPECT_EQ(0, svc.sends);
  bell.onInput(InputEvent::NavUp);
  EXPECT_EQ(1, svc.sends); EXPECT_TRUE(svc.lastSentKey.equals(dad));
  EXPECT_STREQ("👋 here", svc.lastSent.c_str()); EXPECT_TRUE(bell.pending());
  bell.onInput(InputEvent::Back);
  EXPECT_EQ(2, svc.sends); EXPECT_TRUE(svc.lastSentKey.equals(mom)); EXPECT_FALSE(bell.pending());
}
TEST(CallBell, SendFailureRetainsCallAndBlockedCallerGetsNoReply) {
  Messages svc; receive(svc, dad, "🔔"); CallBellApplet bell;
  bell.enqueue(dad, 123, "Dad"); AppletContext ctx; ctx.messages = &svc; bell.onStart(ctx);
  svc.fail = true; bell.onInput(InputEvent::Select); EXPECT_TRUE(bell.pending());
  svc.fail = false;
  svc.store.setVisibilityFilter([](const ConvoKey&, void*) { return false; }, nullptr);
  bell.onInput(InputEvent::Select); EXPECT_FALSE(bell.pending()); EXPECT_EQ(0, svc.sends);
}
TEST(CallBell, RingTimeoutDoesNotAcknowledge) {
  Messages svc; receive(svc, dad, "🔔"); CallBellApplet bell;
  bell.enqueue(dad, 123, "Dad"); AppletContext ctx; ctx.messages = &svc; bell.onStart(ctx);
  FakeDisplayDriver display; Canvas canvas(&display);
  canvas.setNow(1); bell.onRender(canvas); EXPECT_TRUE(bell.blocksSleep());
  canvas.setNow(45001); bell.onRender(canvas);
  EXPECT_FALSE(bell.blocksSleep()); EXPECT_TRUE(bell.pending()); EXPECT_EQ(0, svc.sends);
  bell.onInput(InputEvent::Select); EXPECT_EQ(1, svc.sends);
}
TEST(CallBell, QueueIsBoundedAndChannelsRejected) {
  CallBellApplet bell;
  EXPECT_FALSE(bell.enqueue(channelKey(0), 1, "Dad"));
  for (int i = 0; i < 4; ++i) EXPECT_TRUE(bell.enqueue(dad, i, "Dad"));
  EXPECT_FALSE(bell.enqueue(dad, 5, "Dad"));
}
TEST(NotificationPreview, FitsTwoLinesAndOpensWithRightOnThePager) {
  Messages svc;
  FakeDisplayDriver display;
  Canvas canvas(&display);
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  NotificationApplet notification;
  receive(svc, dad, "First line\nSecond line");
  notification.raise(&svc, dad);
  host.push(&notification);
  canvas.setNow(1);
  EXPECT_EQ(8000, notification.onRender(canvas));
  host.dispatch(InputEvent::NavRight);
  EXPECT_EQ(&messageThreadApplet(), host.foreground());
}

TEST(NotificationPreview, TaggedAndPlainLocationsOpenNavigationDirectly) {
  Messages svc;
  NavigationDevice device;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc; ctx.app = &device;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  NotificationApplet notification;
  uint32_t received = 123;
  for (const char* body : {"[LOC]52.52000,13.40500", "50.203786, 8.576806", "[WAY]52.52,13.405 Gate"}) {
    receive(svc, dad, body, received++);
    notification.raise(&svc, dad);
    host.push(&notification);
    host.dispatch(received == 124 ? InputEvent::Select : InputEvent::NavRight);
    ASSERT_EQ(&navigationApplet(), host.foreground());
    host.dispatch(InputEvent::Back);
    EXPECT_EQ(&root, host.foreground());
  }
}

TEST(NotificationPreview, OnlySupportedDirectLocationsOpenNavigation) {
  for (int scenario = 0; scenario < 5; ++scenario) {
    Messages svc;
    NavigationDevice device;
    FakeDisplayDriver display;
    AppletContext ctx; ctx.messages = &svc; ctx.app = &device;
    TestRoot root;
    AppletHost host(&display, ctx);
    host.setRoot(&root);
    const ConvoKey key = scenario == 0 ? channelKey(0) : dad;
    svc.room = scenario == 1;
    device.supported = scenario != 2;
    const char* body = scenario == 3 ? "[LOC]91.0,13.0" : "[LOC]52.52000,13.40500";
    if (scenario == 4) svc.sendText(key, body);
    else receive(svc, key, body);
    NotificationApplet notification;
    notification.raise(&svc, key);
    host.push(&notification);
    host.dispatch(InputEvent::Select);
    EXPECT_EQ(&messageThreadApplet(), host.foreground()) << scenario;
    host.dispatch(InputEvent::Back);
  }
}

TEST(NotificationPreview, RechecksLocationAccessBeforeOpeningNavigation) {
  Messages svc;
  NavigationDevice device;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc; ctx.app = &device;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  NotificationApplet notification;
  receive(svc, dad, "50.203786, 8.576806");
  notification.raise(&svc, dad);
  host.push(&notification);
  svc.store.setVisibilityFilter([](const ConvoKey&, void*) { return false; }, nullptr);
  host.dispatch(InputEvent::Select);
  EXPECT_EQ(&root, host.foreground());
}

TEST(NotificationPreview, ScrollsNormalMessagesAndQuestionPromptsOnThePager) {
  Messages svc;
  FakeDisplayDriver display;
  Canvas canvas(&display);
  NotificationApplet notification;
  AppletContext ctx; ctx.messages = &svc;
  notification.onStart(ctx);
  const std::string message = "The first line and then the rest of the conversation. " + std::string(106, 'z');
  const std::string prompt = "Choose what you want to eat tonight from the two choices below.";
  auto render = [&]() {
    display.litPixels.clear();
    notification.onRender(canvas);
    return display.litPixels;
  };
  auto settle = [&]() {
    for (int i = 0; i < 8; ++i) render();
    return render();
  };
  canvas.setNow(1);
  receive(svc, dad, message.c_str());
  notification.raise(&svc, dad);
  EXPECT_EQ(message, notification.previewForTest());
  const auto firstPage = render();
  canvas.setNow(2000);
  EXPECT_EQ(firstPage, render());
  canvas.setNow(2001);
  const auto movingPage = render();
  EXPECT_NE(firstPage, movingPage);
  const auto nextPage = settle();
  EXPECT_NE(movingPage, nextPage);
  EXPECT_NE(firstPage, nextPage);
  notification.onInput(InputEvent::NavUp);
  EXPECT_EQ(firstPage, settle());
  canvas.setNow(4001);
  EXPECT_EQ(firstPage, render());  // auto-scroll pauses after manual input
  notification.onInput(InputEvent::NavDown);
  EXPECT_NE(firstPage, render());
  notification.onInput(InputEvent::NavUp);
  EXPECT_EQ(firstPage, settle());
  canvas.setNow(9000);
  EXPECT_GT(notification.onRender(canvas), 0);

  receive(svc, dad, ("?" + prompt + " | Pizza | Pasta").c_str(), 124);
  notification.raise(&svc, dad);
  EXPECT_EQ(prompt, notification.previewForTest());
  const auto questionPage = render();
  canvas.setNow(11000);
  EXPECT_NE(questionPage, render());
}

TEST(TimerRequests, ScrollsLongPromptWithoutAcceptingOrDismissing) {
  Messages svc;
  FakeDisplayDriver display;
  Canvas canvas(&display);
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  TimerRequestApplet timer;
  const char* request = "%Please bring your school bag and come inside after today's game | 5m";
  receive(svc, dad, request);
  ASSERT_TRUE(timer.enqueue(dad, 123, request));
  host.push(&timer);
  timer.onRender(canvas);
  const auto firstPage = display.litPixels;
  display.litPixels.clear();
  canvas.setNow(2000);
  EXPECT_EQ(ScrollableTextPreview::FRAME_MS, timer.onRender(canvas));
  EXPECT_NE(firstPage, display.litPixels);
  host.dispatch(InputEvent::NavUp);
  for (int i = 0; i < 8; ++i) {
    display.litPixels.clear();
    timer.onRender(canvas);
  }
  EXPECT_EQ(firstPage, display.litPixels);
  EXPECT_EQ(0, svc.sends);
  EXPECT_TRUE(timer.pending());
  host.dispatch(InputEvent::Select);
  EXPECT_EQ(1, svc.sends);
  EXPECT_TRUE(timer.blocksSleep());
}

TEST(TimerRequests, RepliesToOriginalSenderOnStartAndFinishAfterHiding) {
  Messages svc;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  TimerRequestApplet timer;
  const char* first = "%Please come in | 5s";
  const char* next = "%Dinner | 1m";
  receive(svc, dad, first);
  receive(svc, mom, next, 124);
  ASSERT_TRUE(timer.enqueue(dad, 123, first));
  ASSERT_TRUE(timer.enqueue(mom, 124, next));
  host.push(&timer);
  host.loop(1000);
  host.dispatch(InputEvent::Select);
  EXPECT_EQ(1, svc.sends);
  EXPECT_TRUE(svc.lastSentKey.equals(dad));
  EXPECT_EQ("Timer started: Please come in", svc.lastSent);

  host.dispatch(InputEvent::Back);
  EXPECT_FALSE(timer.isOpen());
  EXPECT_FALSE(timer.tick(5999));
  EXPECT_EQ(1, svc.sends);
  EXPECT_TRUE(timer.tick(6000));
  EXPECT_FALSE(timer.tick(6001));
  EXPECT_EQ(2, svc.sends);
  EXPECT_TRUE(svc.lastSentKey.equals(dad));
  EXPECT_EQ("Timer finished: Please come in", svc.lastSent);

  host.push(&timer);
  host.dispatch(InputEvent::Select); // close the finished alarm
  EXPECT_EQ(2, svc.sends);
  host.push(&timer);
  host.dispatch(InputEvent::Back); // dismiss the next request
  EXPECT_EQ(3, svc.sends);
  EXPECT_TRUE(svc.lastSentKey.equals(mom));
  EXPECT_EQ("Timer dismissed: Dinner", svc.lastSent);
  EXPECT_FALSE(timer.pending());
}

TEST(TimerRequests, HomeShowsAndReopensTheRunningCountdown) {
  Messages svc;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc;
  AppletHost host(&display, ctx);
  TimerRequestApplet timer;
  HomeApplet home;
  home.setRemoteTimer(&timer);
  host.setRoot(&home);
  const char* request = "%Please come in | 5s";
  receive(svc, dad, request);
  ASSERT_TRUE(timer.enqueue(dad, 123, request));
  EXPECT_FALSE(home.onInput(InputEvent::NavUp)); // pending requests use the alert

  const auto renderHome = [&](uint32_t now) {
    display.fills.clear();
    Canvas c(&display, now);
    home.onRender(c);
    std::vector<std::array<int, 4>> frame;
    for (const auto& r : display.fills) frame.push_back({r.x, r.y, r.w, r.h});
    return frame;
  };
  const auto clockFace = renderHome(1000);
  host.push(&timer);
  host.loop(1000);
  host.dispatch(InputEvent::Select);
  host.dispatch(InputEvent::Back);
  ASSERT_EQ(&home, host.foreground());
  ASSERT_STREQ("Please come in", timer.runningName());
  EXPECT_EQ(5u, timer.remainingSeconds(1000));
  EXPECT_EQ(4u, timer.remainingSeconds(2000));

  const auto first = renderHome(1000);
  EXPECT_NE(clockFace, first);
  EXPECT_NE(first, renderHome(2000));
  host.dispatch(InputEvent::NavUp);
  ASSERT_EQ(&timer, host.foreground());
  EXPECT_EQ(1, svc.sends); // reopening doesn't start a new timer
  host.dispatch(InputEvent::Back);

  ASSERT_TRUE(timer.tick(6000));
  EXPECT_EQ(nullptr, timer.runningName());
  EXPECT_FALSE(home.onInput(InputEvent::NavUp));
  EXPECT_EQ(clockFace, renderHome(6000));
  EXPECT_STREQ("Timer finished: Please come in", svc.lastSent.c_str());
}

TEST(TimerRequests, DoublePercentRequiresAcceptance) {
  Messages svc;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  TimerRequestApplet timer;
  const char* request = "%%Please come in | 5s | chime | low";
  receive(svc, dad, request);
  ASSERT_TRUE(timer.enqueue(dad, 123, request));
  host.push(&timer);
  host.loop(1000);

  for (InputEvent ev : {InputEvent::Back, InputEvent::Cancel, InputEvent::NavLeft}) {
    host.dispatch(ev);
    EXPECT_EQ(&timer, host.foreground());
    EXPECT_TRUE(timer.pending());
  }
  EXPECT_EQ(0, svc.sends);

  host.dispatch(InputEvent::Select);
  EXPECT_TRUE(timer.blocksSleep());
  EXPECT_EQ("Timer started: Please come in", svc.lastSent);
  EXPECT_FALSE(timer.tick(5999));
  EXPECT_TRUE(timer.tick(6000));
  EXPECT_EQ("Timer finished: Please come in", svc.lastSent);
}

TEST(TimerRequests, TriplePercentStartsImmediatelyAndReplacesTheRunningTimer) {
  Messages svc;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  ctx.host = &host;
  host.setRoot(&root);
  TimerRequestApplet timer;
  timer.bind(ctx);
  const char* request = "%%%Please come in | 5s | chime | low";
  EXPECT_FALSE(timer.enqueue(dad, 123, request));  // Allowed contact without Admin access.
  EXPECT_FALSE(timer.enqueue(dad, 123, "%%%%Please come in | 5s", true));
  ASSERT_TRUE(timer.enqueue(dad, 123, request, true));
  ASSERT_TRUE(timer.tick(1000));
  EXPECT_TRUE(timer.pending());
  EXPECT_FALSE(timer.isOpen());
  EXPECT_STREQ("Please come in", timer.runningName());
  EXPECT_EQ(5u, timer.remainingSeconds(1000));
  EXPECT_EQ("Timer started: Please come in", svc.lastSent);
  host.push(&timer);
  EXPECT_FALSE(timer.pending());
  host.dispatch(InputEvent::Back);

  ASSERT_TRUE(timer.enqueue(mom, 124, "%%%Dinner | 10s", true));
  ASSERT_TRUE(timer.tick(2000));
  EXPECT_STREQ("Dinner", timer.runningName());
  EXPECT_EQ(10u, timer.remainingSeconds(2000));
  EXPECT_EQ("Timer started: Dinner", svc.lastSent);
  MessageView oldTimerStatus;
  ASSERT_TRUE(svc.getMessage(dad, 1, oldTimerStatus));
  EXPECT_STREQ("Timer stopped: Please come in", oldTimerStatus.text);
  EXPECT_FALSE(timer.tick(6000));  // The old deadline has no effect.
  EXPECT_TRUE(timer.tick(12000));
  EXPECT_EQ("Timer finished: Dinner", svc.lastSent);
}

TEST(TimerRequests, AdminCanWithdrawRequiredRequestsAndStopTheHiddenCountdown) {
  Messages svc;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  ctx.host = &host;
  host.setRoot(&root);
  TimerRequestApplet timer;
  timer.bind(ctx);
  const char* waiting = "%%Mandatory | 5s";
  receive(svc, dad, waiting);
  ASSERT_TRUE(timer.enqueue(dad, 123, waiting));
  ASSERT_TRUE(timer.stopRemote(mom, 1000));
  EXPECT_FALSE(timer.pending());
  EXPECT_EQ(2, svc.sends);
  MessageView reply;
  ASSERT_TRUE(svc.getMessage(mom, 0, reply));
  EXPECT_STREQ("Timer stopped: Mandatory", reply.text);

  const char* running = "%Optional | 5s";
  receive(svc, dad, running, 124);
  ASSERT_TRUE(timer.enqueue(dad, 124, running));
  host.push(&timer);
  host.loop(2000);
  host.dispatch(InputEvent::Select);
  host.dispatch(InputEvent::Back);
  ASSERT_STREQ("Optional", timer.runningName());
  ASSERT_TRUE(timer.stopRemote(dad, 3000));
  EXPECT_FALSE(timer.runningName());
  EXPECT_FALSE(timer.pending());
  EXPECT_FALSE(timer.tick(7000));
  EXPECT_FALSE(timer.stopRemote(dad, 7000));
  EXPECT_EQ(4, svc.sends);  // Same Admin and sender receives one stopped reply.
  EXPECT_EQ("Timer stopped: Optional", svc.lastSent);
}

TEST(TimerRequests, RetriesTemporarySendFailureWithoutDelayingCountdown) {
  Messages svc;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  TimerRequestApplet timer;
  const char* request = "%Snack | 1s";
  receive(svc, dad, request);
  ASSERT_TRUE(timer.enqueue(dad, 123, request));
  host.push(&timer);
  host.loop(1000);
  svc.fail = true;
  host.dispatch(InputEvent::Select);
  EXPECT_TRUE(timer.tick(2000));
  EXPECT_EQ(0, svc.sends);
  svc.fail = false;
  EXPECT_FALSE(timer.tick(3000));
  ASSERT_EQ(2, svc.sends);

  MessageView msg;
  ASSERT_TRUE(svc.getMessage(dad, 1, msg));
  EXPECT_STREQ("Timer started: Snack", msg.text);
  ASSERT_TRUE(svc.getMessage(dad, 2, msg));
  EXPECT_STREQ("Timer finished: Snack", msg.text);
}

TEST(TimerRequests, LongUtf8NameFitsTheReplyLimit) {
  Messages svc;
  FakeDisplayDriver display;
  AppletContext ctx; ctx.messages = &svc;
  TestRoot root;
  AppletHost host(&display, ctx);
  host.setRoot(&root);
  TimerRequestApplet timer;
  const std::string title = std::string(142, 'a') + "🍕 and more";
  const std::string request = "%" + title + "|1s";
  receive(svc, dad, request.c_str());
  ASSERT_TRUE(timer.enqueue(dad, 123, request.c_str()));
  host.push(&timer);
  host.dispatch(InputEvent::Back);
  EXPECT_EQ("Timer dismissed: " + std::string(142, 'a'), svc.lastSent);
  EXPECT_LE(svc.lastSent.size(), size_t(MAX_TEXT));
}

TEST(ChildPagerStore, RetriesMatchTimestampAndBodyWithoutHidingNewMessages) {
  Messages svc; receive(svc, dad, "🔔");
  EXPECT_TRUE(svc.store.hasInbound(dad, 123, "🔔", strlen("🔔")));
  EXPECT_FALSE(svc.store.hasInbound(mom, 123, "🔔", strlen("🔔")));
  EXPECT_FALSE(svc.store.hasInbound(dad, 124, "🔔", strlen("🔔")));
  EXPECT_FALSE(svc.store.hasInbound(dad, 123, "Hey", 3));
}
int main(int argc, char** argv) { ::testing::InitGoogleTest(&argc, argv); return RUN_ALL_TESTS(); }
