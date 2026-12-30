// Plan geometry in millimetres, measured from the project's local origin.
// Regions (areas with holes) are Clipper2 paths, so union, difference and intersection are exact to 1/1000 mm.
#pragma once
#include "clipper2/clipper.h"
#include <cmath>
#include <utility>
#include <vector>

namespace archstruct {

struct Vec2 {
  double x = 0, y = 0;
  Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
  Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
  Vec2 operator*(double k) const { return {x * k, y * k}; }
  bool operator==(const Vec2&) const = default;
};
inline double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline double cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
inline double length(Vec2 a) { return std::hypot(a.x, a.y); }
inline Vec2 normalised(Vec2 a) { const double l = length(a); return l > 0 ? a * (1 / l) : Vec2{1, 0}; }
inline Vec2 leftOf(Vec2 direction) { return {-direction.y, direction.x}; }

struct Line { Vec2 point, direction; };   // an endless line
inline bool parallel(const Line& a, const Line& b) { return std::abs(cross(a.direction, b.direction)) < 1e-6; }
Vec2 meet(const Line& a, const Line& b);  // where two lines cross (they must not be parallel)

using Region = Clipper2Lib::PathsD;
using Interval = std::pair<double, double>;

Region polygon(const std::vector<Vec2>& corners);
Region unite(const Region& a);
Region unite(const Region& a, const Region& b);
Region subtract(const Region& a, const Region& b);
Region intersect(const Region& a, const Region& b);
double areaOf(const Region& r);
bool contains(const Region& r, Vec2 p);

// Fills a region with triangles (three points each), holes left open.
std::vector<Vec2> trianglesOf(const Region& r);

// The stretches of `line` that lie inside the region, as distances along the line from its point.
std::vector<Interval> stretchesInside(const Region& r, const Line& line);

}  // namespace archstruct
