// Constants for media-menu.yaml.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <vector>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lvgl.h>

#include "style.h"

#include "esphome/core/hal.h"

namespace media_menu {

// Same order as the LVGL pages in media-menu.yaml; the value is the page index.
enum Screen : int {
  SCREEN_MAIN = 0,
  SCREEN_MEDIA = 1,
  SCREEN_VLC = 2,
  SCREEN_BT = 3,
  SCREEN_BT_DEVICES = 4,
  SCREEN_SONOS = 5,
  SCREEN_GAMES = 6,
  SCREEN_DRAW = 7,
  SCREEN_HOME = 8,
  SCREEN_WORK = 9,
  SCREEN_OPTIONS = 10,
  SCREEN_CAR = 11,
  SCREEN_ARCADE = 12,
  SCREEN_PLAY = 13,
  SCREEN_IPTV = 14,
  SCREEN_COPILOT = 15,
  SCREEN_TIME = 16,
  SCREEN_WSB = 17,
};

// Area colours: icons in the main menu and key LEDs (hue for the LEDs, RGB for the displays)
constexpr uint16_t HUE_MEDIA = 215;
constexpr uint16_t HUE_HOME = 38;
constexpr uint16_t HUE_GAMES = 270;
constexpr uint16_t HUE_WORK = 140;
constexpr uint32_t COLOR_MEDIA = 0x5AA9FF;
constexpr uint32_t COLOR_HOME = 0xFFB020;
constexpr uint32_t COLOR_GAMES = 0xB57BFF;
constexpr uint32_t COLOR_WORK = 0x2ECC71;
constexpr uint32_t COLOR_MUTED = 0xFF4040;  // volume arc while muted

// Entries of the options list
enum Option : int {
  OPTION_BRIGHTNESS = 0,
  OPTION_DIM,
  OPTION_DIM_TIME,
  OPTION_SLEEP,
  OPTION_NIGHT,
  OPTION_SAVER,
  OPTION_LEDS,
  OPTION_LED_DIM,
  OPTION_LED_TEST,
  OPTION_HOME_RETURN,
  OPTION_HOLD,
  OPTION_COPILOT_DONE,
  OPTION_BANNER,
  OPTION_SITE,
  OPTION_SONOS,
  OPTION_INFO,
  OPTION_RESTART,
  OPTION_COUNT,
};

// Descriptions of the options: short line in the H2 detail (host only), long text over E2–E4, the keys and the
// default on E5
struct OptionText {
  const char *brief;
  const char *text;
  const char *keys;
  const char *standard;
};

inline const OptionText &option_text(int option) {
  static constexpr const char *LESS_MORE = "H3: weniger\nH4: mehr";
  static constexpr const char *PREVIOUS_NEXT = "H3: vorige\nH4: nächste";
  static const OptionText TEXTS[OPTION_COUNT] = {
      {"Helligkeit bei Bedienung",
       "Helligkeit aller Displays, solange das Keyboard bedient wird. Nach der Dimmzeit wechselt es auf die gedimmte "
       "Helligkeit, nach der Abschaltzeit geht es aus oder zeigt den Bildschirmschoner.",
       LESS_MORE, ""},
      {"Helligkeit im Leerlauf",
       "Helligkeit der Displays nach der Dimmzeit ohne Bedienung. Beim Ändern wird sie 2 Sekunden lang angezeigt. "
       "Jeder Tastendruck und der Drehregler wecken das Display wieder auf die volle Helligkeit.",
       LESS_MORE, "25 %"},
      {"Leerlauf bis zum Dimmen",
       "Zeit ohne Bedienung, nach der die Displays auf die gedimmte Helligkeit wechseln. Während der Nachtruhe dimmen "
       "sie schon nach 15 Sekunden.",
       PREVIOUS_NEXT, "1 min"},
      {"Leerlauf bis zum Abschalten",
       "Zeit ohne Bedienung, nach der die Displays ausgehen oder der Bildschirmschoner startet. In der Nachtruhe "
       "gehen sie spätestens nach einer Minute aus, auch bei der Einstellung Nie.",
       PREVIOUS_NEXT, "10 min"},
      {"Nachts früher dimmen",
       "Zeitraum, in dem die Displays schon nach 15 Sekunden dimmen und spätestens nach einer Minute ausgehen. Die "
       "Tasten-LEDs sind bei gedimmtem Display dann immer aus.",
       PREVIOUS_NEXT, "Aus"},
      {"Statt schwarzem Display",
       "Was beim Abschalten erscheint. Weiß/Schwarz wechselt die Displays gegen Nachbilder, Ambient zeigt ruhige "
       "Farben nach Tageszeit oder Wetter. Bei Aus werden die Displays nur schwarz.",
       PREVIOUS_NEXT, "Weiß/Schwarz"},
      {"Helligkeit der Tasten-LEDs",
       "Grundhelligkeit aller Tasten-LEDs am Host- und am Erweiterungsmodul. Die LEDs zeigen Bereichsfarben, "
       "Zustände und Hinweise wie wartende Chats oder einen abgelaufenen Timer.",
       LESS_MORE, "100 %"},
      {"LEDs bei gedimmtem Display",
       "Verhalten der Tasten-LEDs, solange die Displays gedimmt sind: unverändert, mitgedimmt oder aus. Während der "
       "Nachtruhe sind sie dann immer aus.",
       PREVIOUS_NEXT, "Unverändert"},
      {"Farben und LEDs prüfen",
       "Testmuster für die Tasten-LEDs: Tastenfarben, einzelne LEDs, Farbton, Helligkeit und die Werkstests der "
       "STM32-Firmware. H1 oder der Drehregler wählt den Test, der Drehreglerknopf beendet ihn.",
       "H4: Test starten", ""},
      {"Leerlauf bis Hauptmenü",
       "Kehrt nach dieser Zeit ohne Bedienung ins Hauptmenü zurück. Nicht, während VLC, Sonos oder IPTV in ihrer "
       "Ansicht abspielen, ein Arbeitszeit-Timer läuft oder eine Klingel- oder Erinnerungsanzeige offen ist.",
       PREVIOUS_NEXT, "Aus"},
      {"Ab wann lang gedrückt",
       "Wie lange eine Taste gehalten werden muss, damit der Druck als lang zählt: kurz 400 ms, normal 600 ms, lang "
       "900 ms. Ein langer Druck öffnet zum Beispiel die Optionen oder Copilot.",
       PREVIOUS_NEXT, "Normal"},
      {"Fertige Chats ausblenden",
       "Fertige Copilot-Chats verschwinden so lange nach ihrer letzten Antwort aus der Liste, dem Badge und den "
       "LEDs. Wartende und arbeitende Chats bleiben immer sichtbar. Schreibst du wieder in einen Chat, taucht er "
       "sofort wieder auf.",
       PREVIOUS_NEXT, "1 h"},
      {"Wie das Banner erscheint",
       "Sofort zeigt die Buchstaben des Banners auf einmal. Sonst erscheinen sie von oben nach unten: Split-Flap "
       "wirbelt Zeichen durch wie eine Fallblattanzeige, Fallen lässt sie hineinfallen, Zoom ploppt sie auf, "
       "Einblenden blendet sie auf. Ein längerer Text erscheint in Teilen von je 2 Sekunden.",
       PREVIOUS_NEXT, "Sofort"},
      {"Home Assistant wählen",
       "Welcher Home Assistant die Zuhause-Ansicht, Wetter und Kalender liefert. Auto wählt den Standort anhand des "
       "WLAN-Namens, auch nach einem Wechsel zwischen den Standorten.",
       PREVIOUS_NEXT, "Auto"},
      {"Raum neu suchen",
       "Vergisst den gemerkten Sonos-Raum. Die Sonos-Ansicht sucht beim nächsten Öffnen neu nach Lautsprechern. Zur "
       "Sicherheit löst erst ein zweiter Druck innerhalb von 3 Sekunden aus.",
       "H4 zweimal: vergessen", ""},
      {"Netzwerk, System und mehr", "Zustand des Keyboards auf vier Seiten: Netzwerk, System, Verbindungen und Sonstiges wie Erweiterungsmodul, "
           "Kalender- und Wetterabruf.",
       "H4: nächste Seite", ""},
      {"Keyboard neu starten",
       "Startet das Keyboard neu, alle Einstellungen bleiben erhalten. Zur Sicherheit löst erst ein zweiter Druck "
       "innerhalb von 3 Sekunden aus.",
       "H4 zweimal: Neustart", ""},
  };
  return TEXTS[option >= 0 && option < OPTION_COUNT ? option : 0];
}

// Tests in the LED test of the options
enum LedTest : int {
  LED_TEST_KEYS = 0,   // A different colour per key
  LED_TEST_SINGLE,     // One of the 14 LEDs of the host module, bypassing the key mapping
  LED_TEST_HUE,        // All keys in one adjustable colour
  LED_TEST_LEVEL,      // All keys white with adjustable brightness
  LED_TEST_FACTORY_1,  // Built-in test patterns of the STM32 firmware
  LED_TEST_FACTORY_2,
  LED_TEST_OFF,
  LED_TEST_COUNT,
};

// HID Consumer page (0x0C) usages, sent by BT-Control
constexpr uint16_t KEY_NEXT = 0x00B5;
constexpr uint16_t KEY_PREVIOUS = 0x00B6;
constexpr uint16_t KEY_FAST_FORWARD = 0x00B3;
constexpr uint16_t KEY_REWIND = 0x00B4;
constexpr uint16_t KEY_STOP = 0x00B7;
constexpr uint16_t KEY_PLAY_PAUSE = 0x00CD;
constexpr uint16_t KEY_MUTE = 0x00E2;
constexpr uint16_t KEY_VOLUME_UP = 0x00E9;
constexpr uint16_t KEY_VOLUME_DOWN = 0x00EA;

// Keyboard shortcuts of the Arbeit area (HID keyboard page 0x07), sent over Bluetooth like the media keys
constexpr uint8_t MOD_CTRL = 0x01;
constexpr uint8_t MOD_SHIFT = 0x02;
constexpr uint8_t MOD_GUI = 0x08;  // Windows key
constexpr uint8_t HID_K = 0x0E;
constexpr uint8_t HID_L = 0x0F;
constexpr uint8_t HID_M = 0x10;
constexpr uint8_t HID_O = 0x12;
constexpr uint8_t HID_F20 = 0x6F;

// Ticker speed in pixels per second (LVGL default: 40)
constexpr uint32_t SCROLL_SPEED = 25;

// List rows: the selected one scrolls a text that is too long, the others end in "...".
// Only changes the mode when needed, since setting it restarts the scrolling.
inline void set_row_scrolling(lv_obj_t *row, bool scroll) {
  const lv_label_long_mode_t mode = scroll ? LV_LABEL_LONG_MODE_SCROLL_CIRCULAR : LV_LABEL_LONG_MODE_DOTS;
  if (lv_label_get_long_mode(row) != mode) {
    // For scrolling labels LVGL reads the animation duration as a speed
    lv_obj_set_style_anim_duration(row, lv_anim_speed_clamped(SCROLL_SPEED, 300, 20000), LV_PART_MAIN);
    lv_label_set_long_mode(row, mode);
  }
}

inline void disable_scrolling(lv_obj_t *obj) {
  lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scrollbar_mode(obj, LV_SCROLLBAR_MODE_OFF);
  for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
    disable_scrolling(lv_obj_get_child(obj, i));
}

// Gauge along the screen edge: up the left side, over the rounded top, down the right side; open at the bottom
// for the press marks. The container (128×128) gets a grey track and the coloured indicator as children.
// The press marks continue the same rounded frame along the bottom, EDGE_GAP below the end of the sides.
constexpr int32_t EDGE_RADIUS = 18, EDGE_WIDTH = 6, EDGE_GAP = 4, EDGE_SIZE = 128;
constexpr int32_t EDGE_BOTTOM = EDGE_SIZE - EDGE_RADIUS - EDGE_GAP;

inline void edge_parts(lv_obj_t *parent, uint32_t rgb) {
  for (int i = 0; i < 5; i++) {
    lv_obj_t *part;
    if (i % 2 == 1) {
      part = lv_arc_create(parent);
      lv_obj_set_size(part, 2 * EDGE_RADIUS, 2 * EDGE_RADIUS);
      lv_obj_set_pos(part, i == 1 ? 0 : EDGE_SIZE - 2 * EDGE_RADIUS, 0);
      lv_arc_set_bg_angles(part, 0, 0);
      style::arc_opa(part, LV_OPA_TRANSP, LV_PART_MAIN);
      lv_obj_set_style_arc_width(part, EDGE_WIDTH, LV_PART_INDICATOR);
      lv_obj_set_style_arc_rounded(part, false, LV_PART_INDICATOR);
      style::arc_color(part, lv_color_hex(rgb), LV_PART_INDICATOR);
      style::bg_opa(part, LV_OPA_TRANSP, LV_PART_KNOB);
      lv_obj_set_style_pad_all(part, 0, LV_PART_KNOB);
      lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
      lv_arc_set_angles(part, i == 1 ? 180 : 270, i == 1 ? 270 : 360);
    } else {
      part = lv_obj_create(parent);
      lv_obj_set_style_border_width(part, 0, LV_PART_MAIN);
      lv_obj_set_style_radius(part, 0, LV_PART_MAIN);
      lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
      style::bg_opa(part, LV_OPA_COVER, LV_PART_MAIN);
      style::bg_color(part, lv_color_hex(rgb), LV_PART_MAIN);
      if (i == 2) {
        lv_obj_set_pos(part, EDGE_RADIUS, 0);
        lv_obj_set_size(part, EDGE_SIZE - 2 * EDGE_RADIUS, EDGE_WIDTH);
      } else {
        lv_obj_set_pos(part, i == 0 ? 0 : EDGE_SIZE - EDGE_WIDTH, EDGE_RADIUS);
        lv_obj_set_size(part, EDGE_WIDTH, EDGE_BOTTOM - EDGE_RADIUS);
      }
    }
    lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
  }
}

// permille: 0–1000 of the length, negative hides the gauge
inline void set_edge(lv_obj_t *container, int permille, uint32_t rgb) {
  if (lv_obj_has_flag(container, LV_OBJ_FLAG_HIDDEN) != (permille < 0))
    lv_obj_set_flag(container, LV_OBJ_FLAG_HIDDEN, permille < 0);
  if (permille < 0)
    return;
  if (lv_obj_get_child_count(container) == 0) {
    edge_parts(container, 0x2C323D);
    edge_parts(container, rgb);
  }
  constexpr float SIDE = EDGE_BOTTOM - EDGE_RADIUS, TOP = EDGE_SIZE - 2 * EDGE_RADIUS,
                  CORNER = 1.5708f * (EDGE_RADIUS - EDGE_WIDTH / 2.0f);
  const float lengths[5] = {SIDE, CORNER, TOP, CORNER, SIDE};
  float left = (SIDE * 2 + TOP + CORNER * 2) * std::max(0, std::min(1000, permille)) / 1000.0f;
  for (int i = 0; i < 5; i++) {
    lv_obj_t *part = lv_obj_get_child(container, 5 + i);
    const float share = std::max(0.0f, std::min(1.0f, left / lengths[i]));
    left -= lengths[i];
    lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, share <= 0.0f);
    if (i % 2 == 1) {
      const int32_t start = i == 1 ? 180 : 270;
      style::arc_angles(part, start, start + int32_t(std::lround(90 * share)));
      style::arc_color(part, lv_color_hex(rgb), LV_PART_INDICATOR);
      continue;
    }
    const int32_t length = std::lround(lengths[i] * share);
    if (i == 0) {
      lv_obj_set_pos(part, 0, EDGE_BOTTOM - length);
      lv_obj_set_height(part, length);
    } else if (i == 2) {
      lv_obj_set_width(part, length);
    } else {
      lv_obj_set_height(part, length);
    }
    style::bg_color(part, lv_color_hex(rgb), LV_PART_MAIN);
  }
}

// Press marks along the bottom of a key: left corner, bottom line, right corner, measured along that path.
// A mark is a transparent container (128 wide, BOTTOM_HEIGHT high, at y = BOTTOM_Y of the key) whose children
// draw parts of that path.
constexpr int32_t BOTTOM_HEIGHT = 2 * EDGE_RADIUS, BOTTOM_Y = EDGE_SIZE - BOTTOM_HEIGHT;
constexpr float BOTTOM_CORNER = 1.5708f * (EDGE_RADIUS - EDGE_WIDTH / 2.0f), BOTTOM_LINE = EDGE_SIZE - 2 * EDGE_RADIUS,
                BOTTOM_LENGTH = 2 * BOTTOM_CORNER + BOTTOM_LINE, BOTTOM_MID = BOTTOM_LENGTH / 2;
// Short press: a dash in the middle, as long as the orange dash printed on the key caps. Long press: dotted
// extensions up into both corners; holding the key grows the dash along them.
constexpr float DASH_HALF = 15, HINT_GAP = 5, HINT_DOT = 3, HINT_DOT_GAP = 4;
constexpr uint32_t MARK_GREY = 0x4A5A64;

// One child drawing a part of the path: an arc for a corner (index 0 left, 2 right) or a rectangle for the line (1)
inline lv_obj_t *bottom_part(lv_obj_t *container, int segment) {
  lv_obj_t *part;
  if (segment != 1) {
    part = lv_arc_create(container);
    lv_obj_set_size(part, 2 * EDGE_RADIUS, 2 * EDGE_RADIUS);
    lv_obj_set_pos(part, segment == 0 ? 0 : EDGE_SIZE - 2 * EDGE_RADIUS, 0);
    lv_arc_set_bg_angles(part, 0, 0);
    style::arc_opa(part, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(part, EDGE_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(part, false, LV_PART_INDICATOR);
    style::bg_opa(part, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(part, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
  } else {
    part = lv_obj_create(container);
    lv_obj_set_style_border_width(part, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(part, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
    style::bg_opa(part, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_y(part, BOTTOM_HEIGHT - EDGE_WIDTH);
    lv_obj_set_height(part, EDGE_WIDTH);
  }
  lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
  return part;
}

// Shows from..to (path positions, clipped to the segment) on a part made by bottom_part
inline void show_bottom_part(lv_obj_t *part, int segment, float from, float to, uint32_t rgb) {
  const float starts[3] = {0, BOTTOM_CORNER, BOTTOM_CORNER + BOTTOM_LINE};
  const float lengths[3] = {BOTTOM_CORNER, BOTTOM_LINE, BOTTOM_CORNER};
  const float a = std::max(0.0f, std::min(lengths[segment], from - starts[segment]));
  const float b = std::max(0.0f, std::min(lengths[segment], to - starts[segment]));
  if (segment == 1) {
    const int32_t x = EDGE_RADIUS + std::lround(a), width = std::lround(b) - std::lround(a);
    lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, width <= 0);
    lv_obj_set_x(part, x);
    lv_obj_set_width(part, std::max<int32_t>(width, 1));
    style::bg_color(part, lv_color_hex(rgb), LV_PART_MAIN);
    return;
  }
  // Left corner from the side (180°) down to the bottom (90°), right corner from the bottom (90°) up to 0°
  const int32_t base = segment == 0 ? 180 : 90;
  const int32_t start = base - std::lround(90 * b / BOTTOM_CORNER), end = base - std::lround(90 * a / BOTTOM_CORNER);
  lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, end <= start);
  style::arc_angles(part, start, end);
  style::arc_color(part, lv_color_hex(rgb), LV_PART_INDICATOR);
}

// Draws from..to with three children (left corner, line, right corner) starting at child index first
inline void set_bottom(lv_obj_t *container, float from, float to, uint32_t rgb, uint32_t first = 0) {
  while (lv_obj_get_child_count(container) < first + 3)
    bottom_part(container, int(lv_obj_get_child_count(container) - first));
  for (int i = 0; i < 3; i++)
    show_bottom_part(lv_obj_get_child(container, first + i), i, from, to, rgb);
}

// The short press dash in the middle
inline void set_dash(lv_obj_t *container, uint32_t rgb) {
  set_bottom(container, BOTTOM_MID - DASH_HALF, BOTTOM_MID + DASH_HALF, rgb);
}

// Long press hint: dots from beside the dash up into both corners (one child per dot, drawn once)
inline void set_hold_hint(lv_obj_t *container) {
  if (lv_obj_get_child_count(container) != 0)
    return;
  auto dot = [&](float from, float to) {
    const float middle = (from + to) / 2;
    const int segment = middle < BOTTOM_CORNER ? 0 : middle < BOTTOM_CORNER + BOTTOM_LINE ? 1 : 2;
    show_bottom_part(bottom_part(container, segment), segment, from, to, MARK_GREY);
  };
  const float inner = DASH_HALF + HINT_GAP;
  for (float end = BOTTOM_MID - inner; end - HINT_DOT >= 0; end -= HINT_DOT + HINT_DOT_GAP)
    dot(end - HINT_DOT, end);
  for (float start = BOTTOM_MID + inner; start + HINT_DOT <= BOTTOM_LENGTH; start += HINT_DOT + HINT_DOT_GAP)
    dot(start, start + HINT_DOT);
}

// Pager (VLC, IPTV with the extension): holding H2/H3 shows the previous/next five entries on E1–E5. Its frame
// runs up the left side of H2, over the tops of H2 and H3 and down the right side of H3, in a transparent
// container of 128×256 over both keys (top layer): a grey track (children 0–5) and the position in the
// playlist as a white fill from H2's left side on (children 6–11).
constexpr float PAGER_SIDE = EDGE_BOTTOM - EDGE_RADIUS, PAGER_CORNER = 1.5708f * (EDGE_RADIUS - EDGE_WIDTH / 2.0f),
                PAGER_TOP = EDGE_SIZE - EDGE_RADIUS;
constexpr float PAGER_LENGTHS[6] = {PAGER_SIDE, PAGER_CORNER, PAGER_TOP, PAGER_TOP, PAGER_CORNER, PAGER_SIDE};
constexpr float PAGER_LENGTH = 2 * (PAGER_SIDE + PAGER_CORNER + PAGER_TOP);
constexpr uint32_t PAGER_TRACK = 0x2C323D;

inline lv_obj_t *pager_part(lv_obj_t *container, int segment) {
  lv_obj_t *part;
  if (segment == 1 || segment == 4) {
    part = lv_arc_create(container);
    lv_obj_set_size(part, 2 * EDGE_RADIUS, 2 * EDGE_RADIUS);
    lv_obj_set_pos(part, segment == 1 ? 0 : EDGE_SIZE - 2 * EDGE_RADIUS, segment == 1 ? 0 : EDGE_SIZE);
    lv_arc_set_bg_angles(part, 0, 0);
    style::arc_opa(part, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(part, EDGE_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(part, false, LV_PART_INDICATOR);
    style::bg_opa(part, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(part, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
  } else {
    part = lv_obj_create(container);
    lv_obj_set_style_border_width(part, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(part, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(part, 0, LV_PART_MAIN);
    style::bg_opa(part, LV_OPA_COVER, LV_PART_MAIN);
  }
  lv_obj_remove_flag(part, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(part, LV_OBJ_FLAG_SCROLLABLE);
  return part;
}

// Shows from..to (path positions) on a part made by pager_part
inline void show_pager_part(lv_obj_t *part, int segment, float from, float to, uint32_t rgb) {
  float start = 0;
  for (int i = 0; i < segment; i++)
    start += PAGER_LENGTHS[i];
  const float length = PAGER_LENGTHS[segment];
  const int32_t a = std::lround(std::max(0.0f, std::min(length, from - start)));
  const int32_t b = std::lround(std::max(0.0f, std::min(length, to - start)));
  if (segment == 1 || segment == 4) {
    // H2: from the left side (180°) to the top (270°); H3: from the top (270°) to the right side (360°)
    const int32_t base = segment == 1 ? 180 : 270;
    const int32_t first = base + std::lround(90.0f * a / length), last = base + std::lround(90.0f * b / length);
    lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, last <= first);
    style::arc_angles(part, first, last);
    style::arc_color(part, lv_color_hex(rgb), LV_PART_INDICATOR);
    return;
  }
  lv_obj_set_flag(part, LV_OBJ_FLAG_HIDDEN, b <= a);
  if (b <= a)
    return;
  switch (segment) {
    case 0:  // up the left side of H2
      lv_obj_set_pos(part, 0, EDGE_BOTTOM - b);
      lv_obj_set_size(part, EDGE_WIDTH, b - a);
      break;
    case 2:  // over the top of H2, on into H3
      lv_obj_set_pos(part, EDGE_RADIUS + a, 0);
      lv_obj_set_size(part, b - a, EDGE_WIDTH);
      break;
    case 3:
      lv_obj_set_pos(part, a, EDGE_SIZE);
      lv_obj_set_size(part, b - a, EDGE_WIDTH);
      break;
    default:  // down the right side of H3
      lv_obj_set_pos(part, EDGE_SIZE - EDGE_WIDTH, EDGE_SIZE + EDGE_RADIUS + a);
      lv_obj_set_size(part, EDGE_WIDTH, b - a);
      break;
  }
  style::bg_color(part, lv_color_hex(rgb), LV_PART_MAIN);
}

// Fill from..to (0–1 of the whole frame) in white; draws the track the first time
inline void set_pager_fill(lv_obj_t *container, float from, float to) {
  if (lv_obj_get_child_count(container) == 0) {
    for (int i = 0; i < 6; i++)
      show_pager_part(pager_part(container, i), i, 0, PAGER_LENGTH, PAGER_TRACK);
    for (int i = 0; i < 6; i++)
      pager_part(container, i);
  }
  for (int i = 0; i < 6; i++)
    show_pager_part(lv_obj_get_child(container, 6 + i), i, from * PAGER_LENGTH, to * PAGER_LENGTH, 0xFFFFFF);
}

struct Pager {
  bool ready = false;  // the current view offers it (key_marks)
  float shown = -1;    // fill of the frame (set_pager_progress)
  bool hold = false;   // the current H2/H3 press pages when held
  int screen = -1;     // SCREEN_VLC or SCREEN_IPTV while E1–E5 show a page, -1 otherwise
  int first = 0;       // index of the entry on E1
  int vlc_item = -1;   // VLC's playing playlist item (currentplid)
  int fetch_dir = 1;   // direction of the first VLC page while its playlist loads
};

inline Pager &pager() {
  static Pager p;
  return p;
}

// Position in the playlist: up to the end of the page on E1–E5, otherwise up to the playing entry (index, -1
// unknown: only the track)
inline void set_pager_progress(lv_obj_t *frame, int screen, int count, int current) {
  auto &p = pager();
  float progress = 0;
  if (count > 0 && p.screen == screen)
    progress = float(std::min(count, p.first + 5)) / count;
  else if (count > 0 && current >= 0)
    progress = float(std::min(count, current + 1)) / count;
  if (lv_obj_get_child_count(frame) != 0 && progress == p.shown)
    return;
  p.shown = progress;
  set_pager_fill(frame, 0, progress);
}

// dir -1 previous, 1 next five; the first page starts next to the current entry (index, -1 unknown)
inline void page(int screen, int dir, int count, int current) {
  auto &p = pager();
  int first;
  if (p.screen == screen)
    first = p.first + 5 * dir;
  else
    first = current < 0 ? 0 : dir > 0 ? current + 1 : current - 5;
  p.first = std::max(0, std::min(first, count - 5));
  p.screen = screen;
}

// Keys whose short presses step through a fixed number of views: one small dot per view in the middle of the
// bottom instead of the dash, the current one coloured. mark: the short dash of the key (top layer);
// count < 2 shows the dash again.
constexpr int32_t STEP_MAX = 12;
constexpr float STEP_DOT = 4, STEP_GAP = 3;

// Draws count dots into row (a container at the bottom of a key, see BOTTOM_Y), hiding the rest
inline void draw_steps(lv_obj_t *row, int count, int current, uint32_t rgb) {
  // All dots lie on the straight line (12 dots need 81 of its 92 px)
  const float first = BOTTOM_MID - (count * STEP_DOT + (count - 1) * STEP_GAP) / 2;
  for (int i = 0; i < count; i++) {
    if (lv_obj_get_child_count(row) <= uint32_t(i))
      bottom_part(row, 1);
    const float from = first + i * (STEP_DOT + STEP_GAP);
    show_bottom_part(lv_obj_get_child(row, i), 1, from, from + STEP_DOT, i == current ? rgb : MARK_GREY);
  }
  for (uint32_t i = count; i < lv_obj_get_child_count(row); i++)
    lv_obj_add_flag(lv_obj_get_child(row, i), LV_OBJ_FLAG_HIDDEN);
}

inline lv_obj_t *step_row(lv_obj_t *parent, int32_t y) {
  lv_obj_t *row = lv_obj_create(parent);
  lv_obj_remove_style_all(row);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_pos(row, 0, y);
  lv_obj_set_size(row, 128, BOTTOM_HEIGHT);
  return row;
}

inline void set_steps(lv_obj_t *mark, int count, int current, uint32_t rgb) {
  static lv_obj_t *rows[4] = {};
  const int key = lv_obj_get_y(mark) / 128;
  if (key < 0 || key >= 4)
    return;
  lv_obj_t *&row = rows[key];
  count = std::min<int>(count, STEP_MAX);
  if (row == nullptr) {
    if (count < 2)
      return;
    row = step_row(lv_obj_get_parent(mark), lv_obj_get_y(mark));
    // Right after the dash, so later top layer widgets (e.g. the screen saver) still cover it
    lv_obj_move_to_index(row, lv_obj_get_index(mark) + 1);
  }
  const bool steps = count >= 2 && !lv_obj_has_flag(mark, LV_OBJ_FLAG_HIDDEN);
  // Only redraw on changes (called every 200 ms)
  static uint64_t shown[4] = {};
  const uint64_t signature = steps ? (uint64_t(rgb) << 24 | uint64_t(count) << 8 | uint64_t(current & 0xFF)) + 1 : 0;
  if (shown[key] == signature)
    return;
  shown[key] = signature;
  lv_obj_set_flag(row, LV_OBJ_FLAG_HIDDEN, !steps);
  // The dash stays responsible for "pressable"; while steps show it is only transparent
  style::opa(mark, steps ? LV_OPA_TRANSP : LV_OPA_COVER, LV_PART_MAIN);
  if (steps)
    draw_steps(row, count, current, rgb);
}

// U+E000 in the text fonts: a 16 x 10 px Swedish flag (5:2:9 across, 4:2:4 down) as an image glyph, e.g. before
// waste appointments in Stenkulla. A tiny font of its own becomes the fallback of each text font.
constexpr uint32_t FLAG_GLYPH = 0xE000;

inline const lv_image_dsc_t *flag_image() {
  constexpr int W = 16, H = 10;
  static uint16_t pixels[W * H];
  static lv_image_dsc_t image{};
  if (image.data == nullptr) {
    const uint16_t blue = lv_color_to_u16(lv_color_hex(0x006AA7)), yellow = lv_color_to_u16(lv_color_hex(0xFECC00));
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        pixels[y * W + x] = x == 5 || x == 6 || y == 4 || y == 5 ? yellow : blue;
    image.header.magic = LV_IMAGE_HEADER_MAGIC;
    image.header.cf = LV_COLOR_FORMAT_RGB565;
    image.header.w = W;
    image.header.h = H;
    image.header.stride = W * 2;
    image.data_size = sizeof(pixels);
    image.data = reinterpret_cast<const uint8_t *>(pixels);
  }
  return &image;
}

inline void install_flag_glyph(const lv_font_t *font) {
  static lv_font_t flag{};
  if (flag.get_glyph_dsc == nullptr) {
    flag.get_glyph_dsc = [](const lv_font_t *, lv_font_glyph_dsc_t *dsc, uint32_t letter, uint32_t) {
      if (letter != FLAG_GLYPH)
        return false;
      const lv_image_dsc_t *image = flag_image();
      dsc->is_placeholder = 0;
      dsc->adv_w = image->header.w + 4;  // the gap to the title
      dsc->box_w = image->header.w;
      dsc->box_h = image->header.h;
      dsc->ofs_x = 0;
      dsc->ofs_y = 1;
      dsc->format = LV_FONT_GLYPH_FORMAT_IMAGE;
      dsc->gid.src = image;
      return true;
    };
    flag.get_glyph_bitmap = [](lv_font_glyph_dsc_t *dsc, lv_draw_buf_t *) -> const void * { return dsc->gid.src; };
    flag.line_height = 10;
    flag.subpx = LV_FONT_SUBPX_NONE;
  }
  const_cast<lv_font_t *>(font)->fallback = &flag;
}

// Small flag of the current site on Zuhause in the main menu: Sweden (blue, yellow cross) or Germany (black, red,
// gold). The 24 x 15 px flag sits in a grey 1 px frame, so the black stripe stays visible on the black tile.
inline void set_site_flag(lv_obj_t *flag, bool sweden) {
  static int shown = -1;
  if (shown == int(sweden))
    return;
  shown = sweden;
  lv_obj_clean(flag);
  auto part = [flag](int32_t x, int32_t y, int32_t width, int32_t height, uint32_t rgb) {
    lv_obj_t *obj = lv_obj_create(flag);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    style::bg_color(obj, lv_color_hex(rgb), LV_PART_MAIN);
    style::bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
  };
  constexpr int32_t W = 24, H = 15;
  if (sweden) {
    // 5:2:9 across, 4:2:4 down
    part(0, 0, W, H, 0x006AA7);
    part(8, 0, 3, H, 0xFECC00);
    part(0, 6, W, 3, 0xFECC00);
  } else {
    part(0, 0, W, 5, 0x000000);
    part(0, 5, W, 5, 0xDD0000);
    part(0, 10, W, 5, 0xFFCE00);
  }
}

// Short press dash at the bottom of an extension display (tile: its container), like short_mark_1..4 of the host
inline lv_obj_t *&ext_dash(int slot) {
  static lv_obj_t *dashes[5] = {};
  return dashes[slot];
}

inline void set_ext_dash(int slot, lv_obj_t *tile, bool pressable) {
  if (slot < 0 || slot >= 5)
    return;
  lv_obj_t *&dash = ext_dash(slot);
  if (dash == nullptr) {
    if (!pressable)
      return;
    dash = step_row(tile, BOTTOM_Y);
    set_dash(dash, MARK_GREY);
  }
  if (lv_obj_has_flag(dash, LV_OBJ_FLAG_HIDDEN) == pressable)
    lv_obj_set_flag(dash, LV_OBJ_FLAG_HIDDEN, !pressable);
}

inline bool ext_dash_shown(int slot) {
  return slot >= 0 && slot < 5 && ext_dash(slot) != nullptr && !lv_obj_has_flag(ext_dash(slot), LV_OBJ_FLAG_HIDDEN);
}

// Step dots at the bottom of an extension display (tile: its container), count < 2 hides them
inline void set_ext_steps(int slot, lv_obj_t *tile, int count, int current, uint32_t rgb) {
  static lv_obj_t *rows[5] = {};
  static uint64_t shown[5] = {};
  if (slot < 0 || slot >= 5)
    return;
  count = std::min<int>(count, STEP_MAX);
  const uint64_t signature = count >= 2 ? (uint64_t(rgb) << 24 | uint64_t(count) << 8 | uint64_t(current & 0xFF)) + 1 : 0;
  if (shown[slot] == signature)
    return;
  shown[slot] = signature;
  if (rows[slot] == nullptr) {
    if (count < 2)
      return;
    rows[slot] = step_row(tile, BOTTOM_Y);
  }
  lv_obj_set_flag(rows[slot], LV_OBJ_FLAG_HIDDEN, count < 2);
  if (count >= 2)
    draw_steps(rows[slot], count, current, rgb);
}

// CPU load per core in percent since the previous sample (at least a second apart, otherwise the previous values),
// from the run time of the idle tasks (needs CONFIG_FREERTOS_GENERATE_RUN_TIME_STATS), -1 before the second sample
struct CpuLoad {
  int core[2] = {-1, -1};
  int total = -1;
};

inline CpuLoad cpu_load() {
  static CpuLoad load;
  static uint32_t sampled_at = 0;
  static configRUN_TIME_COUNTER_TYPE last_idle[2] = {}, last_total = 0;
  if (sampled_at != 0 && esphome::millis() - sampled_at < 1000)
    return load;
  std::vector<TaskStatus_t> tasks(uxTaskGetNumberOfTasks() + 4);
  configRUN_TIME_COUNTER_TYPE total = 0;
  tasks.resize(uxTaskGetSystemState(tasks.data(), tasks.size(), &total));
  configRUN_TIME_COUNTER_TYPE idle[2] = {};
  for (const auto &task : tasks)
    for (int core = 0; core < 2; core++)
      if (task.xHandle == xTaskGetIdleTaskHandleForCore(core))
        idle[core] = task.ulRunTimeCounter;
  if (sampled_at != 0 && total > last_total) {
    const double elapsed = double(total - last_total);
    for (int core = 0; core < 2; core++)
      load.core[core] = std::clamp(int(std::lround(100 - (idle[core] - last_idle[core]) * 100 / elapsed)), 0, 100);
    load.total = (load.core[0] + load.core[1]) / 2;
  }
  sampled_at = std::max<uint32_t>(esphome::millis(), 1);
  last_total = total;
  last_idle[0] = idle[0];
  last_idle[1] = idle[1];
  return load;
}

}  // namespace media_menu
