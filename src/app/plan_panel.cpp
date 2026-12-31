// A plan: the drawing, selecting and moving things in it, and the line its depth strip looks along.
#include "app/app.h"
#include "app/theme.h"
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace archstruct {
namespace {

// The top-most thing under the pointer that this plan shows. Openings win over walls, and walls over floors.
Id pick(App& app, const PlanView& plan, Vec2 at) {
  Id best = kNone;
  int bestRank = 0;
  for (const Solid& s : app.building().solids) {
    if (zoneOf(app.model(), plan.range, s.bottom, s.top) == Zone::Hidden || !contains(s.region, at)) continue;
    const Zone zone = zoneOf(app.model(), plan.range, s.bottom, s.top);
    const int rank = find(app.model().openings, s.element) ? 4 : find(app.model().walls, s.element) ? 3 : zone == Zone::Overhead ? 1 : 2;
    if (rank > bestRank) best = s.element, bestRank = rank;
  }
  for (const Opening& o : app.model().openings)   // the whole hole counts, not just the glass
    if (const Wall* w = find(app.model().walls, o.wall)) {
      const auto extent = extentOf(app.model(), o.id);
      if (extent && zoneOf(app.model(), plan.range, extent->bottom, extent->top) != Zone::Hidden &&
          contains(wallStretch(app.model(), *w, o.centre - o.width / 2, o.centre + o.width / 2), at))
        return o.id;
    }
  return best;
}

bool nearPoint(const Canvas& c, Vec2 p, float pixels = 8) {
  const ImVec2 s = c.toScreen(p), m = ImGui::GetIO().MousePos;
  return std::hypot(s.x - m.x, s.y - m.y) <= pixels;
}

struct GripDrag { Id wall = kNone; bool atStart = false; Vec2 from; };
GripDrag gripDrag;
struct OpeningDrag { Id opening = kNone; double grabbedAt = 0, centre = 0; };
OpeningDrag openingDrag;

// Square grips at the ends of the selected wall. Walls that share the end come along.
bool updateGrips(App& app, const PlanView& plan, const Canvas& c, bool hovered) {
  if (gripDrag.wall != kNone) {
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      const Wall* w = find(app.model().walls, gripDrag.wall);
      const Vec2 other = w ? (gripDrag.atStart ? w->end : w->start) : Vec2{};
      const Vec2 to = snapped(app, plan, c, c.toModel(ImGui::GetIO().MousePos), &other, gripDrag.wall);
      const GripDrag g = gripDrag;
      app.history.preview([&](Model& m) {
        const Wall* moved = find(m.walls, g.wall);
        const Id level = moved ? moved->level : kNone;
        for (Wall& x : m.walls) {
          if (x.level != level) continue;
          if (length(x.start - g.from) < 1 && length(x.end - to) > 50) x.start = to;
          else if (length(x.end - g.from) < 1 && length(x.start - to) > 50) x.end = to;
        }
      });
    } else {
      app.history.finishDrag();
      gripDrag.wall = kNone;
    }
    return true;
  }
  const Wall* w = find(app.model().walls, app.selected);
  if (!w || app.tool != Tool::Select) return false;
  ImDrawList* d = ImGui::GetWindowDrawList();
  bool over = false;
  for (bool atStart : {true, false}) {
    const Vec2 end = atStart ? w->start : w->end;
    const ImVec2 s = c.toScreen(end);
    const bool hot = hovered && nearPoint(c, end);
    d->AddRectFilled({s.x - 4, s.y - 4}, {s.x + 4, s.y + 4}, hot ? theme::kChosen : IM_COL32_WHITE);
    d->AddRect({s.x - 4, s.y - 4}, {s.x + 4, s.y + 4}, theme::kChosen);
    if (!hot) continue;
    over = true;
    app.hint = "Drag to move this end; walls joined to it come along";
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      app.history.beginDrag("Move wall end");
      gripDrag = {w->id, atStart, end};
      return true;
    }
  }
  return over;
}

double alongWall(const Wall& w, Vec2 p) { return dot(p - w.start, normalised(w.end - w.start)); }

double centreOnWall(const Wall& w, double centre, double width) {
  const double len = length(w.end - w.start);
  if (width >= len) return len / 2;
  return std::clamp(std::round(centre / 25) * 25, width / 2, len - width / 2);
}

void updateSelecting(App& app, const PlanView& plan, const Canvas& c, bool hovered) {
  if (openingDrag.opening != kNone) {   // a window or door sliding along its wall
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      const OpeningDrag g = openingDrag;
      const Vec2 at = c.toModel(ImGui::GetIO().MousePos);
      if (app.history.dragging() || ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4)) {
        if (!app.history.dragging()) app.history.beginDrag("Move opening");
        app.history.preview([&](Model& m) {
          Opening* o = find(m.openings, g.opening);
          const Wall* w = o ? find(m.walls, o->wall) : nullptr;
          if (w) o->centre = centreOnWall(*w, g.centre + alongWall(*w, at) - g.grabbedAt, o->width);
        });
      }
    } else {
      app.history.finishDrag();
      openingDrag.opening = kNone;
    }
    return;
  }
  if (!hovered) return;
  const Vec2 at = c.toModel(ImGui::GetIO().MousePos);
  if (app.hint.empty()) app.hint = "Click to select. Wheel zooms, middle or right drag pans, F fits";
  if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;
  app.select(pick(app, plan, at));
  if (const Opening* o = find(app.model().openings, app.selected))
    if (const Wall* w = find(app.model().walls, o->wall)) openingDrag = {o->id, alongWall(*w, at), o->centre};
}

void updateOpeningTool(App& app, const PlanView& plan, const Canvas& c, bool hovered) {
  if (!hovered) return;
  const bool door = app.tool == Tool::Door;
  app.hint = door ? "Click a wall to put a door in it" : "Click a wall to put a window in it";
  const Vec2 at = c.toModel(ImGui::GetIO().MousePos);
  for (const Wall& w : app.model().walls) {
    const double len = length(w.end - w.start), width = door ? 900 : 1200, along = alongWall(w, at);
    if (w.level != plan.level || along < 0 || along > len || len < width || !contains(wallStretch(app.model(), w, 0, len), at)) continue;
    const double centre = centreOnWall(w, along, width);
    drawRegionOutline(ImGui::GetWindowDrawList(), c, wallStretch(app.model(), w, centre - width / 2, centre + width / 2), theme::kChosen, 2);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      const Id wall = w.id;
      app.history.edit(door ? "Add door" : "Add window", [&](Model& m) {
        m.openings.push_back({m.newId(), wall, door ? OpeningKind::Door : OpeningKind::Window, centre, width, door ? 0.0 : 900.0, 2100});
      });
      app.select(app.model().openings.back().id);
    }
    return;
  }
}

// Where the depth strip cuts: a dashed line you can take hold of anywhere.
bool updateStripLine(App& app, PlanState& state, const Canvas& c, bool hovered) {
  StripState& strip = state.strip;
  static const StripState* held = nullptr;
  const Vec2 middle = strip.alongX ? Vec2{c.centre.x, strip.position} : Vec2{strip.position, c.centre.y};
  const ImVec2 s = c.toScreen(middle), mouse = ImGui::GetIO().MousePos;
  const float away = strip.alongX ? std::abs(mouse.y - s.y) : std::abs(mouse.x - s.x);
  // It only answers near its two end tags, so it never gets in the way of the drawing.
  const float tag = ImGui::GetFontSize() * 1.6f;
  const float fromEdge = strip.alongX ? std::min(mouse.x - c.origin.x, c.origin.x + c.size.x - mouse.x) : std::min(mouse.y - c.origin.y, c.origin.y + c.size.y - mouse.y);
  const bool hot = held == &strip || (hovered && app.tool == Tool::Select && away < tag / 2 && fromEdge < tag * 1.4f);
  ImDrawList* d = ImGui::GetWindowDrawList();
  const ImU32 colour = hot ? theme::kChosen : IM_COL32(110, 110, 110, 255);
  const ImVec2 a = strip.alongX ? ImVec2(c.origin.x, s.y) : ImVec2(s.x, c.origin.y), b = strip.alongX ? ImVec2(c.origin.x + c.size.x, s.y) : ImVec2(s.x, c.origin.y + c.size.y);
  const float len = strip.alongX ? c.size.x : c.size.y;
  for (float t = 0; t < len; t += 14) {
    const float e = std::min(t + 8, len);
    d->AddLine(strip.alongX ? ImVec2(a.x + t, a.y) : ImVec2(a.x, a.y + t), strip.alongX ? ImVec2(a.x + e, a.y) : ImVec2(a.x, a.y + e), colour, 1);
  }
  for (const bool first : {true, false}) {
    const ImVec2 o = first ? a : b;
    const float dir = first ? 1.0f : -1.0f;
    const ImVec2 tip = strip.alongX ? ImVec2(o.x + dir * tag, o.y) : ImVec2(o.x, o.y + dir * tag);
    const ImVec2 p = strip.alongX ? ImVec2(o.x, o.y - tag * 0.4f) : ImVec2(o.x - tag * 0.4f, o.y), q = strip.alongX ? ImVec2(o.x, o.y + tag * 0.4f) : ImVec2(o.x + tag * 0.4f, o.y);
    d->AddTriangleFilled(p, q, tip, colour);
  }
  if (hot) {
    ImGui::SetMouseCursor(strip.alongX ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
    app.hint = "Drag to choose where the depth strip looks";
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) held = &strip;
  }
  if (held == &strip) {
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      const Vec2 at = c.toModel(mouse);
      strip.position = strip.alongX ? at.y : at.x;
    } else held = nullptr;
  }
  return hot;
}

}  // namespace

void drawPlanWindow(App& app, const PlanView& plan) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
  const bool open = ImGui::Begin(windowName(app, plan).c_str());
  ImGui::PopStyleVar();
  if (open) {
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows) || ImGui::IsWindowAppearing()) app.currentPlan = app.activeView = plan.id;
    PlanState& state = app.plans[plan.id];
    if (state.version != app.history.version()) {
      state.drawing = prepare(drawPlan(app.shapes(plan.detail), plan.range, plan.detail), app.shapes(plan.detail).materials(plan.detail), {plan.scale, true});
      state.version = app.history.version();
    }
    Vec2 low, high;
    const bool anything = boundsOf(state.drawing, low, high);
    static float stripWidth = 0;
    if (stripWidth == 0) stripWidth = ImGui::GetFontSize() * 25, state.strip.position = 0;
    ImVec2 room = ImGui::GetContentRegionAvail();
    const float split = 6;
    if (app.showStrip) stripWidth = std::clamp(stripWidth, 120.0f, std::max(130.0f, room.x - 200));
    const float bar = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
    const ImVec2 size{app.showStrip ? room.x - stripWidth - split : room.x, room.y - bar};
    ImGui::BeginGroup();

    Canvas& c = state.canvas;
    const bool hovered = c.begin("plan", size, theme::kPaper);
    if (!c.fitted) {
      if (state.strip.position == 0) state.strip.position = anything ? low.x + (high.x - low.x) * 0.23 : 1;
      c.fit(anything ? low : Vec2{0, 0}, anything ? high : Vec2{10000, 8000});
    }
    ImDrawList* d = ImGui::GetWindowDrawList();
    drawPrepared(d, c, state.drawing, app.thin(plan.id));

    for (const SectionView& s : app.model().sections) {   // where the section views cut
      const ImVec2 a = c.toScreen(s.start), b = c.toScreen(s.end);
      d->AddLine(a, b, IM_COL32(150, 60, 20, 110), 1);
      const char* letter = s.name.empty() ? "" : &s.name.back();
      for (const ImVec2 p : {a, b}) {
        const float r = ImGui::GetFontSize() * 0.75f;
        const ImVec2 t = ImGui::CalcTextSize(letter);
        d->AddCircleFilled(p, r, theme::kPaper);
        d->AddCircle(p, r, IM_COL32(150, 60, 20, 255));
        d->AddText({p.x - t.x / 2, p.y - t.y / 2}, IM_COL32(150, 60, 20, 255), letter);
      }
    }
    if (const auto extent = extentOf(app.model(), app.selected); extent && zoneOf(app.model(), plan.range, extent->bottom, extent->top) != Zone::Hidden) {
      const Opening* o = find(app.model().openings, app.selected);
      const Wall* w = o ? find(app.model().walls, o->wall) : nullptr;
      drawRegionOutline(d, c, w ? wallStretch(app.model(), *w, o->centre - o->width / 2, o->centre + o->width / 2) : app.building().outlineOf(app.selected), theme::kChosen, 2.5f);
    }
    for (const Join& j : app.building().joins)
      if (j.kind == JoinKind::Unresolved) d->AddCircle(c.toScreen(j.at), 14, theme::kWarning, 0, 2);

    if (hovered) app.cursor = c.toModel(ImGui::GetIO().MousePos), app.cursorValid = true;
    const bool onStripLine = app.showStrip && updateStripLine(app, state, c, hovered);
    if (!onStripLine) {
      switch (app.tool) {
        case Tool::Select:
          if (!updateGrips(app, plan, c, hovered)) updateSelecting(app, plan, c, hovered);
          break;
        case Tool::Wall: updateWallTool(app, plan, c, hovered); break;
        case Tool::Window:
        case Tool::Door: updateOpeningTool(app, plan, c, hovered); break;
      }
    }
    c.end();
    drawViewBar(app, plan.id, plan.detail);
    ImGui::EndGroup();

    if (app.showStrip) {
      ImGui::SameLine(0, 0);
      ImGui::InvisibleButton("split", {split, room.y});
      if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
      if (ImGui::IsItemActive()) stripWidth -= ImGui::GetIO().MouseDelta.x;
      ImGui::SameLine(0, 0);
      drawDepthStrip(app, plan, state, {stripWidth, room.y});
    }
  }
  ImGui::End();
}

}  // namespace archstruct
