// Menu definition for daily-work.yaml: which function is on which key.
// Adjust names, icons (Material Design Icons code points) and the screens below.
// Every icon used here must also be listed in the `mdi_40` font glyphs in daily-work.yaml.
#pragma once

#include <cstdint>
#include <cstring>

namespace menu {

enum Category : uint8_t { CAT_NONE = 0, CAT_HA = 1, CAT_TOOLS = 2, CAT_WORK = 3 };

enum Item : uint8_t {
  NONE = 0,
  // Home Assistant
  CAMERAS,
  AUTOMATIONS,
  EV,
  ENERGY,
  SWITCHES,
  LIGHTS,
  SCENES,
  MORE_HA,
  BACK_HA,
  // Tools
  CLOCK,
  TIMER,
  ALARM,
  CALENDAR,
  CALC,
  // Work
  MAIL,
  TIME_TRACKING,
  TEAMS_MUTE,
  FOCUS,
  SNIPPET,
  ITEM_COUNT,
};

// Screens of the 5 extension keys (E1..E5); the host keys H1..H4 always show the categories
enum Screen : uint8_t { START = 0, HA_1, HA_2, TOOLS, WORK, SCREEN_COUNT };

// Detail views with their own LVGL page
enum View : uint8_t { VIEW_MENU = 0, VIEW_EV, VIEW_TIMER, VIEW_CALC };

struct ItemInfo {
  const char *key;   // name for the Home Assistant actions notify_key / clear_key
  const char *icon;  // UTF-8 encoded MDI code point
  const char *name;
  Category category;
  uint16_t hue;  // LED colour for notifications (0 red, 30 orange, 120 green, 210 blue)
};

inline const ItemInfo &info(Item item) {
  static const ItemInfo ITEMS[ITEM_COUNT] = {
      {"", "", "", CAT_NONE, 0},
      {"cameras", "\U000F07AE", "Kameras", CAT_HA, 200},
      {"automations", "\U000F06A9", "Automation", CAT_HA, 200},
      {"ev", "\U000F0B6C", "E-Auto", CAT_HA, 120},
      {"energy", "\U000F1A73", "Energie", CAT_HA, 50},
      {"switches", "\U000F0A1A", "Schalter", CAT_HA, 200},
      {"lights", "\U000F1253", "Leuchten", CAT_HA, 45},
      {"scenes", "\U000F03D8", "Szenen", CAT_HA, 280},
      {"", "\U000F0142", "Mehr", CAT_HA, 0},
      {"", "\U000F0141", "Zurück", CAT_HA, 0},
      {"clock", "\U000F0150", "Uhrzeit", CAT_TOOLS, 210},
      {"timer", "\U000F051B", "Timer", CAT_TOOLS, 0},
      {"alarm", "\U000F0020", "Wecker", CAT_TOOLS, 30},
      {"calendar", "\U000F0E17", "Termine", CAT_TOOLS, 30},
      {"calculator", "\U000F00EC", "Rechner", CAT_TOOLS, 210},
      {"mail", "\U000F01F0", "E-Mails", CAT_WORK, 210},
      {"time_tracking", "\U000F0FA9", "Zeit", CAT_WORK, 120},
      {"teams", "\U000F036D", "Teams Mute", CAT_WORK, 0},
      {"focus", "\U000F04FE", "Fokus 25", CAT_WORK, 280},
      {"snippet", "\U000F09ED", "Signatur", CAT_WORK, 210},
  };
  return ITEMS[item < ITEM_COUNT ? item : NONE];
}

inline const Item *screen_items(uint8_t screen) {
  static const Item SCREENS[SCREEN_COUNT][5] = {
      /* START */ {CLOCK, TIMER, EV, ENERGY, CALENDAR},
      /* HA_1  */ {CAMERAS, AUTOMATIONS, EV, ENERGY, MORE_HA},
      /* HA_2  */ {SWITCHES, LIGHTS, SCENES, NONE, BACK_HA},
      /* TOOLS */ {CLOCK, CALC, TIMER, ALARM, CALENDAR},
      /* WORK  */ {MAIL, TIME_TRACKING, TEAMS_MUTE, FOCUS, SNIPPET},
  };
  return SCREENS[screen < SCREEN_COUNT ? screen : START];
}

inline Category screen_category(uint8_t screen) {
  switch (screen) {
    case HA_1:
    case HA_2:
      return CAT_HA;
    case TOOLS:
      return CAT_TOOLS;
    case WORK:
      return CAT_WORK;
    default:
      return CAT_NONE;
  }
}

inline uint8_t category_screen(Category category) {
  return category == CAT_HA ? HA_1 : category == CAT_TOOLS ? TOOLS : category == CAT_WORK ? WORK : START;
}

/// Item id for a notification name, NONE if unknown
inline Item item_from_name(const char *name) {
  for (uint8_t i = 1; i < ITEM_COUNT; i++) {
    const char *key = info(static_cast<Item>(i)).key;
    if (key[0] != '\0' && strcmp(key, name) == 0)
      return static_cast<Item>(i);
  }
  return NONE;
}

inline uint32_t bit(Item item) { return 1u << item; }

/// Notification bits of all items in a category
inline uint32_t category_mask(Category category) {
  uint32_t mask = 0;
  for (uint8_t i = 1; i < ITEM_COUNT; i++) {
    if (info(static_cast<Item>(i)).category == category)
      mask |= bit(static_cast<Item>(i));
  }
  return mask;
}

}  // namespace menu
