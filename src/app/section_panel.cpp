#include "app/app.h"
#include "app/theme.h"
#include <cmath>
#include <cstdio>

namespace archstruct {

void drawSectionWindow(App& app, const SectionView& section) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
  const bool open = ImGui::Begin(windowName(app, section).c_str());
  ImGui::PopStyleVar();
  if (open) {
    SectionState& state = app.sections[section.id];
    if (state.version != app.history.version()) {
      state.drawing = prepare(drawSection(app.model(), app.building(), {section.start, normalised(section.end - section.start)}), app.model(), {section.scale, true});
      state.version = app.history.version();
    }
    Canvas& c = state.canvas;
    const bool hovered = c.begin("section", ImGui::GetContentRegionAvail(), theme::kPaper);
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
    drawPrepared(d, c, state.drawing, app.thinLines);
    if (hovered) app.cursor = c.toModel(ImGui::GetIO().MousePos), app.cursorValid = true, app.hint = "Wheel zooms, middle or right drag pans, F fits";
    c.end();
  }
  ImGui::End();
}

}  // namespace archstruct
