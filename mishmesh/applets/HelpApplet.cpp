#ifdef MISHMESH_CHILD
#include <mishmesh/locale/Locale.h>
#include <mishmesh/core/Applet.h>
#include <mishmesh/core/AppletRegistry.h>
#include <mishmesh/core/Canvas.h>
#include <mishmesh/core/RemoteCommands.h>
#include <mishmesh/text/Fonts.h>
#include <mishmesh/widgets/ScrollText.h>

namespace mishmesh {
namespace {

class HelpApplet : public Applet {
public:
  HelpApplet() : Applet("Help") {}

  void onStart(AppletContext&) override {
    // Syntax stays in English for the parser, with separate localized descriptions.
    const char* const lines[] = {
      L10N("Send these as direct messages from an Admin contact."),
      remote::commands[remote::Child].usage,
      remote::commands[remote::Parent].usage,
      "!pin <old PIN> <new PIN>",
      L10N("Use six digits for each PIN."),
      "!tz <minutes>",
      L10N("UTC offset in minutes."),
      "!tz +60",
      "!preset <1-10> [reply text]",
      L10N("Omit the text to remove the preset."),
      "!name <name>",
      L10N("Set the name shown for your contact."),
      remote::commands[remote::Retry].usage,
      remote::commands[remote::Gps].usage,
      "!share status / !help share",
      "!share live 2h / !share live off",
      "!share advert 5m / !share advert off",
      "!share public on / !share public off",
      remote::commands[remote::Sound].usage,
      remote::commands[remote::Brightness].usage,
      "!alarm HH:MM [days]",
      "!alarm days <days>",
      "!alarm off / !alarm status",
      L10N("Choose when the alarm repeats."),
      "daily / weekdays / weekends / mon,wed,fri",
      "!timer stop",
      "%%%Please come in | 5m",
      L10N("Start a timer immediately."),
      "!time",
      L10N("Read the pager clock."),
      "!help [command]",
      "!help alarm",
    };
    const int count = sizeof(lines) / sizeof(lines[0]);
    static_assert(count <= ScrollText::MAX_BORROWED_LINES, "Help text exceeds scroll capacity");
    for (int i = 0; i < count; ++i) _lines[i] = lines[i];
    _text.setWrap(true);
    _text.setLines(_lines, count);
  }

  int onRender(Canvas& c) override {
    // TRANSLATORS: OLED max 122 px (Body).
    c.drawText(fontBody(), 3, 2, L10N("Remote commands"), DisplayDriver::LIGHT);
    const int top = c.lineHeight(fontBody()) + 4;
    _text.draw(c, 3, top, c.width() - 6, c.height() - top);
    return _text.needsAnimation() ? 33 : 1000;
  }

  bool onInput(InputEvent ev) override { return _text.onInput(ev); }

private:
  ScrollText _text;
  const char* _lines[ScrollText::MAX_BORROWED_LINES];
};

HelpApplet helpApplet;
MISHMESH_REGISTER_APPLET_ICON(&helpApplet, Placement::AppMenu, L10N_MARK("Help"), 11, (uint16_t)Icon::Comment);

}  // namespace
}  // namespace mishmesh
#endif
