#include "app/app.h"
#include "app/theme.h"
#include <cmath>
#include <cstdio>

namespace archstruct {

// A row of buttons with one of them down. Returns the one clicked, or -1.
static int choice(const char* label, std::initializer_list<const char*> names, int current, const char* tip) {
  int clicked = -1, i = 0;
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip);
  ImGui::PushID(label);
  for (const char* name : names) {
    ImGui::SameLine(0, i ? 0 : -1);
    const bool on = i == current;
    if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button(name)) clicked = i;
    if (on) ImGui::PopStyleColor();
    ++i;
  }
  ImGui::PopID();
  return clicked == current ? -1 : clicked;
}

void drawViewBar(App& app, Id view, Detail detail) {
  const int chosen = choice("Detail", {nameOf(Detail::Coarse), nameOf(Detail::Medium), nameOf(Detail::Fine)}, static_cast<int>(detail),
                            "Coarse: one colour per buildup\nMedium: a colour per layer\nFine: every layer with its hatch");
  if (chosen >= 0)
    app.history.edit("Change detail", [&](Model& m) {
      if (PlanView* p = find(m.plans, view)) p->detail = static_cast<Detail>(chosen);
      if (SectionView* s = find(m.sections, view)) s->detail = static_cast<Detail>(chosen);
    });
  ImGui::SameLine(0, ImGui::GetFontSize() * 1.5f);
  if (choice("Lines", {"Thin", "True"}, app.thin(view) ? 0 : 1, "Thin: every line one pixel, on screen only\nTrue: as thick as on paper (T switches)") >= 0) app.toggleThin(view);
}

void drawSectionWindow(App& app, const SectionView& section) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
  const bool open = ImGui::Begin(windowName(app, section).c_str());
  ImGui::PopStyleVar();
  if (open) {
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) || ImGui::IsWindowAppearing()) app.activeView = section.id;
    SectionState& state = app.sections[section.id];
    if (state.version != app.history.version()) {
      state.drawing = prepare(drawSection(app.shapes(section.detail), {section.start, normalised(section.end - section.start)}, section.detail), app.shapes(section.detail).materials(section.detail), {section.scale, true});
      state.version = app.history.version();
    }
    Canvas& c = state.canvas;
    const bool hovered = c.begin("section", {ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.y}, theme::kPaper);
    Vec2 low, high;
    if (!c.fitted) {
      if (boundsOf(state.drawing, low, high)) c.fit({low.x - (high.x - low.x) * 0.16, low.y}, high, 50);   // room for the level names
      else c.fit({0, 0}, {8000, 5000});
    }
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (const Level& l : app.model().levels) {
      const float y = c.toScreen({0, l.height}).y;
      d->AddLine({c.origin.x, y}, {c.origin.x + c.size.x, y}, IM_COL32(150, 150, 150, 130));
      char text[128];
      std::snprintf(text, sizeof text, "%s  %+.0f", l.name.c_str(), l.height);
      d->AddText({c.origin.x + 6, y - ImGui::GetFontSize() - 2}, theme::kSoftText, text);
    }
    drawPrepared(d, c, state.drawing, app.thin(section.id));
    if (hovered) app.cursor = c.toModel(ImGui::GetIO().MousePos), app.cursorValid = true, app.hint = "Wheel zooms, middle or right drag pans, F fits";
    c.end();
    drawViewBar(app, section.id, section.detail);
  }
  ImGui::End();
}

}  // namespace archstruct
