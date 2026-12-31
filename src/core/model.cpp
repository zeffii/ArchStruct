#include "core/model.h"
#include <algorithm>
#include <random>

namespace archstruct {

const char* nameOf(Function f) {
  constexpr const char* names[] = {"Structure", "Insulation", "Cavity", "Membrane", "Board", "Finish"};
  return names[static_cast<int>(f)];
}
const char* nameOf(Detail d) {
  constexpr const char* names[] = {"Coarse", "Medium", "Fine"};
  return names[static_cast<int>(d)];
}
int usualPriority(Function f) {
  constexpr int priorities[] = {90, 50, 10, 60, 40, 20};
  return priorities[static_cast<int>(f)];
}

std::string newSession() {
  std::random_device random;
  std::string s;
  for (int i = 0; i < 4; ++i) s += std::to_string(random()) + "-";
  return s;
}

double Buildup::thickness() const {
  double sum = 0;
  for (const Layer& l : layers) sum += l.thickness;
  return sum;
}

double heightOf(const Model& m, Id level) {
  const Level* l = find(m.levels, level);
  return l ? l->height : 0;
}
double wallBase(const Model& m, const Wall& w) { return heightOf(m, w.level) + w.baseOffset; }

Interval slabExtent(const Model& m, const Slab& s) {
  const Buildup* b = find(m.buildups, s.buildup);
  const double plane = heightOf(m, s.level) + s.offset;
  if (!b) return {plane, plane};
  const double top = plane + b->settingOut;
  return {top - b->thickness(), top};
}

std::optional<Extent> extentOf(const Model& m, Id element) {
  if (const Wall* w = find(m.walls, element)) return Extent{wallBase(m, *w), wallBase(m, *w) + w->height};
  if (const Slab* s = find(m.slabs, element)) {
    const auto [bottom, top] = slabExtent(m, *s);
    return Extent{bottom, top};
  }
  if (const Opening* o = find(m.openings, element))
    if (const Wall* w = find(m.walls, o->wall)) return Extent{wallBase(m, *w) + o->sill, wallBase(m, *w) + o->head};
  return std::nullopt;
}

std::string labelOf(const Model& m, Id element) {
  std::string kind;
  Id buildup = kNone;
  if (const Wall* w = find(m.walls, element)) kind = "Wall", buildup = w->buildup;
  else if (const Slab* s = find(m.slabs, element)) {
    const Buildup* b = find(m.buildups, s->buildup);
    kind = b && b->kind == BuildupKind::Roof ? "Roof" : "Floor", buildup = s->buildup;
  } else if (const Opening* o = find(m.openings, element)) {
    kind = o->kind == OpeningKind::Door ? "Door" : "Window";
    return kind + " " + std::to_string(static_cast<int>(o->width)) + " x " + std::to_string(static_cast<int>(o->head - o->sill));
  }
  const Buildup* b = find(m.buildups, buildup);
  return b ? kind + ": " + b->name : kind;
}

void removeElement(Model& m, Id element) {
  std::erase_if(m.openings, [&](const Opening& o) { return o.id == element || o.wall == element; });
  std::erase_if(m.walls, [&](const Wall& w) { return w.id == element; });
  std::erase_if(m.slabs, [&](const Slab& s) { return s.id == element; });
}

}  // namespace archstruct
