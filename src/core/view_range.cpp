#include "core/view_range.h"
#include "core/model.h"
#include <cstdio>

namespace archstruct {

const char* nameOf(RangeLine l) {
  constexpr const char* names[] = {"Top", "Cut", "Bottom", "Depth"};
  return names[static_cast<int>(l)];
}
const char* nameOf(Zone z) {
  constexpr const char* names[] = {"Hidden", "Overhead", "Cut", "Below", "Beyond"};
  return names[static_cast<int>(z)];
}

double heightOf(const Model& m, const ViewRange& r, RangeLine l) {
  return heightOf(m, r.at(l).level) + r.at(l).offset;
}

void moveLine(const Model& m, ViewRange& r, RangeLine l, double height) {
  const int moved = static_cast<int>(l);
  const auto place = [&](int i, double h) { r.lines[i].offset = h - heightOf(m, r.lines[i].level); };
  place(moved, height);
  for (int i = 0; i < kRangeLines; ++i) {
    const double h = heightOf(m, r, static_cast<RangeLine>(i));
    if ((i < moved && h < height) || (i > moved && h > height)) place(i, height);
  }
}

Zone zoneOf(const Model& m, const ViewRange& r, double bottom, double top) {
  const double cut = heightOf(m, r, RangeLine::Cut);
  // A cut exactly on a sill or head counts as just above it, so a wall is always cut by one of its slices.
  if (bottom <= cut && top > cut) return Zone::Cut;
  if (bottom > cut) return bottom < heightOf(m, r, RangeLine::Top) ? Zone::Overhead : Zone::Hidden;
  if (top >= heightOf(m, r, RangeLine::Bottom)) return Zone::Below;
  return top >= heightOf(m, r, RangeLine::Depth) ? Zone::Beyond : Zone::Hidden;
}

Explanation explain(const Model& m, const ViewRange& r, double bottom, double top) {
  Explanation e;
  e.zone = zoneOf(m, r, bottom, top);
  char text[200];
  switch (e.zone) {
    case Zone::Cut: e.reason = "The cut plane goes through it."; break;
    case Zone::Overhead: e.reason = "It is above the cut plane, so it is dashed."; break;
    case Zone::Below: e.reason = "It is below the cut plane."; break;
    case Zone::Beyond: e.reason = "It is under Bottom, so it is drawn light."; break;
    case Zone::Hidden: {
      const bool above = bottom > heightOf(m, r, RangeLine::Cut);
      e.fixable = true;
      e.line = above ? RangeLine::Top : RangeLine::Depth;
      e.height = above ? bottom + 1 : top;
      std::snprintf(text, sizeof text, "It %s at %g, %s %s (%g).", above ? "starts" : "ends", above ? bottom : top,
                    above ? "at or above" : "under", nameOf(e.line), heightOf(m, r, e.line));
      e.reason = text;
    }
  }
  return e;
}

}  // namespace archstruct
