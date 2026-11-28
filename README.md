# MishmeshChild

<p align="center">
  <img src="mishmesh/docs/img/logo.png" alt="mishmesh" width="420">
</p>

<p align="center"><b>A standalone MeshCore pager for kids.</b></p>

<p align="center">
  <a href='https://ko-fi.com/W3V222VPDT' target='_blank'><img height='36' style='border:0px;height:36px;' src='https://storage.ko-fi.com/cdn/kofi6.png?v=6' border='0' alt='Buy Me a Coffee at ko-fi.com' /></a>
</p>

MishmeshChild combines
[MeshCore mishmesh](https://github.com/burakcan/MeshCore-mishmesh),
[MeshCore-child-companion](https://github.com/burakcan/MeshCore-child-companion),
and [MeshCore Solo](https://github.com/MarekZegare4/MeshCore-Solo) into a
standalone MeshCore pager for kids. Mishmesh provides the on-device messaging,
contacts, keypad, and settings. Child Companion inspired the parent controls,
questions, and call bell. Solo inspired GPS navigation, timed adverts, and
private Live Share.

### Child pager features

- **Parent controls:** a PIN-protected **Child mode** switch enables the simpler
  pager interface and limits messaging to allowed contacts. Unknown contacts and
  public channels are blocked in Child mode.
- **Display language:** open **Settings → Display → Display language**
  for English, Deutsch, Français, Español, or Português. Turn off Child mode
  in Parent controls to access Settings. The keyboard layout is a separate
  setting, and mesh commands use the same syntax in every language.
  [Fixed language builds](#fixed-language-builds) use less flash and have no
  language picker.
- **Home:** press Left for Messages or Right for the latest approved chat.
  The chat opens at its newest unread message when one is available.
- **Questions:** send a prompt such as `?Dinner | Pizza | Pasta`; the child
  chooses an answer and it is sent back to you. The alert shows only the prompt
  and opens the answer choices directly. After the reply is queued, the pager
  briefly confirms the answer and returns to the conversation.
- **Named timers:** send `%Please come in | 5m`. Accepting shows a large
  countdown, and the alarm shows the original name. The manual Clock timer
  can run at the same time. Chats show the question prompt or timer name.
  Send `%%Please come in | 5m` when the child must start the timer. The request
  has no dismiss option, and the countdown begins when the child presses OK.
  An Admin can send `%%%Please come in | 5m` to start it immediately or
  `!timer stop` to stop the message timer.
- **Admin access:** give one allowed contact permission to change settings by
  direct message. Use `!child on` or `!child off` to switch modes. Admin commands
  also cover GPS, volume, retries, quick replies, the PIN, and the time zone.
  Setting confirmations go to the sender and stay out of the pager's inbox.
- **Call bell:** send one `🔔` to ring the pager and show that Dad is calling.
  The child can reply with `👋 here` from a key press. Add
  `| chime | low` to choose a tone and volume for a bell or timer.
- **Delivery:** unsent direct messages retry automatically while the route is
  unavailable.
- **GPS navigation:** choose **Navigate** on a location message to see the
  distance and a walking-direction arrow. Follow a parent's latest `[LOC]`
  update or use `[WAY]` for a fixed meetup spot. See the
  [message examples](#gps-navigation-examples).
- **Location sharing:** configure **Auto-advert** and private **Live Share** in
  **Settings → Location sharing** or the PIN-protected **Parent controls**.
  Auto-advert can broadcast GPS when **Public GPS** is enabled. Live Share
  sends timed `[LOC]` updates to one chat contact. From an Admin contact,
  send `!share status` to check settings, `!share live 2h` to receive private
  updates for two hours, or `!share live off` to stop. See all
  [remote location commands](docs/child-pager.md#remote-location-sharing).
- **Brain Training:** open **Apps → Brain Training** (**Gehirnjogging** in
  German), including in Child mode. Play unlimited rounds of 20 timed problems
  from [Gehirnjogging](https://github.com/faroit/gehirnjogging) mixing addition,
  subtraction, and multiplication. After the Dr. Stöter intro, the pager shows
  your saved best time. Press OK for a 3–2–1 countdown. The keypad starts on
  **5** and moves to **✓** after the final digit. Press OK to submit, or Back
  to delete a digit. A check mark hops above the equation for a correct
  answer, and a shaking X marks a mistake. Each mistake adds five seconds.
- **Emoji:** a lightweight monochrome pixel icon set renders the bell and wave
  symbols on the small display.

See [child pager setup and behavior](docs/child-pager.md). Messaging starts
restricted; configure **Apps → Parent controls** before use.

### GPS navigation examples

Send a direct message from an allowed contact. Replace the example
coordinates with the latitude and longitude from your own map pin, in that
order. Keep the decimal points and the comma between the coordinates in any
display language.

| What you want to do | Send this | What the pager does |
| --- | --- | --- |
| Paste a pin from the MeshCore phone app | `50.203786, 8.576806` | Offers **Navigate** when the coordinate pair is the whole message. |
| Say “Come to me” | `[LOC]50.203786,8.576806` | Starts guidance to your shared position when your child chooses **Navigate**. |
| Update your position after walking a little farther | `[LOC]50.204120,8.577340` | Moves the destination if your child already has your location guide open. |
| Meet at the gate | `[WAY]50.203786,8.576806 Gate` | Guides to the gate and keeps it as the destination even if you send more `[LOC]` updates. |
| Meet at the bike racks instead | `[WAY]50.204530,8.577810 Bike racks` | Offers a new destination. Your child chooses **Navigate** on this message to switch. |
| Share a fixed pin with no label | `[WAY]50.203400,8.576100` | Opens the same fixed-destination guide. The text after the coordinates is optional. |
| Share a spot west of Greenwich | `[WAY]51.507410,-0.127760 Library entrance` | Uses the negative longitude as written. Labels stay in the chat, and the guide shows the sender's name. |

On the notification, press **Right** or **OK** to open the guide. You can also
select the location message in the conversation and choose **Navigate**.
With a GPS fix, walk about 12 metres in one direction to get the arrow started.
The arrow points straight toward the destination. The guide shows a rough
arrival time once the distance has been shrinking for about 15 seconds and
shows **You're close** within about 25 metres.

For automatic updates, start **Live Share** on the parent's device if it
supports private `[LOC]` messages, then open the first share on the pager.
The guide shows when the latest share arrived. If the pager's GPS is off, a
parent can turn it on under **Apps → Parent controls → GPS**. An Admin contact
can also send `!gps on`, then `!share live 2h` to receive position updates
from the pager.

### Screens

MishmeshChild builds for the Seeed Wio Tracker L1 / L1 Pro with a 128×64 OLED.
The screenshots below show the child pager and the inherited Mishmesh interface.

These captures come from the MishmeshChild firmware renderer at the Wio Tracker
L1's 128×64 resolution, enlarged for readability.

| Question replies | Incoming call |
| --- | --- |
| ![Dinner question with Pizza and Pasta choices](mishmesh/docs/img/child/question.png) | ![Incoming call from Dad with a bell and reply prompt](mishmesh/docs/img/child/call.png) |

| Timer request | Active countdown | Timer alarm |
| --- | --- | --- |
| ![Please come in timer request showing five minutes](mishmesh/docs/img/child/timer-request.png) | ![Please come in timer counting down](mishmesh/docs/img/child/timer-countdown.png) | ![Please come in timer showing Time's up](mishmesh/docs/img/child/timer-done.png) |

![Brain Training shows an animated check mark or X after each answer](mishmesh/docs/img/child/brain-training.gif)

### Mishmesh interface

<table>
  <tr>
    <td align="center"><img src="mishmesh/docs/img/home.png" width="240"><br><sub>Home</sub></td>
    <td align="center"><img src="mishmesh/docs/img/appmenu.png" width="240"><br><sub>App menu</sub></td>
    <td align="center"><img src="mishmesh/docs/img/contacts.png" width="240"><br><sub>Contacts</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="mishmesh/docs/img/contact_detail.png" width="240"><br><sub>Contact detail</sub></td>
    <td align="center"><img src="mishmesh/docs/img/chat.png" width="240"><br><sub>Conversation</sub></td>
    <td align="center"><img src="mishmesh/docs/img/quickreplies.png" width="240"><br><sub>Quick replies</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="mishmesh/docs/img/keypad.png" width="240"><br><sub>Keypad</sub></td>
    <td align="center"><img src="mishmesh/docs/img/repeater.png" width="240"><br><sub>Repeater status</sub></td>
    <td align="center"><img src="mishmesh/docs/img/settings.png" width="240"><br><sub>Settings</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="mishmesh/docs/img/clock_stopwatch.png" width="240"><br><sub>Stopwatch</sub></td>
    <td align="center"><img src="mishmesh/docs/img/clock_timer.png" width="240"><br><sub>Timer</sub></td>
    <td align="center"><img src="mishmesh/docs/img/clock_alarm.png" width="240"><br><sub>Alarm</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="mishmesh/docs/img/clock_world.png" width="240"><br><sub>World clock</sub></td>
    <td></td>
    <td></td>
  </tr>
</table>

### mishmesh features

- **Messaging** - direct messages, channels, and room servers, with delivery
  status, auto-retry, and path reset when a route goes stale.
- **Text entry** - Nokia-style multi-tap keypad with symbols and emoji, in 18
  keyboard layouts. Latin (English, German, French, Spanish, Italian,
  Portuguese, Swedish, Norwegian, Turkish, Polish, Czech, Hungarian) and
  Cyrillic (Russian, Ukrainian, Belarusian, Bulgarian, Serbian, Macedonian).
  Channel keys get a hex-only pad.
- **Contacts** - favourites and per-kind tabs (people, repeaters, rooms),
  rename, ping, telemetry requests, and path management.
- **Repeater management** - log in to a repeater and configure it from the
  device: settings, access list, neighbours, region.
- **Clock** - stopwatch, timer, alarm, and a world clock with DST-aware
  timezones.
- **Airtime** - live duty-cycle and airtime usage against the TX budget.
- **Adverts and sharing** - send adverts and share contacts/channels as QR.
- **Settings on-device** - radio config (frequency, bandwidth, spreading
  factor, TX power), screen sleep, sound, and timezone.
- **First-boot onboarding** - a short wizard for name, region, and time.

### Translating the interface

Edit the UTF-8 gettext catalogs in [mishmesh/locale](mishmesh/locale). Keep
OLED labels short and preserve format placeholders. With GNU gettext tools
installed, run `python3 mishmesh/locale/generate.py` to validate the catalogs
and regenerate the firmware tables. Ordinary firmware builds use the checked-in
tables.

When adding interface text, wrap the English label with `L10N`. Use
`L10N_MARK` for static labels that are translated when drawn. Run
`python3 mishmesh/locale/generate.py --extract` to update the template, then
merge it into each catalog with `msgmerge --update`. Fill in the translations,
run the generator again, and include the generated files in the change.
Fixed-width OLED labels can include a source comment such as
`TRANSLATORS: OLED max 124 px (Caption).` to enforce their pixel budget.
Keep mesh commands, arguments, and parent-facing automatic replies out of
the display catalog.

### Install

Choose a firmware ZIP from [Releases](../../releases) for your display language
(`en`, `de`, `fr`, `pt`, or `es`) and companion connection. Choose `ble` for
Bluetooth or `usb` for wired serial. Both builds run as standalone pagers.

Use the ZIP as an application update in a compatible Nordic DFU tool. For
USB drag-and-drop, build the UF2 from source or convert the downloaded ZIP
using the converter included in this repository. From the repository root,
replace `firmware.zip` with the path to the downloaded ZIP.

```sh
unzip -p firmware.zip firmware.bin > firmware.bin
python3 bin/uf2conv/uf2conv.py firmware.bin -c -b 0x27000 -f 0xADA52840 -o MishmeshChild.uf2
```

1. Plug the board into USB.
2. Double-tap reset to mount the bootloader drive.
3. Copy the UF2 to the mounted drive. The board reboots into MishmeshChild.

The firmware updates the application and preserves existing settings, contacts,
and messages.

### Building from source

A PlatformIO project. With the repo cloned:

```sh
pio run -e WioTrackerL1_companion_radio_usb_mishmesh-child -t upload   # or _ble_mishmesh-child
```

Package the `.uf2` / `.zip` like a release does (lands in `out/`):

```sh
sh build.sh build-firmware WioTrackerL1_companion_radio_ble_mishmesh-child
```

### Fixed language builds

The default build includes all five display languages. To build a smaller
image, set `MISHMESH_UI_LANGUAGE` to `en`, `de`, `fr`, `pt`, or `es` at
compile time. For example, this builds German for BLE.

```sh
PLATFORMIO_BUILD_FLAGS="-DMISHMESH_UI_LANGUAGE=de" \
  pio run -e WioTrackerL1_companion_radio_ble_mishmesh-child
```

To build and package all five languages for BLE and USB, run:

```sh
python3 mishmesh/locale/build_release.py
```

Pass `--language de --transport ble` to package only that combination. The
script creates a folder for each language under
`out/MishmeshChild-<version>-languages` with verified UF2 and DFU ZIP files
and SHA-256 checksums. It also writes a flash usage report. All variants
retain the same keyboards, message glyphs, and mesh command syntax.
Flashing a fixed language image keeps the saved language preference so it
can be restored by flashing the multilingual image again.

### Maintaining the fork

MishmeshChild uses its own version from `mishmesh/ChildVersion.h`. The boot
splash and About screen identify the fork and its Mishmesh base. The firmware
filename includes the MishmeshChild, Mishmesh, and MeshCore versions, plus the
connection type and display language.

Keep the fork's `upstream` branch at the selected unmodified Mishmesh release.
Fetch new releases from [upstream Mishmesh](https://github.com/burakcan/MeshCore-mishmesh),
fast-forward `upstream` to the chosen tag, and merge that branch into the
fork's `main`. Build the five languages for BLE and USB before tagging the next
MishmeshChild release as `child-vX.Y.Z`. Attach the packaged DFU ZIPs from `out/` when
creating the GitHub release and record the exact upstream tag and commit
in its notes. The v0.1.0 base is Mishmesh `mishmesh-v1.7.0` (`1809e674`).

The fixed language switch and packager live with the child localization
catalogs. The size optimization and USB class flags apply only to the two
Wio Tracker L1 child targets. Upstream release workflows, flash layout, and
on-device storage keys are shared with the multilingual build.

### Emoji

Source builds include a monochrome emoji set based on
[Shuqi Khor’s Pixel Icons](https://github.com/shuqikhor/pixel-icons).
An optional local EmojiMania overlay is described in the
[emoji build guide](docs/mishmesh-emoji-overlay.md).

### How mishmesh fits

The framework lives under [`mishmesh/`](./mishmesh); a thin adapter in
[`examples/companion_radio/ui-mishmesh/`](./examples/companion_radio/ui-mishmesh)
bridges it to the companion app without touching `main.cpp`. Screens are `Applet`
subclasses on a fixed stack managed by `AppletHost`; all drawing goes through
`Canvas`. Text and icons are bitmap fonts rendered with mcufont (Nokia Cellphone
FC, Tom Thumb, hand-edited Cyrillic, Pixelarticons); the logo wordmark is set in the
LastPriestess pixel
font by Christina Antoinette Neofotistou.

Font sources and reproducible generators live in
[`mishmesh/text/fonts`](./mishmesh/text/fonts). Run `build_cyrillic.py` to rebuild
the Cyrillic ranges and `preview_fonts.py` to render review sheets. Open
`font_editor.html` directly from disk to edit `Body.c`, `Subtitle.c`, or
`Caption.c`; the single-file editor does not require a web server.

### AI disclosure

It's mixed. I use AI a lot at work. Side projects are a way for me to keep my
programming skills alive. This project contains a mix of manually written and AI
generated (but manually reviewed) code. I used it more heavily in brainstorming
ideas and discovering the original codebase. Don't use this if you're a purist.

---

## About MeshCore

mishmesh is a fork of **MeshCore**, a lightweight, portable C++ library for
multi-hop packet routing over LoRa and other packet radios. The mesh core, the
companion firmware, supported hardware and the flasher, the phone/web apps, and the
protocol documentation all come from that project. For anything about MeshCore
itself, see the upstream repository:

**https://github.com/meshcore-dev/MeshCore**

## License

MIT, the same as MeshCore.
