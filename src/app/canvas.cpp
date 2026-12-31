#include "app/canvas.h"
#include "app/theme.h"
#include <algorithm>

namespace archstruct {

void Canvas::fit(Vec2 low, Vec2 high, double margin) {
  centre = (low + high) * 0.5;
  const double w = std::max(high.x - low.x, 1.0), h = std::max(high.y - low.y, 1.0);
  zoom = std::max(1e-4, std::min(std::max(size.x - 2 * margin, 20.0) / w, std::max(size.y - 2 * margin, 20.0) / h));
  fitted = true;
}

bool Canvas::begin(const char* id, ImVec2 wanted, ImU32 background) {
  const ImVec2 before = size;
  size = {std::max(wanted.x, 20.0f), std::max(wanted.y, 20.0f)};
  if (!moved && (size.x != before.x || size.y != before.y)) fitted = false;
  origin = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton(id, size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
  const bool hovered = ImGui::IsItemHovered();
  ImGuiIO& io = ImGui::GetIO();
  if (ImGui::IsItemActive() && (ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0) || ImGui::IsMouseDragging(ImGuiMouseButton_Right, 3))) {
    moved = true;
    centre = centre - Vec2{io.MouseDelta.x / zoom, -io.MouseDelta.y / zoom};
  }
  if (hovered && io.MouseWheel != 0) {
    moved = true;
    const Vec2 under = toModel(io.MousePos);
    zoom = std::clamp(zoom * std::pow(1.2, static_cast<double>(io.MouseWheel)), 1e-3, 20.0);
    centre = centre + (under - toModel(io.MousePos));   // keep what is under the pointer there
  }
  if (hovered && (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Middle) || (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false)))) fitted = moved = false;
  ImDrawList* list = ImGui::GetWindowDrawList();
  const ImVec2 corner{origin.x + size.x, origin.y + size.y};
  list->AddRectFilled(origin, corner, background);
  list->PushClipRect(origin, corner, true);
  return hovered;
}

void Canvas::end() {
  ImDrawList* list = ImGui::GetWindowDrawList();
  list->PopClipRect();
  list->AddRect(origin, {origin.x + size.x, origin.y + size.y}, theme::kFrame);
}

static ImU32 blend(Colour c, Colour paper, double amount) {
  const auto mix = [&](int a, int b) { return static_cast<int>(a * amount + b * (1 - amount)); };
  return IM_COL32(mix(c.r, paper.r), mix(c.g, paper.g), mix(c.b, paper.b), 255);
}

PreparedDrawing prepare(const Drawing& d, const Model& m, const DrawOptions& options) {
  PreparedDrawing out;
  out.scale = options.scale;
  out.paths = d.paths;
  for (const DrawnArea& area : d.areas) {
    PreparedArea p;
    p.area = area;
    if (area.filled) {
      p.triangles = trianglesOf(area.region);
      const Material* material = find(m.materials, area.hatchMaterial);
      p.fill = toImU32(theme::kPaperColour);
      if (material) {
        p.fill = area.flat || material->cutHatch == Hatch::Solid ? toImU32(material->colour) : blend(material->colour, theme::kPaperColour, 0.45);
        if (options.hatches && !area.flat)
          for (const HatchFamily& f : familiesOf(material->cutHatch)) addHatchLines(area.region, f, options.scale, p.hatch);
      }
    }
    out.areas.push_back(std::move(p));
  }
  return out;
}

static float pixelsOf(double paperWeight, double scale, const Canvas& c, bool thin) {
  if (thin) return 1.0f;
  return std::max(1.0f, static_cast<float>(paperWeight * scale * c.zoom));   // true to paper once zoomed in enough
}

static void drawDashed(ImDrawList* list, ImVec2 a, ImVec2 b, ImU32 colour, float thickness, float dash, float gap) {
  const float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
  if (len < 0.5f || len > 20000) return;
  for (float at = 0; at < len; at += dash + gap) {
    const float to = std::min(at + dash, len);
    list->AddLine({a.x + dx * at / len, a.y + dy * at / len}, {a.x + dx * to / len, a.y + dy * to / len}, colour, thickness);
  }
}

static void strokePoints(ImDrawList* list, const std::vector<ImVec2>& points, bool closed, const LineStyle& style, double scale, const Canvas& c, bool thin) {
  if (points.size() < 2) return;
  const float thickness = pixelsOf(style.weight, scale, c, thin);
  const ImU32 colour = toImU32(style.colour);
  if (style.dash == Dash::Solid) {
    list->AddPolyline(points.data(), static_cast<int>(points.size()), colour, thickness, closed ? ImDrawFlags_Closed : ImDrawFlags_None);
    return;
  }
  const float dash = std::max(5.0f, static_cast<float>(3.0 * scale * c.zoom)), gap = std::max(3.0f, static_cast<float>(1.5 * scale * c.zoom));
  for (size_t i = 0; i + (closed ? 0 : 1) < points.size(); ++i) drawDashed(list, points[i], points[(i + 1) % points.size()], colour, thickness, dash, gap);
}

void drawPrepared(ImDrawList* list, const Canvas& c, const PreparedDrawing& d, bool thinLines) {
  const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
  std::vector<ImVec2> points;
  for (const PreparedArea& p : d.areas) {
    const int count = static_cast<int>(p.triangles.size());
    // Plain triangles without soft edges, so neighbours meet without a pale seam between them.
    for (int from = 0; from < count; from += 3000) {
      const int n = std::min(3000, count - from);
      list->PrimReserve(n, n);
      for (int i = 0; i < n; ++i) list->PrimVtx(c.toScreen(p.triangles[static_cast<size_t>(from + i)]), white, p.fill);
    }
    // Hatches fade out as they get too fine to read.
    const double spacing = 1.7 * d.scale * c.zoom;
    if (spacing > 2.5) {
      const int alpha = static_cast<int>(std::clamp((spacing - 2.5) / 3.5, 0.15, 1.0) * 150);
      const float thickness = pixelsOf(0.1, d.scale, c, thinLines);
      for (const auto& [a, b] : p.hatch) list->AddLine(c.toScreen(a), c.toScreen(b), IM_COL32(40, 40, 40, alpha), thickness);
    }
    if (p.area.outline.weight > 0)
      for (const auto& path : p.area.region) {
        points.clear();
        for (const auto& q : path) points.push_back(c.toScreen({q.x, q.y}));
        strokePoints(list, points, true, p.area.outline, d.scale, c, thinLines);
      }
  }
  for (const DrawnPath& path : d.paths) {
    points.clear();
    for (const Vec2& q : path.points) points.push_back(c.toScreen(q));
    strokePoints(list, points, false, path.style, d.scale, c, thinLines);
  }
}

void drawRegionOutline(ImDrawList* list, const Canvas& c, const Region& r, ImU32 colour, float thickness) {
  std::vector<ImVec2> points;
  for (const auto& path : r) {
    points.clear();
    for (const auto& q : path) points.push_back(c.toScreen({q.x, q.y}));
    list->AddPolyline(points.data(), static_cast<int>(points.size()), colour, thickness, ImDrawFlags_Closed);
  }
}

bool boundsOf(const PreparedDrawing& d, Vec2& low, Vec2& high) {
  low = {1e300, 1e300}, high = {-1e300, -1e300};
  for (const PreparedArea& a : d.areas)
    for (const auto& path : a.area.region)
      for (const auto& p : path) low = {std::min(low.x, p.x), std::min(low.y, p.y)}, high = {std::max(high.x, p.x), std::max(high.y, p.y)};
  return low.x <= high.x;
}

}  // namespace archstruct
