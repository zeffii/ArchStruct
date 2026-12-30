#include "app/theme.h"
#include <cstdio>

namespace archstruct::theme {

static bool exists(const char* path) {
  std::FILE* f = std::fopen(path, "rb");
  if (f) std::fclose(f);
  return f != nullptr;
}

void apply(float scale) {
  ImGuiStyle& s = ImGui::GetStyle();
  ImGui::StyleColorsLight();
  s.WindowRounding = s.FrameRounding = s.TabRounding = s.PopupRounding = s.ScrollbarRounding = s.GrabRounding = s.ChildRounding = 0;
  s.FrameBorderSize = s.WindowBorderSize = s.PopupBorderSize = 1;
  s.TabBarBorderSize = 1;
  s.SeparatorTextBorderSize = 1;
  s.WindowPadding = {8, 8};
  s.FramePadding = {6, 3};
  s.ItemSpacing = {6, 5};
  s.IndentSpacing = 16;
  s.WindowMenuButtonPosition = ImGuiDir_None;
  s.ScaleAllSizes(scale);
  s.FontSizeBase = 16;
  s.FontScaleDpi = scale;

  const auto set = [&](ImGuiCol c, int r, int g, int b, int a = 255) { s.Colors[c] = ImColor(r, g, b, a); };
  set(ImGuiCol_Text, 20, 20, 20);
  set(ImGuiCol_TextDisabled, 110, 110, 110);
  set(ImGuiCol_WindowBg, 240, 240, 240);
  set(ImGuiCol_ChildBg, 0, 0, 0, 0);
  set(ImGuiCol_PopupBg, 247, 247, 247);
  set(ImGuiCol_Border, 172, 172, 172);
  set(ImGuiCol_FrameBg, 255, 255, 255);
  set(ImGuiCol_FrameBgHovered, 239, 246, 252);
  set(ImGuiCol_FrameBgActive, 229, 241, 251);
  set(ImGuiCol_Button, 225, 225, 225);
  set(ImGuiCol_ButtonHovered, 229, 241, 251);
  set(ImGuiCol_ButtonActive, 204, 228, 247);
  set(ImGuiCol_Header, 205, 232, 255);
  set(ImGuiCol_HeaderHovered, 229, 243, 255);
  set(ImGuiCol_HeaderActive, 190, 224, 252);
  set(ImGuiCol_MenuBarBg, 247, 247, 247);
  set(ImGuiCol_TitleBg, 228, 228, 228);
  set(ImGuiCol_TitleBgActive, 222, 230, 238);
  set(ImGuiCol_Tab, 228, 228, 228);
  set(ImGuiCol_TabHovered, 229, 241, 251);
  set(ImGuiCol_TabSelected, 250, 250, 250);
  set(ImGuiCol_TabDimmed, 228, 228, 228);
  set(ImGuiCol_TabDimmedSelected, 244, 244, 244);
  set(ImGuiCol_TabSelectedOverline, 0, 120, 215);
  set(ImGuiCol_CheckMark, 0, 90, 170);
  set(ImGuiCol_Separator, 200, 200, 200);
  set(ImGuiCol_ScrollbarBg, 240, 240, 240);
  set(ImGuiCol_TableHeaderBg, 232, 232, 232);
  set(ImGuiCol_TableBorderLight, 214, 214, 214);
  set(ImGuiCol_TableBorderStrong, 172, 172, 172);
  set(ImGuiCol_DockingEmptyBg, 200, 200, 200);

  // Segoe UI is on every Windows machine; the others are for testing elsewhere.
  for (const char* path : {"C:\\Windows\\Fonts\\segoeui.ttf", "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"})
    if (exists(path)) {
      ImGui::GetIO().Fonts->AddFontFromFileTTF(path);
      return;
    }
  ImGui::GetIO().Fonts->AddFontDefaultVector();
}

}  // namespace archstruct::theme
