#include "core/solids.h"
#include <algorithm>
#include <map>
#include <set>

namespace archstruct {
namespace {

// Members across a band: one at each end of the run and one at every spacing.
std::vector<double> memberCentres(double from, double to, const Framing& f) {
  std::vector<double> centres;
  if (to - from < f.width) return centres;
  for (double at = from + f.width / 2; at < to - f.width * 1.5; at += std::max(f.spacing, f.width)) centres.push_back(at);
  centres.push_back(to - f.width / 2);
  return centres;
}

void addWall(const Model& m, const Wall& w, const std::vector<const LayerRun*>& runs, std::vector<Solid>& out) {
  const double base = wallBase(m, w), top = base + w.height;
  const Buildup* buildup = find(m.buildups, w.buildup);
  std::vector<const Opening*> openings;
  std::set<double> heights{base, top};
  for (const Opening& o : m.openings)
    if (o.wall == w.id) {
      openings.push_back(&o);
      for (double h : {base + o.sill, base + o.head})
        if (h > base && h < top) heights.insert(h);
    }

  // Studs: at their spacing along the whole wall, and either side of every opening.
  std::map<int, Region> studs;
  for (const LayerRun* run : runs) {
    const auto& framing = buildup->layers[run->layer].framing;
    if (!framing) continue;
    Region strips;
    const auto addStud = [&](double centre) {
      const Region strip = wallStretch(m, w, centre - framing->width / 2, centre + framing->width / 2);
      strips.push_back(strip.front());
    };
    for (double c : memberCentres(0, length(w.end - w.start), *framing)) addStud(c);
    for (const Opening* o : openings) {
      addStud(o->centre - o->width / 2 - framing->width / 2);
      addStud(o->centre + o->width / 2 + framing->width / 2);
    }
    studs[run->layer] = intersect(run->region, unite(strips));
  }

  // One slice of wall between each pair of heights where an opening starts or stops.
  for (auto h = heights.begin(); std::next(h) != heights.end(); ++h) {
    const double bottom = *h, upper = *std::next(h), middle = (bottom + upper) / 2;
    Region holes;
    for (const Opening* o : openings)
      if (middle > base + o->sill && middle < base + o->head)
        holes.push_back(wallStretch(m, w, o->centre - o->width / 2, o->centre + o->width / 2).front());
    for (const LayerRun* run : runs) {
      const Layer& layer = buildup->layers[run->layer];
      Region region = holes.empty() ? run->region : subtract(run->region, holes);
      if (layer.framing) {
        const Region members = holes.empty() ? studs[run->layer] : subtract(studs[run->layer], holes);
        out.push_back({w.id, layer.framing->material, members, bottom, upper});
        region = subtract(region, members);
      }
      out.push_back({w.id, layer.material, region, bottom, upper});
    }
  }
}

// A window is a pane in a frame for now; a door is a leaf. Both sit in the middle of the wall.
void addOpening(const Model& m, const Opening& o, std::vector<Solid>& out) {
  const Wall* w = find(m.walls, o.wall);
  const Buildup* b = w ? find(m.buildups, w->buildup) : nullptr;
  if (!b) return;
  Id timber = kNone, glass = kNone;
  for (const Material& mat : m.materials) {
    if (mat.name == "Timber") timber = mat.id;
    if (mat.name == "Glass") glass = mat.id;
  }
  const Vec2 along = normalised(w->end - w->start);
  const double middle = (w->flipped ? -1 : 1) * (b->settingOut - b->thickness() / 2);
  const Line axis{w->start + leftOf(along) * middle, along};
  const auto bar = [&](double from, double to, double depth) {
    const Vec2 a = axis.point + along * from, c = axis.point + along * to, off = leftOf(along) * (depth / 2);
    return polygon({a - off, c - off, c + off, a + off});
  };
  const double base = wallBase(m, *w), from = o.centre - o.width / 2, to = o.centre + o.width / 2;
  if (o.kind == OpeningKind::Door) {
    out.push_back({o.id, timber, bar(from, to, 44), base + o.sill, base + o.head});
    return;
  }
  constexpr double frame = 60;
  const double sill = base + o.sill, head = base + o.head;
  out.push_back({o.id, timber, bar(from, to, frame), sill, sill + frame});
  out.push_back({o.id, timber, bar(from, to, frame), head - frame, head});
  out.push_back({o.id, timber, unite(bar(from, from + frame, frame), bar(to - frame, to, frame)), sill + frame, head - frame});
  out.push_back({o.id, glass, bar(from + frame, to - frame, 24), sill + frame, head - frame});
}

void addSlab(const Model& m, const Slab& s, std::vector<Solid>& out) {
  const Buildup* b = find(m.buildups, s.buildup);
  if (!b || s.outline.size() < 3) return;
  const Region outline = unite(polygon(s.outline));
  double top = slabExtent(m, s).second;
  for (const Layer& layer : b->layers) {
    const double bottom = top - layer.thickness;
    Region region = outline;
    if (layer.framing) {   // joists span the short way of the slab's bounding box
      const auto box = Clipper2Lib::GetBounds(outline);
      const bool alongY = box.Width() > box.Height();
      Region strips;
      for (double c : memberCentres(alongY ? box.left : box.top, alongY ? box.right : box.bottom, *layer.framing)) {
        const double a = c - layer.framing->width / 2, z = c + layer.framing->width / 2;
        strips.push_back((alongY ? polygon({{a, box.top}, {z, box.top}, {z, box.bottom}, {a, box.bottom}})
                                 : polygon({{box.left, a}, {box.right, a}, {box.right, z}, {box.left, z}})).front());
      }
      const Region members = intersect(outline, strips);
      out.push_back({s.id, layer.framing->material, members, bottom, top});
      region = subtract(outline, members);
    }
    out.push_back({s.id, layer.material, region, bottom, top});
    top = bottom;
  }
}

}  // namespace

Region Building::outlineOf(Id element) const {
  Region all;
  for (const Solid& s : solids)
    if (s.element == element) all.insert(all.end(), s.region.begin(), s.region.end());
  return unite(all);
}

Masses massesOf(const Model& m) {
  Masses masses{m, {}};
  for (Buildup& b : masses.model.buildups) {
    Material mass{masses.model.newId(), b.name, Hatch::None, b.colour, 0.5, false};
    int priority = 0;
    for (const Layer& l : b.layers) priority = std::max(priority, l.priority);
    b.layers = {Layer{Function::Structure, mass.id, b.thickness(), priority, {}}};
    masses.model.materials.push_back(std::move(mass));
  }
  masses.building = buildSolids(masses.model);
  return masses;
}

Building buildSolids(const Model& m) {
  Building b;
  WallPlan plan = joinWalls(m);
  for (const Wall& w : m.walls) {
    std::vector<const LayerRun*> runs;
    for (const LayerRun& r : plan.runs)
      if (r.wall == w.id) runs.push_back(&r);
    if (!runs.empty()) addWall(m, w, runs, b.solids);
  }
  for (const Opening& o : m.openings) addOpening(m, o, b.solids);
  for (const Slab& s : m.slabs) addSlab(m, s, b.solids);
  std::erase_if(b.solids, [&](const Solid& s) {
    const Material* material = find(m.materials, s.material);
    return s.region.empty() || s.top <= s.bottom || (material && material->air);
  });
  b.joins = std::move(plan.joins);
  return b;
}

}  // namespace archstruct
