// SPDX-License-Identifier: GPL-3.0-or-later
// Presentation only: no cvars, persistence, game input, or pause decisions.
#pragma once

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <string>

namespace gtav::native::menu::presentation {
inline constexpr ImVec4 kCream{241.0f / 255, 240.0f / 255, 231.0f / 255, 1.0f};
inline constexpr ImVec4 kMuted{0.66f, 0.70f, 0.65f, 1.0f};
inline constexpr ImVec4 kGreen{163.0f / 255, 214.0f / 255, 92.0f / 255, 1.0f};
inline constexpr ImVec4 kInk{23.0f / 255, 38.0f / 255, 34.0f / 255, 1.0f};

inline void ApplyStyle(float scale) {
  ImGui::StyleColorsDark();
  auto& s = ImGui::GetStyle();
  s.WindowRounding = s.ChildRounding = s.FrameRounding = 0;
  s.PopupRounding = 2;
  s.GrabRounding = 0;
  s.WindowBorderSize = s.ChildBorderSize = 0;
  s.FrameBorderSize = 0;
  s.PopupBorderSize = 1;
  s.WindowPadding = ImVec2(20, 16);
  s.FramePadding = ImVec2(12, 12);
  s.ItemSpacing = ImVec2(10, 8);
  s.ItemInnerSpacing = ImVec2(8, 6);
  s.IndentSpacing = 18;
  s.ScrollbarSize = 22;
  s.ScrollbarRounding = 0;
  s.GrabMinSize = 26;
  s.TouchExtraPadding = ImVec2(2, 3);
  auto* c = s.Colors;
  c[ImGuiCol_Text] = kCream;
  c[ImGuiCol_TextDisabled] = kMuted;
  c[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.069f, 0.062f, 0.89f);
  c[ImGuiCol_ChildBg] = ImVec4(0.035f, 0.045f, 0.040f, 0.60f);
  c[ImGuiCol_PopupBg] = ImVec4(0.08f, 0.10f, 0.085f, 0.98f);
  c[ImGuiCol_Border] = ImVec4(0.65f, 0.70f, 0.63f, 0.25f);
  c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = ImVec4(0.17f, 0.20f, 0.17f, 0.80f);
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.25f, 0.38f, 0.25f, 0.95f);
  c[ImGuiCol_FrameBgActive] = ImVec4(0.28f, 0.45f, 0.27f, 1.0f);
  c[ImGuiCol_Button] = ImVec4(0.18f, 0.23f, 0.18f, 0.95f);
  c[ImGuiCol_ButtonHovered] = ImVec4(0.28f, 0.45f, 0.27f, 1);
  c[ImGuiCol_ButtonActive] = ImVec4(0.32f, 0.50f, 0.25f, 1);
  c[ImGuiCol_Header] = ImVec4(0.24f, 0.36f, 0.23f, 0.9f);
  c[ImGuiCol_HeaderHovered] = ImVec4(0.30f, 0.49f, 0.28f, 1);
  c[ImGuiCol_HeaderActive] = ImVec4(0.32f, 0.50f, 0.25f, 1);
  c[ImGuiCol_CheckMark] = kCream;
  // Slider values use ImGui's cream text over the thumb, so retain a darker
  // green here. The rail/focus accent can use bright green with dark text.
  c[ImGuiCol_SliderGrab] = ImVec4(0.30f, 0.46f, 0.24f, 1);
  c[ImGuiCol_SliderGrabActive] = ImVec4(0.35f, 0.50f, 0.26f, 1);
  c[ImGuiCol_Separator] = ImVec4(0.67f, 0.72f, 0.63f, 0.20f);
  c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0.10f);
  c[ImGuiCol_ScrollbarGrab] = ImVec4(0.40f, 0.48f, 0.39f, 0.75f);
  c[ImGuiCol_ScrollbarGrabHovered] = kGreen;
  c[ImGuiCol_ScrollbarGrabActive] = kCream;
  c[ImGuiCol_NavCursor] = kGreen;
  c[ImGuiCol_TextSelectedBg] = ImVec4(0.32f, 0.59f, 0.31f, 0.65f);
  s.ScaleAllSizes(scale);
}

inline bool ToggleRow(const char* label, bool* value, float scale) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float value_width = 88 * scale;
  const float text_width = std::max(40 * scale, width - value_width - 42 * scale);
  const ImVec2 text_size = ImGui::CalcTextSize(label, nullptr, false, text_width);
  const float height = std::max(48 * scale, text_size.y + 18 * scale);
  bool pressed = ImGui::InvisibleButton(label, ImVec2(width, height), ImGuiButtonFlags_EnableNav);
  if (pressed) *value = !*value;
  const bool focused = ImGui::IsItemFocused() || ImGui::IsItemHovered();
  auto* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height),
      focused ? IM_COL32(75, 123, 67, 160) : IM_COL32(53, 62, 54, 105));
  if (focused) draw->AddRectFilled(at, ImVec2(at.x + 4 * scale, at.y + height), ImGui::GetColorU32(kGreen));
  draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
      ImVec2(at.x + 12 * scale, at.y + (height - text_size.y) * 0.5f),
      ImGui::GetColorU32(kCream), label, nullptr, text_width);
  const char* word = *value ? "On" : "Off";
  const ImVec2 word_size = ImGui::CalcTextSize(word);
  const float left = at.x + width - value_width;
  draw->AddRectFilled(ImVec2(left, at.y + 8 * scale), ImVec2(at.x + width - 10 * scale, at.y + height - 8 * scale),
      *value ? ImGui::GetColorU32(kGreen) : IM_COL32(37, 43, 37, 210));
  draw->AddText(ImVec2(left + (value_width - 10 * scale - word_size.x) * 0.5f,
      at.y + (height - word_size.y) * 0.5f), ImGui::GetColorU32(*value ? kInk : kMuted), word);
  return pressed;
}

// Label at left, existing unmodified combo/slider at right. The returned widget ID
// keeps the original setting label. ImGui continues to own value edits and navigation.
inline void ValueRow(const char* label, float scale) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const ImVec2 local = ImGui::GetCursorPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float label_width = width * 0.53f;
  const float gap = 16 * scale;
  const ImVec2 text_size = ImGui::CalcTextSize(label, nullptr, false, label_width - 16 * scale);
  const float control_height = ImGui::GetFrameHeight();
  const float height = std::max(std::max(48 * scale, control_height), text_size.y + 16 * scale);
  auto* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height), IM_COL32(53, 62, 54, 105));
  draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
      ImVec2(at.x + 12 * scale, at.y + (height - text_size.y) * 0.5f),
      ImGui::GetColorU32(kCream), label, nullptr, label_width - 16 * scale);
  ImGui::SetCursorPos(ImVec2(local.x + label_width + gap, local.y + (height - control_height) * 0.5f));
  ImGui::SetNextItemWidth(std::max(50 * scale, width - label_width - gap));
}

inline bool Category(const char* label, int index, bool selected, float scale) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 text_size = ImGui::CalcTextSize(label, nullptr, false, width - 48 * scale);
  const float height = std::max(48 * scale, text_size.y + 18 * scale);
  const bool pressed = ImGui::InvisibleButton(label, ImVec2(width, height), ImGuiButtonFlags_EnableNav);
  const bool focused = ImGui::IsItemFocused();
  const bool highlight = selected || focused || ImGui::IsItemHovered();
  auto* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height - 2 * scale), highlight
      ? ImGui::GetColorU32(kGreen) : IM_COL32(34, 43, 35, 170));
  if (selected) draw->AddRectFilled(at, ImVec2(at.x + 4 * scale, at.y + height - 2 * scale), ImGui::GetColorU32(kCream));
  draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
      ImVec2(at.x + 16 * scale, at.y + (height - text_size.y) * 0.5f),
      ImGui::GetColorU32(highlight ? kInk : kMuted), label, nullptr, width - 48 * scale);
  if (selected) draw->AddText(ImVec2(at.x + width - 25 * scale, at.y + (height - ImGui::GetFontSize()) * 0.5f),
      ImGui::GetColorU32(kInk), ">");
  (void)index;
  if (selected) ImGui::SetItemDefaultFocus();
  return pressed || focused;
}

inline bool ProfileTile(const char* label, const char* fps_cap, const char* resolution,
                        ImVec2 size, float scale, ImFont* caption_font) {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton(label, size, ImGuiButtonFlags_EnableNav);
  const bool focused = ImGui::IsItemFocused() || ImGui::IsItemHovered();
  auto* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), focused
      ? ImGui::GetColorU32(kGreen) : IM_COL32(48, 62, 47, 235));
  draw->AddRectFilled(at, ImVec2(at.x + size.x, at.y + 4 * scale), focused
      ? ImGui::GetColorU32(kCream) : ImGui::GetColorU32(kGreen));
  draw->AddText(ImVec2(at.x + 14 * scale, at.y + 22 * scale), ImGui::GetColorU32(focused ? kInk : kCream), label);
  char info[96];
  std::snprintf(info, sizeof(info), "%s fps cap  /  %s", fps_cap, resolution);
  draw->AddText(caption_font, 16 * scale, ImVec2(at.x + 14 * scale, at.y + 58 * scale),
      ImGui::GetColorU32(focused ? kInk : kCream), info);
  return pressed;
}

inline void Header(bool* open, uint32_t fps, double frame_ms, float scale, ImFont* title_font, ImFont* caption_font) {
  const ImVec2 at = ImGui::GetWindowPos();
  const ImVec2 size = ImGui::GetWindowSize();
  auto* draw = ImGui::GetWindowDrawList();
  draw->AddRectFilled(at, ImVec2(at.x + size.x, at.y + 64 * scale), ImGui::GetColorU32(kCream));
  draw->AddRectFilled(at, ImVec2(at.x + size.x, at.y + 3 * scale), ImGui::GetColorU32(kGreen));
  draw->AddText(title_font, 30 * scale, ImVec2(at.x + 22 * scale, at.y + 17 * scale), ImGui::GetColorU32(kInk), "SETTINGS");
  char performance[96];
  std::snprintf(performance, sizeof(performance), "%u fps  |  %.1f ms per frame", fps, frame_ms);
  const ImVec2 text_size = caption_font->CalcTextSizeA(16 * scale, FLT_MAX, 0, performance);
  draw->AddText(caption_font, 16 * scale,
      ImVec2(at.x + size.x - 150 * scale - text_size.x, at.y + (64 * scale - text_size.y) * 0.5f),
      IM_COL32(48, 58, 47, 255), performance);
  ImGui::SetCursorPos(ImVec2(size.x - 124 * scale, 12 * scale));
  if (ImGui::Button("Close", ImVec2(104 * scale, 40 * scale))) *open = false;
  ImGui::SetCursorPos(ImVec2(20 * scale, 80 * scale));
}
}  // namespace gtav::native::menu::presentation
