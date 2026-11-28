#include <gtest/gtest.h>
#include <helpers/MessageAccessPolicy.h>
#include <Utils.h>
#include <string.h>
#include <mishmesh/applets/ParentControlsApplet.h>
#include <mishmesh/applets/settings/LocationSharingPanel.h>
#include <mishmesh/core/AppletHost.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/text/Fonts.h>
#include "FakeContactsService.h"
#include "FakeDisplayDriver.h"

namespace {
struct MemoryPolicy : MessageAccessPolicy::Storage {
  MessageAccessPolicy::Record saved{};
  int state = 0, changes = 0;
  bool fail = false;
  int loadAccessPolicy(MessageAccessPolicy::Record& out) override { out = saved; return state; }
  bool saveAccessPolicy(const MessageAccessPolicy::Record& r) override {
    if (fail) return false;
    saved = r; state = 1; return true;
  }
  void accessPolicyChanged() override { ++changes; }
};
struct Random : mesh::RNG {
  void random(uint8_t* dest, size_t n) override { memset(dest, 0xA5, n); }
};
struct PolicyTest : testing::Test {
  MemoryPolicy storage;
  Random rng;
  MessageAccessPolicy policy;
  uint8_t alice[32] = {1};
  void SetUp() override { policy.begin(&storage, &rng, 0); }
  void setup() { ASSERT_TRUE(policy.setPin("123456", 0)); }
};
}

TEST_F(PolicyTest, NewDevicesDenyMessagesBeforeParentSetup) {
  EXPECT_FALSE(policy.configured());
  EXPECT_FALSE(policy.allows(alice));
  EXPECT_TRUE(policy.restricted());
  EXPECT_FALSE(policy.setPin("123", 0));
  EXPECT_FALSE(policy.setPin("12345x", 0));
  setup();
  EXPECT_TRUE(policy.restricted());
  EXPECT_FALSE(policy.allows(alice));
}
TEST_F(PolicyTest, FullKeyMatchingDoesNotTrustNamesOrShortPrefixes) {
  setup();
  ASSERT_TRUE(policy.setAllowed(alice, true, 1));
  uint8_t impostor[32]; memcpy(impostor, alice, 32); impostor[31] = 1;
  EXPECT_TRUE(policy.allows(alice));
  EXPECT_FALSE(policy.allows(impostor));
  EXPECT_TRUE(policy.setAllowed(alice, true, 2));
  EXPECT_EQ(1, policy.count());
}
TEST_F(PolicyTest, LockedAndExpiredSessionsCannotChangePolicy) {
  setup(); policy.lock();
  EXPECT_FALSE(policy.setAllowed(alice, true, 1));
  EXPECT_FALSE(policy.setRestricted(false, 1));
  EXPECT_FALSE(policy.setPin("654321", 1));
  ASSERT_TRUE(policy.unlock("123456", 1));
  EXPECT_TRUE(policy.restricted());  // admin unlock never opens messaging
  EXPECT_FALSE(policy.setRestricted(false, 120001));
  EXPECT_FALSE(policy.setAllowed(alice, true, 120001));
}
TEST_F(PolicyTest, WrongPinAndRebootBothEnforceRetryDelay) {
  setup(); policy.lock();
  EXPECT_FALSE(policy.unlock("654321", 0));
  EXPECT_FALSE(policy.unlock("123456", 29999));
  EXPECT_TRUE(policy.unlock("123456", 30000));
  policy.begin(&storage, &rng, 0);
  EXPECT_FALSE(policy.unlock("123456", 0));
  EXPECT_TRUE(policy.unlock("123456", 30000));
}
TEST_F(PolicyTest, RevocationAndPinChangeSurviveReboot) {
  setup();
  ASSERT_TRUE(policy.setAllowed(alice, true, 1));
  policy.begin(&storage, &rng, 0);
  EXPECT_TRUE(policy.allows(alice));
  ASSERT_TRUE(policy.unlock("123456", 30000));
  ASSERT_TRUE(policy.setAllowed(alice, false, 30001));
  ASSERT_TRUE(policy.setPin("987654", 30002));
  policy.begin(&storage, &rng, 0);
  EXPECT_FALSE(policy.allows(alice));
  EXPECT_FALSE(policy.unlock("123456", 30000));
  EXPECT_TRUE(policy.unlock("987654", 60000));
}
TEST_F(PolicyTest, DamagedOrIncompleteStorageFailsClosed) {
  setup(); storage.saved.keys[3][20] ^= 1;
  policy.begin(&storage, &rng, 0);
  EXPECT_TRUE(policy.fault());
  EXPECT_TRUE(policy.restricted());
  EXPECT_FALSE(policy.allows(alice));
  EXPECT_FALSE(policy.setPin("123456", 50000));
  storage.state = -1;
  policy.begin(&storage, &rng, 0);
  EXPECT_TRUE(policy.restricted());
}
TEST_F(PolicyTest, FailedWriteNeverGrantsPermissionOrReportsSuccess) {
  setup(); storage.fail = true;
  EXPECT_FALSE(policy.setAllowed(alice, true, 1));
  EXPECT_FALSE(policy.allows(alice));
  EXPECT_FALSE(policy.setRestricted(false, 1));
  EXPECT_TRUE(policy.restricted());
  EXPECT_EQ(1, storage.changes);
}
TEST_F(PolicyTest, ListLimitAndRemovalPreserveOtherKeys) {
  setup(); uint8_t key[32] = {};
  for (int i = 0; i < MessageAccessPolicy::MAX_ALLOWED; ++i) {
    key[0] = i;
    ASSERT_TRUE(policy.setAllowed(key, true, 1));
  }
  ASSERT_TRUE(policy.toggleRemoteParent(MessageAccessPolicy::MAX_ALLOWED - 1, 1));
  EXPECT_TRUE(policy.isRemoteParent(key));
  key[0] = 99; EXPECT_FALSE(policy.setAllowed(key, true, 1));
  key[0] = 0; ASSERT_TRUE(policy.setAllowed(key, false, 1));
  EXPECT_FALSE(policy.contains(key));
  for (int i = 1; i < MessageAccessPolicy::MAX_ALLOWED; ++i) {
    key[0] = i; EXPECT_TRUE(policy.contains(key));
    EXPECT_EQ(i == MessageAccessPolicy::MAX_ALLOWED - 1, policy.isRemoteParent(key));
  }
}
TEST_F(PolicyTest, DelayAndSessionHandleMillisWraparound) {
  setup(); policy.lock();
  uint32_t now = 0xFFFFFF00u;
  policy.begin(&storage, &rng, now);
  EXPECT_FALSE(policy.unlock("123456", now + 29999));
  EXPECT_TRUE(policy.unlock("123456", now + 30000));
  EXPECT_TRUE(policy.unlocked(now + 30001));
  EXPECT_FALSE(policy.unlocked(now + 150000));
}


TEST_F(PolicyTest, OnlyAdminsCanClaimCommandsAndFreshnessSurvivesReboot) {
  using Result = MessageAccessPolicy::RemoteResult;
  setup();
  ASSERT_TRUE(policy.setAllowed(alice, true, 1));
  EXPECT_EQ(Result::Denied, policy.claimRemoteCommand(alice, 100));
  ASSERT_TRUE(policy.toggleRemoteParent(0, 2));
  EXPECT_EQ(Result::Accepted, policy.claimRemoteCommand(alice, 100));
  EXPECT_EQ(Result::Duplicate, policy.claimRemoteCommand(alice, 100));
  EXPECT_EQ(Result::Stale, policy.applyRemote(alice, false, 99));
  EXPECT_TRUE(policy.restricted());
  storage.fail = true;
  EXPECT_EQ(Result::SaveFailed, policy.applyRemote(alice, false, 101));
  EXPECT_TRUE(policy.restricted());
  storage.fail = false;
  EXPECT_EQ(Result::Accepted, policy.applyRemote(alice, false, 101));
  policy.begin(&storage, &rng, 0);
  EXPECT_FALSE(policy.restricted());
  EXPECT_EQ(Result::Duplicate, policy.claimRemoteCommand(alice, 101));
}

TEST_F(PolicyTest, MultipleAdminsTrackIndependentTimestampsAndPermissions) {
  using Result = MessageAccessPolicy::RemoteResult;
  const uint8_t bob[32] = {2}, carol[32] = {3};
  setup();
  ASSERT_TRUE(policy.setAllowed(alice, true, 1));
  ASSERT_TRUE(policy.setAllowed(bob, true, 1));
  ASSERT_TRUE(policy.setAllowed(carol, true, 1));
  ASSERT_TRUE(policy.toggleRemoteParent(0, 1));
  ASSERT_TRUE(policy.toggleRemoteParent(2, 1));
  EXPECT_TRUE(policy.allows(bob));
  EXPECT_EQ(Result::Denied, policy.claimRemoteCommand(bob, 100));
  EXPECT_EQ(Result::Accepted, policy.claimRemoteCommand(alice, 100));
  EXPECT_EQ(Result::Accepted, policy.claimRemoteCommand(carol, 99));
  EXPECT_EQ(Result::Accepted, policy.claimRemoteCommand(carol, 100));
  EXPECT_EQ(Result::Accepted, policy.claimRemoteCommand(alice, 101));
  ASSERT_TRUE(policy.toggleRemoteParent(0, 2));
  EXPECT_EQ(Result::Denied, policy.claimRemoteCommand(alice, 102));
  EXPECT_TRUE(policy.allows(alice));
  ASSERT_TRUE(policy.toggleRemoteParent(0, 2));
  EXPECT_EQ(Result::Duplicate, policy.claimRemoteCommand(alice, 101));
  ASSERT_TRUE(policy.setAllowed(alice, false, 2));
  ASSERT_TRUE(policy.setAllowed(alice, true, 2));
  EXPECT_FALSE(policy.isRemoteParent(alice));

  policy.begin(&storage, &rng, 0);
  EXPECT_FALSE(policy.isRemoteParent(bob));
  EXPECT_TRUE(policy.isRemoteParent(carol));
  EXPECT_EQ(Result::Duplicate, policy.claimRemoteCommand(carol, 100));
  EXPECT_EQ(Result::Accepted, policy.applyRemote(carol, false, 101));
  EXPECT_FALSE(policy.restricted());
}

TEST_F(PolicyTest, LegacyPolicyPreservesPinAllowlistAndAdminHistory) {
  using Record = MessageAccessPolicy::Record;
  using Result = MessageAccessPolicy::RemoteResult;
  const uint8_t bob[32] = {2};
  setup();
  ASSERT_TRUE(policy.setAllowed(alice, true, 1));
  ASSERT_TRUE(policy.setAllowed(bob, true, 1));
  const Record current = storage.saved;
  for (uint8_t version : {1, 2}) {
    storage.saved = current;
    storage.saved.magic[3] = version;
    if (version == 2) {
      storage.saved.reserved[0] = 2;  // Bob is the legacy Admin in the second row.
      storage.saved.remoteTimestamps[0] = 100;
    }
    const size_t prefix = offsetof(Record, remoteTimestamps) + (version == 2 ? sizeof(uint32_t) : 0);
    mesh::Utils::sha256(storage.saved.checksum, sizeof(storage.saved.checksum),
                       reinterpret_cast<const uint8_t*>(&storage.saved), prefix);
    policy.begin(&storage, &rng, 0);
    ASSERT_FALSE(policy.fault());
    EXPECT_TRUE(policy.restricted());
    EXPECT_TRUE(policy.allows(alice));
    EXPECT_TRUE(policy.allows(bob));
    EXPECT_FALSE(policy.isRemoteParent(alice));
    EXPECT_EQ(version == 2, policy.isRemoteParent(bob));
    EXPECT_EQ(version == 2 ? Result::Duplicate : Result::Denied,
              policy.claimRemoteCommand(bob, 100));
    ASSERT_TRUE(policy.unlock("123456", 30000));
    ASSERT_TRUE(policy.toggleRemoteParent(0, 30000));
    EXPECT_EQ(MessageAccessPolicy::FORMAT_VERSION, storage.saved.magic[3]);
    policy.begin(&storage, &rng, 0);
    EXPECT_TRUE(policy.isRemoteParent(alice));
    EXPECT_EQ(version == 2, policy.isRemoteParent(bob));
    EXPECT_EQ(version == 2 ? Result::Duplicate : Result::Denied,
              policy.claimRemoteCommand(bob, 100));
  }
}

TEST_F(PolicyTest, SuccessfulLocalUnlockDoesNotDelayRemotePinChange) {
  setup();
  ASSERT_TRUE(policy.setAllowed(alice, true, 1));
  policy.lock();
  ASSERT_TRUE(policy.unlock("123456", 2));
  ASSERT_TRUE(policy.toggleRemoteParent(0, 3));
  policy.lock();
  EXPECT_EQ(MessageAccessPolicy::RemoteResult::Accepted, policy.claimRemoteCommand(alice, 100));
  ASSERT_TRUE(policy.unlock("123456", 4));
  ASSERT_TRUE(policy.setPin("654321", 4));
  policy.lock();
  EXPECT_FALSE(policy.unlock("123456", 5));
  EXPECT_EQ(30u, policy.waitSeconds(5));
  EXPECT_TRUE(policy.unlock("654321", 30005));
}


namespace {
struct ParentApp : mishmesh::AppServices {
  MessageAccessPolicy* policy;
  explicit ParentApp(MessageAccessPolicy* p) : policy(p) {}
  const char* nodeName() const override { return "Pager"; }
  uint16_t batteryMillivolts() const override { return 4000; }
  uint32_t epochSeconds() const override { return 1; }
  MessageAccessPolicy* messageAccess() override { return policy; }
};
void enterPin(mishmesh::ParentControlsApplet& ui, const char* pin) {
  for (int i = 0; i < 6; ++i) {
    for (int d = 0; d < pin[i] - '0'; ++d) ui.onInput(mishmesh::InputEvent::NavUp);
    ui.onInput(mishmesh::InputEvent::Select);
  }
}
}
TEST_F(PolicyTest, ParentScreenRequiresConfirmationAndLocksOnSleep) {
  ParentApp app(&policy); FakeContactsService contacts; FakeDisplayDriver display;
  FakeContactsService::Row row; row.name = "Dad"; memcpy(row.pubkey, alice, 32);
  contacts.chats.push_back(row);
  mishmesh::AppletContext ctx; ctx.app = &app; ctx.contacts = &contacts;
  mishmesh::AppletHost host(&display, ctx); ctx.host = &host;
  mishmesh::ParentControlsApplet ui; ui.onStart(ctx);
  enterPin(ui, "123456");
  EXPECT_FALSE(policy.configured());
  enterPin(ui, "123456");
  ASSERT_TRUE(policy.configured()); ASSERT_TRUE(policy.restricted());
  EXPECT_TRUE(policy.unlocked(0));
  ui.onInput(mishmesh::InputEvent::NavDown); // Add allowed contact
  ui.onInput(mishmesh::InputEvent::Select);
  ui.onInput(mishmesh::InputEvent::Select); // Dad
  EXPECT_TRUE(policy.allows(alice));
  ui.onInput(mishmesh::InputEvent::Back); // finish adding contacts
  EXPECT_STREQ("Child mode", ui.label(0));
  EXPECT_TRUE(ui.toggleState(0));
  ui.onInput(mishmesh::InputEvent::Select);
  EXPECT_FALSE(policy.restricted());
  ui.onInput(mishmesh::InputEvent::Select);
  EXPECT_TRUE(policy.restricted());
  ui.onInput(mishmesh::InputEvent::NavUp); // wrap to the allowed contact
  ASSERT_EQ(5, ui.count());
  EXPECT_TRUE(ui.isToggle(4));
  EXPECT_FALSE(ui.toggleState(4));
  EXPECT_STREQ("Dad [00000000]", ui.label(4));
  ui.onInput(mishmesh::InputEvent::NavRight);
  EXPECT_TRUE(ui.toggleState(4));
  EXPECT_TRUE(policy.isRemoteParent(alice));
  mishmesh::Canvas canvas(&display);
  EXPECT_LE(canvas.textWidth(mishmesh::fontCaption(), "Right: Admin") +
            canvas.textWidth(mishmesh::fontCaption(), "OK: Remove") + 8, 128);
  ui.onRender(canvas);
  ui.onInput(mishmesh::InputEvent::NavRight);
  EXPECT_FALSE(ui.toggleState(4));
  EXPECT_TRUE(policy.allows(alice));
  ui.onSleep();
  EXPECT_FALSE(policy.unlocked(0));
  EXPECT_FALSE(policy.setRestricted(false, 0));
}
TEST_F(PolicyTest, ParentScreenWrongConfirmationDoesNotConfigurePin) {
  ParentApp app(&policy); mishmesh::AppletContext ctx; ctx.app = &app;
  mishmesh::ParentControlsApplet ui; ui.onStart(ctx);
  enterPin(ui, "123456"); enterPin(ui, "123457");
  EXPECT_FALSE(policy.configured());
  enterPin(ui, "123456"); enterPin(ui, "123456");
  ASSERT_TRUE(policy.configured());
  ui.onBackground(); EXPECT_FALSE(policy.unlocked(0));
  enterPin(ui, "000000");
  EXPECT_FALSE(policy.unlocked(0));
  EXPECT_TRUE(policy.restricted());
}

TEST_F(PolicyTest, LocationSharingRequiresParentPinAndFiltersRecipientsInChildMode) {
  using namespace mishmesh;
  struct App : ParentApp {
    LocationSharing sharing;
    bool publicGps = false;
    bool gpsOn = false;
    explicit App(MessageAccessPolicy* policy) : ParentApp(policy) {}
    LocationSharing* locationSharing() override { return &sharing; }
    bool gpsSupported() const override { return true; }
    bool gpsEnabled() const override { return gpsOn; }
    void setGpsEnabled(bool on) override { gpsOn = on; }
    bool shareLocationInAdvert() const override { return publicGps; }
    void setShareLocationInAdvert(bool on) override { publicGps = on; }
    const char* liveShareRecipientName(const uint8_t* key) const override {
      return key[0] ? "Approved" : nullptr;
    }
  } app(&policy);
  struct Preferences : AppletStorage {
    uint8_t load(const char*, uint8_t*, uint8_t) override { return 0; }
    bool save(const char*, const uint8_t*, uint8_t) override { return true; }
  } preferences;
  app.sharing.begin(preferences, 0);
  FakeContactsService contacts;
  FakeContactsService::Row unapproved, approved;
  unapproved.name = "Unapproved";
  unapproved.pubkey[0] = 2;
  approved.name = "Approved";
  memcpy(approved.pubkey, alice, 32);
  contacts.chats.push_back(unapproved);
  contacts.chats.push_back(approved);
  FakeDisplayDriver display;
  AppletContext ctx;
  ctx.app = &app;
  ctx.contacts = &contacts;
  AppletHost host(&display, ctx);
  ctx.host = &host;
  ParentControlsApplet parent;
  parent.onStart(ctx);
  enterPin(parent, "123456");
  enterPin(parent, "123456");
  ASSERT_TRUE(policy.setAllowed(alice, true, 0));
  ASSERT_STREQ("Location sharing", parent.label(4));
  ASSERT_STREQ("GPS", parent.label(5));
  EXPECT_FALSE(parent.toggleState(5));
  for (int i = 0; i < 4; ++i) parent.onInput(InputEvent::NavDown);
  parent.onInput(InputEvent::Select);  // location settings

  parent.onInput(InputEvent::NavDown);  // Public GPS
  parent.onInput(InputEvent::Select);
  parent.onInput(InputEvent::Select);   // Cancel by default
  EXPECT_FALSE(app.publicGps);
  parent.onInput(InputEvent::Select);
  parent.onInput(InputEvent::NavRight);
  parent.onInput(InputEvent::Select);   // Explicit confirmation
  EXPECT_TRUE(app.publicGps);
  EXPECT_FALSE(app.gpsOn);
  parent.onInput(InputEvent::NavUp);    // Auto-advert with Public GPS enabled
  parent.onInput(InputEvent::Select);
  parent.onInput(InputEvent::Select);   // Cancel warning by default
  EXPECT_EQ(0, app.sharing.setting(LocationSharing::Advert));
  parent.onInput(InputEvent::NavDown);  // Public GPS
  parent.onInput(InputEvent::NavDown);  // Live Share
  parent.onInput(InputEvent::NavDown);  // Recipient
  parent.onInput(InputEvent::Select);   // choose a recipient
  parent.onInput(InputEvent::Select);   // first eligible contact
  EXPECT_EQ(0, memcmp(alice, app.sharing.recipient(), 32));
  parent.onInput(InputEvent::NavUp);    // Live Share
  parent.onInput(InputEvent::Select);
  EXPECT_FALSE(app.sharing.active());
  EXPECT_FALSE(app.gpsOn);

  parent.onInput(InputEvent::Back);     // Parent controls
  parent.onInput(InputEvent::NavDown);  // GPS power
  parent.onInput(InputEvent::Select);
  EXPECT_TRUE(parent.toggleState(5));
  parent.onInput(InputEvent::NavUp);    // Location sharing
  parent.onInput(InputEvent::Select);
  parent.onInput(InputEvent::NavDown);  // Public GPS
  parent.onInput(InputEvent::NavDown);  // Live Share
  parent.onInput(InputEvent::Select);
  EXPECT_TRUE(app.sharing.active());

  parent.onSleep();
  EXPECT_FALSE(policy.unlocked(0));
  LocationSharingPanel general;
  general.begin(ctx);
  EXPECT_FALSE(general.onInput(InputEvent::Select));
  EXPECT_EQ(0, app.sharing.setting(LocationSharing::Advert));

  ASSERT_TRUE(policy.unlock("123456", 0));
  ASSERT_TRUE(policy.setRestricted(false, 0));
  general.begin(ctx);
  general.onInput(InputEvent::NavDown); // Live Share follows Auto-advert in Settings
  general.onInput(InputEvent::Select);
  EXPECT_FALSE(app.sharing.active());
  EXPECT_TRUE(app.publicGps);
}

int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
