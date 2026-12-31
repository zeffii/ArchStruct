#include "core/drawing.h"
#include <algorithm>
#include <map>
#include <numbers>

namespace archstruct {
namespace {

constexpr LineStyle kBelow{0.25}, kBeyond{0.13, Dash::Solid, {130, 130, 130}}, kOverhead{0.18, Dash::Dashed, {90, 90, 90}};

void append(Region& to, const Region& from) { to.insert(to.end(), from.begin(), from.end()); }

// Everything one drawing cuts through. Windows and doors are kept apart: they are drawn in full at every level of detail.
struct CutRegions { std::map<Id, Region> building, openings; };

// Same material merges, so no line is left between two pieces of block.
void addAreas(const Model& m, std::map<Id, Region>& byMaterial, bool flat, bool outlined, Drawing& d) {
  for (auto& [id, region] : byMaterial) {
    const Material* material = find(m.materials, id);
    d.areas.push_back({unite(region), true, id, {outlined ? (material ? material->cutWeight : 0.25) : 0}, flat});
  }
}

// `outline`: one line around these instead of a line around every layer (medium detail).
void addCut(const Model& m, CutRegions& cut, bool flat, CutRegions* outline, Drawing& d) {
  Region all;
  if (outline) {
    for (const auto& [id, region] : outline->building) append(all, region);
    all = unite(all);
    d.areas.push_back({all, true, kNone, {0}});   // plain paper first, so nothing lower down shows through a cavity
  }
  addAreas(m, cut.building, flat, !outline, d);
  if (outline) d.areas.push_back({all, false, kNone, {0.5}});
  addAreas(m, cut.openings, flat, true, d);
}

void addDoorSwing(const Model& m, const Opening& o, Drawing& d) {
  const Wall* w = find(m.walls, o.wall);
  const Buildup* b = w ? find(m.buildups, w->buildup) : nullptr;
  if (!b) return;
  const Vec2 along = normalised(w->end - w->start);
  const Vec2 inside = leftOf(along) * (w->flipped ? 1.0 : -1.0);
  const Vec2 hinge = w->start + along * (o.centre - o.width / 2) + inside * (b->thickness() - b->settingOut);
  d.paths.push_back({{hinge, hinge + inside * o.width}, {0.35}});
  DrawnPath arc{{}, {0.13}};
  for (int i = 0; i <= 24; ++i) {
    const double t = i / 24.0 * std::numbers::pi / 2;
    arc.points.push_back(hinge + along * (std::cos(t) * o.width) + inside * (std::sin(t) * o.width));
  }
  d.paths.push_back(arc);
}

}  // namespace

static CutRegions cutByPlan(const Model& m, const Building& b, const ViewRange& range) {
  CutRegions cut;
  for (const Solid& s : b.solids) {
    if (zoneOf(m, range, s.bottom, s.top) != Zone::Cut) continue;
    const Opening* opening = find(m.openings, s.element);
    if (opening && opening->kind == OpeningKind::Door) continue;   // drawn open, by its swing
    append((opening ? cut.openings : cut.building)[s.material], s.region);
  }
  return cut;
}

Drawing drawPlan(const Shapes& shapes, const ViewRange& range, Detail detail) {
  if (!shapes.masses) detail = Detail::Fine;
  const bool coarse = detail == Detail::Coarse;
  const Model& m = coarse ? shapes.masses->model : shapes.model;
  const Building& b = coarse ? shapes.masses->building : shapes.layers;
  const double cutHeight = heightOf(m, range, RangeLine::Cut);
  Drawing d;
  struct Seen { double top; Id element; Region region; Zone zone; };
  std::vector<Seen> below;
  std::map<Id, Region> overhead;
  for (const Solid& s : b.solids) {
    const Zone zone = zoneOf(m, range, s.bottom, s.top);
    if (zone == Zone::Below || zone == Zone::Beyond) {
      // Layers with their tops at the same height are seen as one surface.
      const auto same = std::find_if(below.begin(), below.end(), [&](const Seen& x) { return x.element == s.element && x.top == s.top; });
      if (same == below.end()) below.push_back({s.top, s.element, s.region, zone});
      else append(same->region, s.region);
    } else if (zone == Zone::Overhead) {
      // Only whole elements: the strip of wall over a window is not worth a dashed box.
      const auto extent = extentOf(m, s.element);
      if (extent && extent->bottom > cutHeight && !find(m.openings, s.element)) append(overhead[s.element], s.region);
    }
  }
  std::stable_sort(below.begin(), below.end(), [](const Seen& x, const Seen& y) { return x.top < y.top; });
  for (const Seen& s : below) d.areas.push_back({unite(s.region), true, kNone, s.zone == Zone::Below ? kBelow : kBeyond});

  CutRegions cut = cutByPlan(m, b, range), outline;
  if (detail == Detail::Medium) outline = cutByPlan(shapes.masses->model, shapes.masses->building, range);
  addCut(m, cut, detail != Detail::Fine, detail == Detail::Medium ? &outline : nullptr, d);
  for (const auto& [element, region] : overhead) d.areas.push_back({unite(region), false, kNone, kOverhead});

  for (const Opening& o : m.openings) {
    const auto extent = extentOf(m, o.id);
    if (o.kind == OpeningKind::Door && extent && zoneOf(m, range, extent->bottom, extent->top) == Zone::Cut) addDoorSwing(m, o, d);
  }
  return d;
}

static CutRegions cutBySection(const Model& m, const Building& b, const Line& plane) {
  // A hair to one side, so a plane lying exactly on a face still gives a clean answer.
  const Line nudged{plane.point + leftOf(plane.direction) * 0.0137, plane.direction};
  CutRegions cut;
  for (const Solid& s : b.solids)
    for (const auto& [from, to] : stretchesInside(s.region, nudged))
      append((find(m.openings, s.element) ? cut.openings : cut.building)[s.material], polygon({{from, s.bottom}, {to, s.bottom}, {to, s.top}, {from, s.top}}));
  return cut;
}

Drawing drawSection(const Shapes& shapes, const Line& plane, Detail detail) {
  if (!shapes.masses) detail = Detail::Fine;
  const bool coarse = detail == Detail::Coarse;
  const Model& m = coarse ? shapes.masses->model : shapes.model;
  CutRegions cut = cutBySection(m, coarse ? shapes.masses->building : shapes.layers, plane), outline;
  if (detail == Detail::Medium) outline = cutBySection(shapes.masses->model, shapes.masses->building, plane);
  Drawing d;
  addCut(m, cut, detail != Detail::Fine, detail == Detail::Medium ? &outline : nullptr, d);
  return d;
}

const std::vector<HatchFamily>& familiesOf(Hatch h) {
  static const std::vector<HatchFamily> none, solid;
  static const std::vector<HatchFamily> diagonal{{45, 2.0, 0, {}}};
  static const std::vector<HatchFamily> crossed{{60, 2.2, 0, {}}, {-60, 2.2, 0, {}}};
  static const std::vector<HatchFamily> speckle{{50, 1.7, 1.1, {0.7, -2.9}}, {-25, 2.1, 1.7, {0.5, -3.7}}, {100, 2.6, 0.9, {0.35, -2.3}}};
  static const std::vector<HatchFamily> grain{{20, 1.1, 0, {}}};
  switch (h) {
    case Hatch::Diagonal: return diagonal;
    case Hatch::Crossed: return crossed;
    case Hatch::Speckle: return speckle;
    case Hatch::Grain: return grain;
    case Hatch::Solid: return solid;
    case Hatch::None: break;
  }
  return none;
}

void addHatchLines(const Region& region, const HatchFamily& family, double scale, std::vector<std::pair<Vec2, Vec2>>& out) {
  if (region.empty()) return;
  const double angle = family.angle * std::numbers::pi / 180, spacing = family.spacing * scale;
  const Vec2 along{std::cos(angle), std::sin(angle)}, across = leftOf(along);
  double lowest = 1e300, highest = -1e300;
  for (const auto& path : region)
    for (const auto& p : path) {
      const double d = dot({p.x, p.y}, across);
      lowest = std::min(lowest, d), highest = std::max(highest, d);
    }
  double period = 0;
  for (double dash : family.dashes) period += std::abs(dash) * scale;
  // Lines are counted from the drawing's origin, so the hatch does not swim when an area changes shape.
  for (double row = std::ceil(lowest / spacing); row * spacing <= highest; ++row) {
    const Line line{across * (row * spacing), along};
    for (const auto& [from, to] : stretchesInside(region, line)) {
      if (period <= 0) {
        out.emplace_back(line.point + along * from, line.point + along * to);
        continue;
      }
      const double start = row * family.shift * scale;
      for (double at = start + std::floor((from - start) / period) * period; at < to; at += period) {
        double pen = at;
        for (double dash : family.dashes) {
          const double next = pen + std::abs(dash) * scale;
          if (dash > 0 && next > from && pen < to) out.emplace_back(line.point + along * std::max(pen, from), line.point + along * std::min(next, to));
          pen = next;
        }
      }
    }
  }
}

}  // namespace archstruct
