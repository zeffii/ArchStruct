// The view depth editor: a live section beside the plan, with the plan's four heights as lines you drag.
// Core rules (which zone an element falls in, lines pushing each other) are in core/view_range.
#include "app/app.h"
#include "app/theme.h"
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace archstruct {
namespace {

Line planeOf(const StripState& s) { return s.alongX ? Line{{0, s.position}, {1, 0}} : Line{{s.position, 0}, {0, 1}}; }

// Heights worth stopping at: levels, and every top and underside.
std::vector<double> snapHeights(App& app) {
  std::vector<double> heights;
  for (const Level& l : app.model().levels) heights.push_back(l.height);
  for (const Solid& s : app.building().solids) heights.push_back(s.bottom), heights.push_back(s.top);
  std::sort(heights.begin(), heights.end());
  heights.erase(std::unique(heights.begin(), heights.end()), heights.end());
  return heights;
}

void tint(ImDrawList* d, const Canvas& c, double from, double to, ImU32 colour) {
  d->AddRectFilled({c.origin.x, c.toScreen({0, to}).y}, {c.origin.x + c.size.x, c.toScreen({0, from}).y}, colour);
}

// The same four heights as numbers, each with the level it hangs from.
void drawHeightTable(App& app, const PlanView& plan, float width) {
  if (!ImGui::BeginTable("heights", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX, {width, 0})) return;
  const float em = ImGui::GetFontSize();
  ImGui::TableSetupColumn("line", 0, em * 3.6f);
  ImGui::TableSetupColumn("level", ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn("offset", 0, em * 4.4f);
  ImGui::TableSetupColumn("height", 0, em * 3.6f);
  for (int i = 0; i < kRangeLines; ++i) {
    const RangeLine line = static_cast<RangeLine>(i);
    const RangeHeight& h = plan.range.at(line);
    ImGui::PushID(i);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled({at.x, at.y + 5}, {at.x + 4, at.y + ImGui::GetFrameHeight() - 5}, theme::kRangeColours[i]);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 8);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(nameOf(line));
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    const Level* level = find(app.model().levels, h.level);
    if (ImGui::BeginCombo("##level", level ? level->name.c_str() : "")) {
      for (size_t k = 0; k < app.model().levels.size(); ++k) {
        const Level l = app.model().levels[k];
        if (ImGui::Selectable(l.name.c_str(), l.id == h.level))   // the line stays where it is and follows the new level from now on
          app.history.edit("Tie view height to level", [&](Model& m) {
            PlanView* p = find(m.plans, plan.id);
            const double height = heightOf(m, p->range, line);
            p->range.at(line) = {l.id, height - l.height};
          });
      }
      ImGui::EndCombo();
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    double offset = h.offset;
    if (numberBox("##offset", offset, "%+.0f"))
      app.history.edit("Set view height", [&](Model& m) { moveLine(m, find(m.plans, plan.id)->range, line, heightOf(m, h.level) + offset); });
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("= %.0f", heightOf(app.model(), plan.range, line));
    ImGui::PopID();
  }
  ImGui::EndTable();
}

// The preset list. Pointing at a preset tries it out in the plan and the strip straight away; clicking keeps it, and
// moving away or closing the list puts back what was there.
void drawPresets(App& app, const PlanView& plan, float width) {
  static Id triedPlan = kNone, tried = kNone;   // what is being tried out, as an unfinished drag in the history
  static char name[80] = "";
  const auto stopTrying = [&](bool keep) {
    if (tried != kNone) keep ? app.history.finishDrag() : app.history.cancelDrag();
    triedPlan = tried = kNone;
  };
  // Copies, because trying one out replaces the model.
  const std::vector<RangePreset> presets = app.model().presets;
  Id current = kNone;
  std::string title = "Custom view depth";
  for (const RangePreset& p : presets)
    if (current == kNone && sameHeights(app.model(), rangeFrom(app.model(), p, plan.level), plan.range)) current = p.id, title = p.name;

  ImGui::SetNextItemWidth(width);
  if (!ImGui::BeginCombo("##preset", title.c_str(), ImGuiComboFlags_HeightLargest)) {
    if (triedPlan == plan.id) stopTrying(false);
    return;
  }
  static Id before = kNone;   // the preset in use before anything was tried out: the row at the bottom is about that one
  static std::string beforeName;
  if (ImGui::IsWindowAppearing()) name[0] = 0;
  if (tried == kNone) before = current, beforeName = title;
  const RangePreset* pointed = nullptr;
  bool clicked = false;
  for (const RangePreset& p : presets) {
    ImGui::PushID(p.id);
    clicked |= ImGui::Selectable(p.name.c_str(), p.id == current);
    if (ImGui::IsItemHovered()) pointed = &p;
    ImGui::PopID();
  }
  if (pointed && pointed->id != tried) {
    stopTrying(false);
    if (!sameHeights(app.model(), rangeFrom(app.model(), *pointed, plan.level), find(app.model().plans, plan.id)->range)) {
      app.history.beginDrag("View depth: " + pointed->name);
      app.history.preview([&](Model& m) { find(m.plans, plan.id)->range = rangeFrom(m, *pointed, plan.level); });
      triedPlan = plan.id, tried = pointed->id;
    }
  } else if (!pointed) stopTrying(false);
  if (clicked) stopTrying(true);

  ImGui::Separator();
  if (before == kNone) {   // heights set by hand can be kept under a name
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11);
    const bool entered = ImGui::InputTextWithHint("##name", "Name for these heights", name, sizeof name, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine();
    if ((ImGui::Button("Save") || entered) && name[0]) {
      app.history.edit("Save view depth preset", [&](Model& m) {
        const PlanView* p = find(m.plans, plan.id);
        RangePreset made = presetFrom(m, p->range, p->level);
        made.id = m.newId(), made.name = name;
        m.presets.push_back(made);
      });
      ImGui::CloseCurrentPopup();
    }
  } else if (ImGui::Button(("Remove \"" + beforeName + "\" from the list").c_str())) {
    app.history.edit("Remove view depth preset", [&](Model& m) { std::erase_if(m.presets, [&](const RangePreset& p) { return p.id == before; }); });
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndCombo();
}

}  // namespace

void drawDepthStrip(App& app, const PlanView& plan, PlanState& state, ImVec2 size) {
  StripState& strip = state.strip;
  ImGui::BeginChild("strip", size);
  const char* turn = strip.alongX ? "Looks along x" : "Looks along y";
  const float turnWidth = ImGui::CalcTextSize(turn).x + ImGui::GetStyle().FramePadding.x * 2;
  drawPresets(app, plan, size.x - turnWidth - ImGui::GetStyle().ItemSpacing.x);
  ImGui::SameLine();
  if (ImGui::Button(turn)) {
    const Vec2 middle = state.canvas.centre;
    strip.alongX = !strip.alongX;
    strip.position = strip.alongX ? middle.y : middle.x;
    strip.canvas.fitted = false;
  }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Turn the strip a quarter");

  const float tableHeight = 4 * (ImGui::GetFrameHeight() + ImGui::GetStyle().CellPadding.y * 2) + 4;
  const float height = std::max(80.0f, ImGui::GetContentRegionAvail().y - tableHeight - ImGui::GetStyle().ItemSpacing.y);
  Canvas& c = strip.canvas;
  const bool hovered = c.begin("section", {size.x, height}, theme::kPaper);
  ImDrawList* d = ImGui::GetWindowDrawList();
  const PreparedDrawing section = prepare(drawSection(app.shapes(Detail::Fine), planeOf(strip)), app.model(), {plan.scale, false});
  double h[kRangeLines];
  for (int i = 0; i < kRangeLines; ++i) h[i] = heightOf(app.model(), plan.range, static_cast<RangeLine>(i));
  if (!c.fitted) {
    Vec2 low, high;
    if (!boundsOf(section, low, high)) low = {0, h[3]}, high = {8000, h[0]};
    const double span = high.x - low.x;   // room for the level names on the left and the line names on the right
    c.fit({low.x - span * 0.32, std::min(low.y, h[3])}, {high.x + span * 0.2, std::max(high.y, h[0])}, 14);
  }

  drawPrepared(d, c, section, true);
  // Pale over what the plan leaves out, a touch of colour over what it cuts.
  const double far = 1e6;
  tint(d, c, h[0], far, IM_COL32(238, 236, 229, 175));
  tint(d, c, -far, h[3], IM_COL32(238, 236, 229, 175));
  tint(d, c, h[1], h[0], IM_COL32(40, 110, 180, 22));
  tint(d, c, h[3], h[2], IM_COL32(120, 110, 90, 34));

  for (const Level& l : app.model().levels) {
    const float y = c.toScreen({0, l.height}).y;
    for (float x = c.origin.x; x < c.origin.x + c.size.x; x += 9) d->AddLine({x, y}, {x + 3, y}, IM_COL32(120, 120, 120, 255));
    d->AddText({c.origin.x + 4, y - ImGui::GetFontSize() - 1}, theme::kSoftText, l.name.c_str());
  }
  if (const auto extent = extentOf(app.model(), app.selected))   // where the selected element is, on the left edge
    d->AddRectFilled({c.origin.x, c.toScreen({0, extent->top}).y}, {c.origin.x + 4, c.toScreen({0, extent->bottom}).y}, theme::kChosen);

  // The four lines, with their names on the right. Names that would overlap move apart.
  const ImVec2 mouse = ImGui::GetIO().MousePos;
  int hot = strip.dragged;
  float closest = 9;
  float labelY[kRangeLines];
  const float labelHeight = ImGui::GetFontSize() + 3;
  for (int i = 0; i < kRangeLines; ++i) {
    labelY[i] = c.toScreen({0, h[i]}).y - labelHeight / 2;
    if (i > 0) labelY[i] = std::max(labelY[i], labelY[i - 1] + labelHeight);
  }
  if (hovered && strip.dragged < 0)
    for (int i = 0; i < kRangeLines; ++i) {
      const bool onLabel = mouse.x > c.origin.x + c.size.x - ImGui::GetFontSize() * 3.6f;
      const float away = onLabel ? std::abs(mouse.y - labelY[i] - labelHeight / 2) : std::abs(mouse.y - c.toScreen({0, h[i]}).y);
      if (away < closest) closest = away, hot = i;
    }
  const float right = c.origin.x + c.size.x, tag = ImGui::GetFontSize() * 3.6f;
  for (int i = 0; i < kRangeLines; ++i) {
    const float y = c.toScreen({0, h[i]}).y;
    const ImU32 colour = theme::kRangeColours[i];
    d->AddLine({c.origin.x, y}, {right - tag, y}, colour, i == 1 || i == hot ? 2.5f : 1.5f);
    d->AddLine({right - tag, y}, {right - tag + 6, labelY[i] + labelHeight / 2}, colour, 1.5f);
    d->AddRectFilled({right - tag + 6, labelY[i]}, {right, labelY[i] + labelHeight}, colour);
    d->AddText({right - tag + 10, labelY[i] + 1}, IM_COL32_WHITE, nameOf(static_cast<RangeLine>(i)));
  }
  if (hot >= 0) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    app.hint = "Drag to change what the plan shows. It stops at levels, sills, heads and floors; hold Alt to move freely";
  }
  if (hot >= 0 && strip.dragged < 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    strip.dragged = hot;
    app.history.beginDrag("Move view height");
  }
  if (strip.dragged >= 0) {
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      const double wanted = c.toModel(mouse).y;
      double to = std::round(wanted / 10) * 10, nearest = 6 / c.zoom;
      if (!ImGui::GetIO().KeyAlt)
        for (double s : snapHeights(app))
          if (std::abs(s - wanted) < nearest) nearest = std::abs(s - wanted), to = s;
      const RangeLine line = static_cast<RangeLine>(strip.dragged);
      if (to != h[strip.dragged]) app.history.preview([&](Model& m) { moveLine(m, find(m.plans, plan.id)->range, line, to); });
      char text[48];
      std::snprintf(text, sizeof text, "%.0f", to);
      d->AddRectFilled({mouse.x + 14, mouse.y - 26}, {mouse.x + 22 + ImGui::CalcTextSize(text).x, mouse.y - 24 + ImGui::GetFontSize()}, IM_COL32(255, 255, 225, 255));
      d->AddText({mouse.x + 18, mouse.y - 26}, theme::kText, text);
    } else {
      app.history.finishDrag();
      strip.dragged = -1;
    }
  }
  c.end();
  drawHeightTable(app, plan, size.x);
  ImGui::EndChild();
}

}  // namespace archstruct
