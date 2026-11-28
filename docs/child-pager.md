# Child pager

The mishmesh companion firmware provides PIN-protected parent controls, question
buttons, call bells, and automatic delivery retries. The message formats follow
[MeshCore-child-companion](https://github.com/burakcan/MeshCore-child-companion).

The firmware bundles 45 monochrome 9×9 emoji glyphs based on
[Pixel Icons](../mishmesh/text/pixel-icons/README.md), including the bell and a
waving-hand adaptation. They appear in messages and the emoji picker. This is a
selected set; unsupported emojis still show a placeholder.

## Parent setup

1. Finish the device's normal radio setup. Use the same radio settings as the
   parent's MeshCore device.
2. Open **Apps → Parent controls** and choose a six-digit PIN. Up/down changes
   a digit; press selects the next digit and submits the sixth. Enter it again
   to confirm. Left/right moves between digits.
3. Keep **Child mode** on. Select **Add allowed contact** and
   select the parent's chat contact. Existing contacts and recently heard adverts
   are available here; send an advert from the parent's device if it is missing.
   The key suffix next to the name helps distinguish devices with the same name.
4. Add any other trusted chat contacts, then select **Lock parent controls** or
   leave the screen. Send a test direct message in both directions.

Up to 32 full public keys can be approved. Adding, importing, renaming or marking
a contact as a favourite does not approve it. The parent menu also removes
approved contacts and changes the PIN. **Child mode** switches the pager between
the child home screen with restricted messaging and the regular Mishmesh
interface. Turning it off keeps the allowlist and Admin switches for the next
time you turn it on. Unlocking the menu leaves the current mode active.

The menu locks when it closes, sleeps, is covered by another screen, or after two
minutes. Incorrect PINs incur a 30-second wait. There is also a 30-second wait
after reboot, preventing rebooting from skipping the delay. The PIN is stored as
a salted hash. Changes are saved before they take effect; corrupt policy storage
blocks communication.

Fresh devices start with no approved contacts and block messages until setup.
While restricted, only approved chat contacts can send or receive direct
messages. Channels and room posts are blocked, including saved channel history.
No Public channel is seeded. Unknown adverts are kept only in the temporary
discovery list for the unlocked parent menu; they do not auto-add contacts,
appear in the child's discovery list, or trigger a notification. Companion-app
configuration commands cannot bypass these controls. Previously saved hidden
conversations remain on flash, so disabling the restriction can reveal them.

The PIN controls this firmware's settings; it is not secure boot or protection
against physically erasing/reflashing the device. After an erase, a parent must
set up the PIN and approved contacts again.

## Questions

Send an ordinary direct message from an approved contact:

```text
?Dinner | Pizza | Pasta
```

Opening the question shows its choices. Up/down selects an answer; press sends
the selected text, for example `Pasta`, back to the sender. Selecting a question
in older history also opens its choices. After a reply is queued, the pager
briefly shows the confirmation and returns to the conversation. Answer state
is saved, so reopening an answered question does not send it twice. If sending
cannot be queued, the child
can try again; a reply marked failed after reboot can also be retried.

Use two to six nonempty choices within MeshCore's 160-byte message limit. Spaces
around the prompt and answers are trimmed; UTF-8 text is preserved. Malformed
questions remain ordinary messages. Only direct messages are interpreted.

## Admin access and remote commands

Enter the PIN in **Apps → Parent controls**, highlight an allowed contact, and
press Right to turn on its **Admin access** switch. Repeat for each parent's
radio. All allowed contacts can exchange messages with the pager. Each contact
with Admin access can also change settings remotely. Press Right again to turn
off Admin access for that contact. Each Admin's command history is tracked
independently, so commands from two parents can arrive in the same second.

Send these commands as ordinary direct messages from an Admin contact. The
older `!parent lock` and `!parent unlock` commands also work.
On the pager, **Apps → Help** shows the command syntax.

| Command | Effect |
| --- | --- |
| `!help` / `!help alarm` | Lists the supported commands or shows usage for a specific command. |
| `!child on` / `!child off` | Turns Child mode on or off. An Admin contact can send this command in either mode. |
| `!pin <old> <new>` | Changes the six-digit parent PIN. The sending app may retain both PINs in its sent history. |
| `!tz <minutes>` | Sets a fixed UTC offset in 15-minute increments, from −720 to +840. |
| `!time` | Reports the pager's current local date and time with its UTC offset. |
| `!alarm HH:MM [days]` | Sets and enables the Clock alarm in the pager's local time. Use 24-hour time, for example `!alarm 07:30 weekdays`. Omit the days to keep the current schedule. |
| `!alarm days <days>` | Changes the schedule while keeping the alarm time and whether it is enabled. |
| `!alarm off` | Disables the alarm and keeps the saved time and days. |
| `!alarm` or `!alarm status` | Reports whether the alarm is enabled and shows its time and days. |
| `!timer stop` | Stops the current message timer, silences its finished alarm, or cancels the next request if no timer is running. |
| `!preset <n> <text>` | Updates quick reply n or appends at the next available slot, up to 10. Omit the text to remove that entry and shift later entries up. |
| `!name <name>` | Changes the remote parent's local contact name on the pager. |
| `!retry on` / `!retry off` | Controls automatic direct message retries. |
| `!gps on` / `!gps off` | Controls the GPS receiver. The local GPS toggle is unavailable while restrictions are active. |
| `!share status` / `!help share` | Checks automatic location sharing or shows its command syntax. See [remote location sharing](#remote-location-sharing). |
| `!sound low\|mid\|high\|mute` | Sets system volume, including call bells and message timers. Send one level, for example `!sound low`. The child can also adjust volume locally. |
| `!brightness low\|mid\|high` | Sets and saves the display brightness. On the Wio Tracker L1 OLED, open the top settings panel from Home and select the sun tile to cycle Low, Medium, and High. The tile shows one, two, or three marks beneath the sun. |

The pager sends setting confirmations, status replies, and command errors
privately to the sender. These replies stay out of the pager's inbox and chat
history. Named timer updates such as `Timer started: Please come in` still
appear in the conversation. Administrative replies are sent once. If a reply
doesn't arrive, send the command again from the parent device.

Use `daily`, `weekdays` (Monday to Friday), `weekends`, or a comma-separated
list such as `mon,wed,fri` with no spaces. On the pager, open **Clock → Alarm →
Days**. Each toggle saves immediately, and Back returns to the alarm.
Keep at least one day selected. Use **Enabled** to turn the alarm off.
Replies to PIN changes never include either PIN. An allowed contact with
Admin access off gets a setup reminder when it sends a command. If the pager reports that the
sender's time is out of date, sync the sending radio's clock and send a fresh
message.

## Timer requests

Send `%Please come in | 5m` as a direct message. The pager shows the prompt
above a large `5:00`. Press Select to start the countdown or Back to dismiss
the request. When the countdown ends, the pager opens its timer alarm, even
if the display is asleep. The pager replies to the sender with
`Timer started: Please come in` and then `Timer finished: Please come in`.
Dismissing a request before starting it sends `Timer dismissed: Please come in`.
Use `%%Please come in | 5m` to require acceptance. The child presses Select to
start the timer. Once it is running, Back can still hide the countdown.
An Admin can send `%%%Please come in | 5m` to start it immediately and open the
countdown. This replaces any running message timer. The earlier sender receives
`Timer stopped: …`, and the new sender receives the usual start and finish replies.

Send `!timer stop` from an Admin contact to stop a running message timer or
silence its finished alarm. With no active timer, it cancels the next pending
request. The pager replies `Timer stopped: …` to the Admin and to the original
sender if different. Other queued requests and the manual Clock timer remain available.

Use a whole number followed by `s`, `m`, or `h` (up to eight hours).
The text before the separator is the timer name. After Select, the pager
keeps the name and large countdown on screen. Back hides the full view while
the timer runs. Home shows the timer name and countdown in place of the clock
and date. Press Up on Home to reopen the full view. You can still start a
separate manual timer in **Clock**.
When the message timer finishes, the pager shows its name with **Time's up!**.
Additional message requests wait until the current message timer is dismissed.

## Call bell

Send `🔔` as a direct message. The display wakes and shows **Calling**, a
large bell, and the caller's contact name. Any key queues `👋 here` back to
that caller. A failed enqueue
keeps the alert open for another press.

The bell repeats about every 3.5 seconds for up to 45 seconds. After that it
stops ringing but keeps the prompt. The default alarm tone follows system
volume. Up to four calls can wait in order. Additional bells remain
ordinary messages in history. Each queued call keeps its own reply target.

### Sound for a single alert

Append a tone, a volume, or both to the DM. For example,
`🔔 | chime | low` uses a quiet chime, and `%Please come in | 5m | ding`
uses Ding for the expiry alarm. Use `mute` for a visual alert.

Available tones are `ring`, `chime`, `ding`, `arpeggio`, `nokia`, and
`bigben`. Available volumes are `low`, `mid`, `high`, and `mute`. An
omitted tone uses the pager's default for that alert. An omitted volume
follows system volume. System mute silences all of these choices.

## GPS navigation

When a direct message from an approved contact contains a location such as
`[LOC]52.52000,13.40500` or a plain coordinate pair such as
`50.203786, 8.576806`, press Right or Select on the **Navigate** notification.
You can also press Select on the message in the conversation and choose **Navigate**.
The pager shows the distance and when it received the location. While the
guide is open, newer `[LOC]` messages from the same contact update the target
automatically. For a fixed meetup spot, send `[WAY]52.52000,13.40500 Gate`.

With a GPS fix, start walking to establish a heading. The arrow is relative to
your direction of travel. The guide uses recent GPS points to steady the arrow
and keeps the last reliable heading when you stop. The screen stays awake
while the guide is open. The arrow points straight toward the shared point, so keep
following paths you can safely walk. After you have been getting closer for
about 15 seconds, the guide shows a rough arrival time. Within about 25 m, it
shows **You're close**. You can use the received time to tell how recent the
contact's position is.
When GPS is enabled, **Apps → GPS location** shows the pager's coordinates and
elevation when available. While moving, it also shows speed and direction of
travel. The coordinates also appear on Home. Home, the navigation guide, and
the GPS app show the number of satellites the receiver is using when recent
data is available, including while it searches for a fix.
Use the quick settings drawer or **Parent controls → GPS** to control GPS
power. In Child mode, an Admin can also use `!gps on` and `!gps off`.

## Automatic location sharing

Open **Settings → Location sharing** or enter the PIN in **Parent controls →
Location sharing**. Use OK or Left/Right to cycle interval and duration choices.

- **Auto-advert** sends a zero-hop broadcast every 30 seconds to 1 hour. It
  starts after one interval and the interval is saved across reboots. With
  **Settings → Advert → Share position** or **Parent controls → Location
  sharing → Public GPS** on, any radio that receives the advert can read the
  GPS position. The pager warns if GPS is off when you enable public sharing.
  A broadcast carries coordinates only when the device has a fresh fix.
  Set **Auto-advert** to **Off** to stop scheduled broadcasts.
- **Live Share** sends a private `[LOC]` direct message to one **Recipient**.
  In Child mode the contact must be on the allowlist. Turn on GPS, choose a
  recipient and a **Duration** (1, 2, 4, 8, or 12 hours), then select
  **Live Share** to start. If GPS is off, the pager warns and waits for you
  to turn it on and start again. The first update goes out when a fresh fix is
  available. Later updates require **Movement** (50–500 m) and the **Min.
  interval** (30 seconds to 5 minutes). **Heartbeat** optionally sends a
  fresh position every 5 or 15 minutes even while stationary.
- Select **Live Share** again to stop. The countdown starts when you start a
  session. The session also ends when time runs out, GPS is switched off, the
  recipient is changed or becomes unavailable, or the device reboots.
  Settings and the selected recipient are saved. Choose a new duration
  before starting the next session.

### Remote location sharing

Send these as direct messages from a contact with **Admin access**. For private
updates from the pager, send `!gps on`, then `!share live 2h`. The pager
sends the first update once it has a GPS fix. Send `!share live off` to stop.

| Message | Effect |
| --- | --- |
| `!share status` | Reports GPS power, the advert interval, public coordinates, Live Share time remaining, and the saved defaults. A zero interval or countdown means off. |
| `!share live 2h` | Starts private updates to the Admin who sent the command. Use `1h`, `2h`, `4h`, `8h`, or `12h`. |
| `!share live on` | Starts a private session with the saved default duration. |
| `!share live off` | Stops the current private session. |
| `!share advert 5m` | Schedules public adverts. Use `30s`, `1m`, `2m`, `5m`, `10m`, `30m`, `1h`, or `off`. |
| `!share public on` / `!share public off` | Controls whether adverts include GPS coordinates when a fix is available. Anyone receiving a GPS advert can read the coordinates. |
| `!share duration 2h` | Saves the default session duration. Use `1h`, `2h`, `4h`, `8h`, or `12h`. |
| `!share movement 100m` | Sets how far the pager must move to send another update. Use `50m`, `100m`, `250m`, or `500m`. |
| `!share interval 1m` | Sets the minimum time between updates. Use `30s`, `1m`, `2m`, or `5m`. |
| `!share heartbeat 5m` | Sends a periodic update while stationary. Use `5m`, `15m`, or `off`. |

A remote session keeps the pager's saved local recipient and default duration
for future sessions. If another contact already has an active session, an Admin
can stop it before starting a new one. Turning off GPS, rebooting, or revoking
the recipient's Admin access ends a remotely started session.

## Delivery

On-device direct messages, including question answers, bell replies, and timer
status updates, retry until acknowledged while the device remains running.
Delays start with the estimated route timeout, double, and cap at three minutes. Heard radio traffic
can bring a retry forward, with at least three seconds between attempts. Hearing
the recipient's advert schedules a retry with a fresh flood route. Route recovery
also runs every second retry. Per-chat regions apply to retransmissions.

The outbox holds eight pending direct messages. When full, sending reports
failure instead of silently dropping an older pending message. Received retries
with the same sender, timestamp and body are acknowledged without another stored
message or alert, as long as the original remains in history. Removing permission
also blocks further sends and retries to that contact.

Retry state is RAM-only, matching the reference firmware: rebooting marks old
pending messages failed; it does not silently resend them. The child can retry
failed messages explicitly. **Delivered** means a radio acknowledgement was
received; `Pasta` or `👋 here` is the separate response from the child.

## Validation

Native tests cover PIN/session persistence, failed storage, full-key matching,
channel blocking, question selection, bell targeting and timeout, duplicate
recognition, outbox limits and retry timing. The Wio Tracker L1 USB build target
is `WioTrackerL1_companion_radio_usb_mishmesh`. Physical display, buzzer and
two-device radio testing are still required before handing over the pager.
