#pragma once

#include "raylib.h"
#include <algorithm>
#include <cstring>

static int ui_active = -1;
static int ui_focus = -1;

static bool ui_button(int id, Rectangle r, const char *label, bool active) {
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

  Color bg = active ? DARKGREEN : DARKGRAY;

  if (hovered)
    bg = active ? GREEN : GRAY;

  DrawRectangleRec(r, bg);
  DrawRectangleLinesEx(r, 1, RAYWHITE);

  int tw = MeasureText(label, 12);

  DrawText(label, (int)(r.x + (r.width - tw) / 2),
           (int)(r.y + (r.height - 12) / 2), 12, RAYWHITE);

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

  DrawRectangleRec(r, DARKGRAY);
  float t = (*value - min_val) / (max_val - min_val);
  DrawRectangleRec({r.x, r.y, r.width * t, r.height}, GREEN);
  DrawRectangleLinesEx(r, 1, RAYWHITE);

  return changed;
}

struct Layout {
  float x = 10.0f, y = 0.0f;
  static constexpr float GAP = 10.0f;
  static constexpr float ROW_H = 24.0f;
  static constexpr float ROW_GAP = 8.0f;

  void begin(float start_y) {
    x = 10.0f;
    y = start_y;
  }

  Rectangle item(float w, float h = ROW_H) {
    Rectangle r = {x, y + (ROW_H - h) * 0.5f, w, h};
    x += w + GAP;
    return r;
  }

  void label(const char *s, Color c = RAYWHITE) {
    DrawText(s, (int)x, (int)(y + (ROW_H - 14) * 0.5f), 14, c);
    x += MeasureText(s, 14) + GAP;
  }

  void value(const char *s, Color c = GREEN, float w = 64.0f) {
    DrawText(s, (int)x, (int)(y + (ROW_H - 14) * 0.5f), 14, c);
    x += w;
  }

  void row() {
    x = 10.0f;
    y += ROW_H + ROW_GAP;
  }

  void section(const char *title) {
    x = 10.0f;
    y += 6.0f;
    DrawLine(10, (int)y, 870, (int)y, DARKGRAY);
    DrawText(title, 14, (int)y + 5, 12, GRAY);
    y += 24.0f;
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

  DrawRectangleRec(r, focused_box ? Color{40, 40, 60, 255} : DARKGRAY);
  DrawRectangleLinesEx(r, 1, focused_box ? GREEN : RAYWHITE);
  DrawText(buf, (int)r.x + 6, (int)(r.y + (r.height - 14) / 2), 14, RAYWHITE);

  if (focused_box && ((int)(GetTime() * 2) & 1))
    DrawText("_", (int)(r.x + 8 + MeasureText(buf, 14)),
             (int)(r.y + (r.height - 14) / 2), 14, GREEN);
}
