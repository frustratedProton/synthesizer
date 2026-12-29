#pragma once

#include "raylib.h"
#include <algorithm>
#include <cstring>

// Juno-106 palette
constexpr Color J_PANEL = {52, 52, 56, 255};
constexpr Color J_SLOT = {20, 20, 22, 255};
constexpr Color J_BTN = {42, 42, 46, 255};
constexpr Color J_CAP = {88, 88, 94, 255};
constexpr Color J_TEXT = {240, 240, 238, 255};
constexpr Color J_HAIR = {200, 200, 198, 160};
constexpr Color J_RED = {196, 34, 43, 255};
constexpr Color J_BLUE = {62, 132, 193, 255};
constexpr Color J_LED = {255, 64, 48, 255};
constexpr Color J_CREAM{230, 208, 130, 255};

static int ui_active = -1;
static int ui_focus = -1;

static bool ui_button(int id, Rectangle r, const char *label, bool active,
                      Color btn_color = J_BTN) {
  Vector2 mouse = GetMousePosition();
  bool hovered = CheckCollisionPointRec(mouse, r);
  bool clicked = false;

  if (ui_active == -1 && hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    ui_active = id;
  }

  if (ui_active == id && !IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
    if (hovered)
      clicked = true;

    ui_active = -1;
  }

  DrawRectangleRec(r, btn_color);
  DrawRectangleLinesEx(r, 1, J_HAIR);

  Rectangle led = {r.x + r.width - 11, r.y + 4, 6, 6};

  DrawRectangleRec(led, active ? J_LED : J_SLOT);

  int tw = MeasureText(label, 12);
  Color text_color = (btn_color.r == J_CREAM.r && btn_color.g == J_CREAM.g &&
                      btn_color.b == J_CREAM.b)
                         ? J_PANEL
                         : J_TEXT;

  DrawText(label, (int)(r.x + (r.width - tw) / 2),
           (int)(r.y + (r.height - 12) / 2), 12, text_color);

  return clicked;
}

static bool ui_slider(int id, Rectangle r, float min_val, float max_val,
                      float *value) {
  Vector2 mouse = GetMousePosition();
  bool hovered = CheckCollisionPointRec(mouse, r);
  bool changed = false;

  if (ui_active == -1 && hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    ui_active = id;
  }

  if (ui_active == id) {
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
      float t = (mouse.x - r.x) / r.width;
      t = std::clamp(t, 0.0f, 1.0f);

      float new_value = min_val + t * (max_val - min_val);

      if (new_value != *value) {
        *value = new_value;
        changed = true;
      }
    } else {
      ui_active = -1;
    }
  }

  DrawRectangleRec(r, J_SLOT);

  float t = (*value - min_val) / (max_val - min_val);
  t = std::clamp(t, 0.0f, 1.0f);

  const float cap_w = 8.0f;
  const float cap_x = r.x + t * (r.width - cap_w);

  Rectangle cap = {cap_x, r.y - 2, cap_w, r.height + 4};

  DrawRectangleRec(cap, J_CAP);
  DrawRectangleLinesEx(cap, 1, J_HAIR);

  DrawLine((int)cap.x, (int)(cap.y + cap.height / 2), (int)(cap.x + cap.width),
           (int)(cap.y + cap.height / 2), J_TEXT);

  return changed;
}

static bool ui_vslider(int id, Rectangle r, float min_val, float max_val,
                       float *value) {
  Vector2 mouse = GetMousePosition();
  bool hovered = CheckCollisionPointRec(mouse, r);
  bool changed = false;

  if (ui_active == -1 && hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    ui_active = id;
  }

  if (ui_active == id) {
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
      float t = 1.0f - (mouse.y - r.y) / r.height;
      t = std::clamp(t, 0.0f, 1.0f);

      float new_value = min_val + t * (max_val - min_val);

      if (new_value != *value) {
        *value = new_value;
        changed = true;
      }
    } else {
      ui_active = -1;
    }
  }

  Rectangle slot = {r.x + r.width / 2 - 4, r.y, 8, r.height};
  DrawRectangleRec(slot, J_SLOT);

  for (int i = 0; i <= 10; ++i) {
    const float ty = r.y + r.height * (1.0f - i / 10.0f);
    const float tw = (i % 5 == 0) ? 10.0f : 5.0f;
    DrawRectangle((int)(slot.x - tw - 3), (int)ty, (int)tw, 1, J_HAIR);
  }

  float t = (*value - min_val) / (max_val - min_val);
  t = std::clamp(t, 0.0f, 1.0f);

  const float cap_h = 14.0f;
  Rectangle cap = {r.x, r.y + (1.0f - t) * (r.height - cap_h), r.width, cap_h};

  DrawRectangleRec(cap, J_CAP);
  DrawRectangleLinesEx(cap, 1, J_HAIR);
  DrawLine((int)cap.x, (int)(cap.y + cap_h / 2), (int)(cap.x + cap.width),
           (int)(cap.y + cap_h / 2), J_TEXT);

  return changed;
}

struct Layout {
  float x = 10.0f, y = 0.0f;
  float ox = 10.0f, w = 860.0f;

  static constexpr float GAP = 10.0f;
  static constexpr float ROW_H = 24.0f;
  static constexpr float ROW_GAP = 8.0f;

  void begin(float x0, float y0, float width) {
    ox = x0;
    x = x0;
    y = y0;
    w = width;
  }

  Rectangle item(float w, float h = ROW_H) {
    Rectangle r = {x, y + (ROW_H - h) * 0.5f, w, h};
    x += w + GAP;
    return r;
  }

  void label(const char *s, Color c = J_TEXT) {
    DrawText(s, (int)x, (int)(y + (ROW_H - 14) * 0.5f), 14, c);
    x += MeasureText(s, 14) + GAP;
  }

  void value(const char *s, Color c = J_LED, float w = 64.0f) {
    DrawText(s, (int)x, (int)(y + (ROW_H - 14) * 0.5f), 14, c);
    x += w;
  }

  void row() {
    x = ox;
    y += ROW_H + ROW_GAP;
  }

  void pad(float dy) { y += dy; }

  void section(const char *title) {
    x = ox;
    y += 6.0f;
    DrawLine((int)ox, (int)y, (int)(ox + w), (int)y, J_HAIR);
    const bool patch = (strcmp(title, "PATCH") == 0);
    DrawRectangle((int)ox, (int)y + 1, (int)w, 22, patch ? J_BLUE : J_RED);
    DrawText(title, (int)ox + 8, (int)y + 5, 14, J_TEXT);
    y += 30.0f;
  }
};

static void ui_textbox(int id, Rectangle r, char *buf, int cap) {
  Vector2 mouse = GetMousePosition();
  const bool hovered = CheckCollisionPointRec(mouse, r);

  if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
    if (hovered)
      ui_focus = id;
    else if (ui_focus == id)
      ui_focus = -1;
  }

  const bool focused_box = (ui_focus == id);

  if (focused_box) {
    int c{};
    while ((c = GetCharPressed()) != 0) {
      const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                      (c >= '0' && c <= '9') || c == '-' || c == '_';
      const int len = (int)strlen(buf);
      if (ok && len < cap - 1) {
        buf[len] = (char)c;
        buf[len + 1] = 0;
      }
    }

    if (IsKeyPressed(KEY_BACKSPACE)) {
      const int len = (int)strlen(buf);
      if (len > 0)
        buf[len - 1] = 0;
    }

    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE))
      ui_focus = -1;
  }

  DrawRectangleRec(r, J_SLOT);
  DrawRectangleLinesEx(r, 1, focused_box ? J_LED : J_HAIR);
  DrawText(buf, (int)r.x + 6, (int)(r.y + (r.height - 14) / 2), 14, J_TEXT);

  if (focused_box && ((int)(GetTime() * 2) & 1))
    DrawText("_", (int)(r.x + 8 + MeasureText(buf, 14)),
             (int)(r.y + (r.height - 14) / 2), 14, J_LED);
}
