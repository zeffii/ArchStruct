// Drawing walls: click, click, click. The wall being drawn is really in the model (as an unfinished drag), so its
// joins are worked out while the pointer moves.
#include "app/app.h"
#include "app/theme.h"
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <numbers>

namespace archstruct {

// To a wall's end, then a wall's setting-out line, then square to the last point, then a 50 mm grid.
Vec2 snapped(const App& app, const PlanView& plan, const Canvas& c, Vec2 at, const Vec2* from, Id ignore) {
  const double reach = 10 / c.zoom;
  const auto mark = [&](Vec2 p) {
    const ImVec2 s = c.toScreen(p);
    ImGui::GetWindowDrawList()->AddRect({s.x - 5, s.y - 5}, {s.x + 5, s.y + 5}, theme::kWarning, 0, 2);
    return p;
  };
  double nearest = reach;
  Vec2 best;
  for (const Wall& w : app.model().walls) {
    if (w.level != plan.level || w.id == ignore) continue;
    for (const Vec2 end : {w.start, w.end})
      if (const double d = length(end - at); d < nearest) nearest = d, best = end;
  }
  if (nearest < reach) return mark(best);

  bool square = false;
  if (from) {   // square to the start, within three degrees
    const Vec2 d = at - *from;
    const double slack = std::tan(3 * std::numbers::pi / 180);
    if (std::abs(d.y) < std::abs(d.x) * slack) at.y = from->y, square = true;
    else if (std::abs(d.x) < std::abs(d.y) * slack) at.x = from->x, square = true;
  }
  for (const Wall& w : app.model().walls) {
    if (w.level != plan.level || w.id == ignore) continue;
    const Vec2 direction = normalised(w.end - w.start);
    const double along = dot(at - w.start, direction), across = dot(at - w.start, leftOf(direction));
    if (along < 0 || along > length(w.end - w.start) || std::abs(across) > reach) continue;
    const Line wall{w.start, direction};
    if (square && !parallel(wall, {*from, normalised(at - *from)})) return mark(meet(wall, {*from, normalised(at - *from)}));
    if (!square) return mark(w.start + direction * (std::round(along / 50) * 50));
  }
  const auto grid = [](double v) { return std::round(v / 50) * 50; };
  if (square && from) return at.y == from->y ? Vec2{grid(at.x), at.y} : Vec2{at.x, grid(at.y)};
  return {grid(at.x), grid(at.y)};
}

static double heightToNextLevel(const Model& m, Id level) {
  const double here = heightOf(m, level);
  double height = 0;
  for (const Level& l : m.levels)
    if (l.height > here && (height == 0 || l.height - here < height)) height = l.height - here;
  return height > 0 ? height : 2700;
}

void updateWallTool(App& app, const PlanView& plan, const Canvas& c, bool hovered) {
  WallToolState& t = app.wallTool;
  if (!hovered) return;
  app.hint = t.drawing ? "Click for the next corner. Space swaps inside and outside, Esc ends" : "Click where the wall starts";
  const Id drawn = t.drawing && !app.model().walls.empty() ? app.model().walls.back().id : kNone;
  const Vec2 at = snapped(app, plan, c, c.toModel(ImGui::GetIO().MousePos), t.drawing ? &t.start : nullptr, drawn);
  if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) t.flipped = !t.flipped;
  const auto show = [&](Vec2 to) {
    app.history.preview([&](Model& m) {
      if (length(to - t.start) > 50) m.walls.push_back({m.newId(), t.buildup, plan.level, t.start, to, 0, heightToNextLevel(m, plan.level), t.flipped});
    });
  };
  if (t.drawing) {
    static Vec2 last;
    static bool lastFlipped = false;
    static Id lastBuildup = kNone;
    if (!(at == last) || lastFlipped != t.flipped || lastBuildup != t.buildup) show(at);   // rebuild only when it moves
    last = at, lastFlipped = t.flipped, lastBuildup = t.buildup;
    const ImVec2 s = c.toScreen(at);
    char text[64];
    std::snprintf(text, sizeof text, "%.0f", length(at - t.start));
    const ImVec2 size = ImGui::CalcTextSize(text);
    ImGui::GetWindowDrawList()->AddRectFilled({s.x + 14, s.y + 10}, {s.x + 22 + size.x, s.y + 14 + size.y}, IM_COL32(255, 255, 225, 255));
    ImGui::GetWindowDrawList()->AddRect({s.x + 14, s.y + 10}, {s.x + 22 + size.x, s.y + 14 + size.y}, theme::kFrame);
    ImGui::GetWindowDrawList()->AddText({s.x + 18, s.y + 12}, theme::kText, text);
  }
  if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return;
  if (t.drawing) {
    if (length(at - t.start) <= 50) return;
    show(at);
    app.history.finishDrag();
  }
  app.history.beginDrag("Draw wall");
  t.drawing = true;
  t.start = at;
}

}  // namespace archstruct
