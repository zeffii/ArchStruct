#include "core/geometry.h"
#include <algorithm>

namespace archstruct {
using namespace Clipper2Lib;
static constexpr int kDecimals = 3;   // Clipper works on a 1/1000 mm grid

Vec2 meet(const Line& a, const Line& b) {
  const double t = cross(b.point - a.point, b.direction) / cross(a.direction, b.direction);
  return a.point + a.direction * t;
}

Region polygon(const std::vector<Vec2>& corners) {
  PathD path;
  for (const Vec2& c : corners) path.emplace_back(c.x, c.y);
  if (Area(path) < 0) std::reverse(path.begin(), path.end());
  return {path};
}

// Drops points in the middle of straight edges, and slivers that have collapsed to nothing.
static Region tidy(const Region& r) {
  Region clean;
  for (const PathD& path : r) {
    PathD trimmed = TrimCollinear(path, kDecimals);
    if (trimmed.size() >= 3 && std::abs(Area(trimmed)) > 0.01) clean.push_back(std::move(trimmed));
  }
  return clean;
}

Region unite(const Region& a) { return tidy(Union(a, FillRule::NonZero, kDecimals)); }
Region unite(const Region& a, const Region& b) { return tidy(Union(a, b, FillRule::NonZero, kDecimals)); }
Region subtract(const Region& a, const Region& b) { return tidy(Difference(a, b, FillRule::NonZero, kDecimals)); }
Region intersect(const Region& a, const Region& b) { return tidy(Intersect(a, b, FillRule::NonZero, kDecimals)); }
double areaOf(const Region& r) { return Area(r); }

bool contains(const Region& r, Vec2 p) {
  bool inside = false;
  for (const PathD& path : r)
    if (PointInPolygon(PointD(p.x, p.y), path) != PointInPolygonResult::IsOutside) inside = !inside;
  return inside;
}

// Cuts the region into level strips at every corner. Slower and coarser than a proper triangulation, but it cannot fail.
static std::vector<Vec2> stripTriangles(const Region& r) {
  std::vector<double> heights;
  for (const PathD& path : r)
    for (const PointD& p : path) heights.push_back(p.y);
  std::sort(heights.begin(), heights.end());
  heights.erase(std::unique(heights.begin(), heights.end()), heights.end());
  std::vector<Vec2> triangles;
  for (size_t i = 0; i + 1 < heights.size(); ++i) {
    const double low = heights[i], high = heights[i + 1], inset = (high - low) * 1e-6;
    const auto lower = stretchesInside(r, {{0, low + inset}, {1, 0}}), upper = stretchesInside(r, {{0, high - inset}, {1, 0}});
    if (lower.size() != upper.size()) continue;
    for (size_t k = 0; k < lower.size(); ++k) {
      const Vec2 a{lower[k].first, low}, b{lower[k].second, low}, c{upper[k].second, high}, d{upper[k].first, high};
      triangles.insert(triangles.end(), {a, b, c, a, c, d});
    }
  }
  return triangles;
}

std::vector<Vec2> trianglesOf(const Region& r) {
  if (r.empty()) return {};
  Region cut;
  std::vector<Vec2> triangles;
  double area = 0;
  if (Triangulate(r, kDecimals, cut) == TriangulateResult::success)
    for (const PathD& t : cut) {
      if (t.size() != 3) continue;
      area += std::abs(Area(t));
      for (const PointD& p : t) triangles.push_back({p.x, p.y});
    }
  const double wanted = areaOf(r);
  return std::abs(area - wanted) <= wanted * 1e-3 + 1 ? triangles : stripTriangles(r);
}

std::vector<Interval> stretchesInside(const Region& r, const Line& line) {
  std::vector<double> hits;
  const Vec2 normal = leftOf(line.direction);
  for (const PathD& path : r)
    for (size_t i = 0; i < path.size(); ++i) {
      const PointD& p = path[i];
      const PointD& q = path[(i + 1) % path.size()];
      const Vec2 a{p.x, p.y}, b{q.x, q.y};
      const double da = dot(a - line.point, normal), db = dot(b - line.point, normal);
      if ((da >= 0) == (db >= 0)) continue;
      hits.push_back(dot(a + (b - a) * (da / (da - db)) - line.point, line.direction));
    }
  std::sort(hits.begin(), hits.end());
  std::vector<Interval> stretches;
  for (size_t i = 0; i + 1 < hits.size(); i += 2)
    if (hits[i + 1] - hits[i] > 1e-6) stretches.emplace_back(hits[i], hits[i + 1]);
  return stretches;
}

}  // namespace archstruct
