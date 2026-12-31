// The building as upright solids: a plan region, one material, a bottom and a top.
// The plan, the section and the 3D view are all made from this one list, so they cannot disagree.
#pragma once
#include "core/wall_joins.h"

namespace archstruct {

struct Solid {
  Id element = kNone;     // the wall, slab or opening it belongs to
  Id material = kNone;
  Region region;
  double bottom = 0, top = 0;
};

struct Building {
  std::vector<Solid> solids;
  std::vector<Join> joins;
  Region outlineOf(Id element) const;   // seen from above, everything together
};

Building buildSolids(const Model& m);

// The same building with every buildup as one solid layer in its own colour, for coarse views. Walls are joined again as
// plain masses, so no plaster steps or tongues of blockwork are left at the joins.
struct Masses { Model model; Building building; };
Masses massesOf(const Model& m);

}  // namespace archstruct
