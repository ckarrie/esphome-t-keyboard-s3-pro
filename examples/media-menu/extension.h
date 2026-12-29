// Extension module (E1–E5) for media-menu.yaml: the content of its five displays per view.
// The YAML script ext_render describes each display as a Tile; apply() only touches LVGL when a tile changed,
// so the script can run often without redrawing the panels.
#pragma once

#include <cstdint>
#include <string>

#include <lvgl.h>

namespace extension {

enum Kind : uint8_t {
  KIND_EMPTY,
  KIND_ICON,   // icon with caption, like the host keys
  KIND_INFO,   // small coloured header with a wrapped text (now playing)
  KIND_VALUE,  // drawn value of a game; colours fill the display
};

struct Tile {
  Kind kind = KIND_EMPTY;
  const char *icon = "";
  uint32_t color = 0xFFFFFF;  // icon, header or value colour
  std::string text;           // caption, info text or value
  std::string header;         // info and value tiles
  uint32_t fill = 0;          // value tiles: background colour, 0 = none
  std::string note;           // appointment tiles: small line below the header ("in 3 T")

  bool operator==(const Tile &other) const {
    return kind == other.kind && std::string(icon) == other.icon && color == other.color && text == other.text &&
           header == other.header && fill == other.fill && note == other.note;
  }
};

inline Tile icon(const char *icon, uint32_t color, const std::string &caption) {
  Tile tile;
  tile.kind = KIND_ICON;
  tile.icon = icon;
  tile.color = color;
  tile.text = caption;
  return tile;
}

inline Tile info(const std::string &header, uint32_t color, const std::string &text) {
  Tile tile;
  tile.kind = KIND_INFO;
  tile.header = header;
  tile.color = color;
  tile.text = text;
  return tile;
}

// Info tile for an appointment: small note (relative day) and the title in several smaller lines
inline Tile appointment(const std::string &header, uint32_t color, const std::string &note, const std::string &text) {
  Tile tile = info(header, color, text);
  tile.note = note;
  return tile;
}

// The labels of one extension display (see the top_layer in media-menu.yaml)
struct Widgets {
  lv_obj_t *tile;
  lv_obj_t *icon;     // mdi_64
  lv_obj_t *caption;  // text_22 at the bottom
  lv_obj_t *header;   // text_14 at the top
  lv_obj_t *body;     // text_22, wrapped, below the header
  lv_obj_t *large;    // draw_80: letters, one and two digits
  lv_obj_t *small;    // draw_56: three digits
  lv_obj_t *note;     // text_12 below the header (appointments)
  lv_obj_t *text;     // text_14, wrapped below the note (appointments)
};

inline void set_text(lv_obj_t *label, const std::string &text) {
  if (text != lv_label_get_text(label))
    lv_label_set_text(label, text.c_str());
}

inline void show(lv_obj_t *label, bool visible) {
  if (lv_obj_has_flag(label, LV_OBJ_FLAG_HIDDEN) != visible)
    return;
  if (visible)
    lv_obj_remove_flag(label, LV_OBJ_FLAG_HIDDEN);
  else
    lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
}

inline void set_color(lv_obj_t *label, uint32_t rgb) {
  lv_obj_set_style_text_color(label, lv_color_hex(rgb), LV_PART_MAIN);
}

inline void apply(int slot, const Widgets &w, const Tile &tile) {
  static Tile shown[5];
  static bool initialised[5]{};
  if (initialised[slot] && shown[slot] == tile)
    return;
  initialised[slot] = true;
  shown[slot] = tile;

  const bool value = tile.kind == KIND_VALUE;
  const bool filled = value && tile.fill != 0;
  lv_obj_set_style_bg_opa(w.tile, filled ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
  if (filled)
    lv_obj_set_style_bg_color(w.tile, lv_color_hex(tile.fill), LV_PART_MAIN);

  show(w.icon, tile.kind == KIND_ICON);
  show(w.caption, tile.kind == KIND_ICON);
  if (tile.kind == KIND_ICON) {
    set_text(w.icon, tile.icon);
    set_color(w.icon, tile.color);
    set_text(w.caption, tile.text);
  }

  show(w.header, tile.kind == KIND_INFO || value);
  set_text(w.header, tile.header);
  set_color(w.header, value ? (filled ? tile.color : 0xABC4D2) : tile.color);

  // Info text below the header; the colour name of a filled value tile in the middle
  const bool compact = tile.kind == KIND_INFO && !tile.note.empty();
  show(w.note, compact);
  show(w.text, compact);
  if (compact) {
    set_text(w.note, tile.note);
    set_text(w.text, tile.text);
  }
  const bool body = (tile.kind == KIND_INFO && !compact) || filled;
  show(w.body, body);
  if (body) {
    set_text(w.body, tile.text);
    set_color(w.body, filled ? tile.color : 0xFFFFFF);
    lv_obj_set_y(w.body, filled ? 50 : 28);
  }

  const bool digits = value && !filled;
  show(w.large, digits && tile.text.size() <= 2);
  show(w.small, digits && tile.text.size() > 2);
  if (digits) {
    lv_obj_t *label = tile.text.size() <= 2 ? w.large : w.small;
    set_text(label, tile.text);
    set_color(label, tile.color);
  }
}

}  // namespace extension
