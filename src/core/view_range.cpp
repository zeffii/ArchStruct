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

std::vector<RangePreset> standardPresets() {
  constexpr From here = From::ThisLevel, above = From::LevelAbove, below = From::LevelBelow;
  return {
      {0, "Floor plan", {{here, 2300}, {here, 1200}, {here, -50}, {here, -500}}},
      {0, "Floor plan, floor over dashed", {{above, 100}, {here, 1200}, {here, -50}, {here, -500}}},
      {0, "High windows", {{here, 2600}, {here, 1900}, {here, -50}, {here, -500}}},
      {0, "Down to the floor below", {{here, 2300}, {here, 1200}, {here, -50}, {below, -50}}},
      {0, "Inside the floor", {{here, 0}, {here, -100}, {here, -400}, {here, -400}}},
      {0, "Foundations", {{here, 100}, {here, -300}, {here, -1500}, {here, -3000}}},
      {0, "Roof, from above", {{here, 6000}, {here, 5000}, {here, 0}, {here, -1000}}},
  };
}

// The nearest level above (direction 1) or below (-1), or nullptr.
static const Level* neighbour(const Model& m, int level, int direction) {
  const double here = heightOf(m, level);
  const Level* best = nullptr;
  for (const Level& l : m.levels)
    if ((l.height - here) * direction > 0 && (!best || (l.height - best->height) * direction < 0)) best = &l;
  return best;
}

ViewRange rangeFrom(const Model& m, const RangePreset& p, int level) {
  ViewRange r;
  for (int i = 0; i < kRangeLines; ++i) {
    const PresetHeight& h = p.lines[i];
    const Level* other = h.from == From::ThisLevel ? nullptr : neighbour(m, level, h.from == From::LevelAbove ? 1 : -1);
    if (other) r.lines[i] = {other->id, h.offset};
    else r.lines[i] = {level, h.offset + (h.from == From::LevelAbove ? 3000 : h.from == From::LevelBelow ? -1000 : 0)};   // the top or bottom floor
    // On an unusually low storey a line could land above the one before it: it stops there instead.
    if (i > 0) {
      const double limit = heightOf(m, r, static_cast<RangeLine>(i - 1));
      if (heightOf(m, r, static_cast<RangeLine>(i)) > limit) r.lines[i].offset = limit - heightOf(m, r.lines[i].level);
    }
  }
  return r;
}

RangePreset presetFrom(const Model& m, const ViewRange& r, int level) {
  RangePreset p;
  const Level *above = neighbour(m, level, 1), *below = neighbour(m, level, -1);
  for (int i = 0; i < kRangeLines; ++i) {
    const RangeHeight& h = r.lines[i];
    if (above && h.level == above->id) p.lines[i] = {From::LevelAbove, h.offset};
    else if (below && h.level == below->id) p.lines[i] = {From::LevelBelow, h.offset};
    else p.lines[i] = {From::ThisLevel, heightOf(m, h.level) + h.offset - heightOf(m, level)};
  }
  return p;
}

bool sameHeights(const Model& m, const ViewRange& a, const ViewRange& b) {
  for (int i = 0; i < kRangeLines; ++i) {
    const double difference = heightOf(m, a, static_cast<RangeLine>(i)) - heightOf(m, b, static_cast<RangeLine>(i));
    if (difference > 0.01 || difference < -0.01) return false;
  }
  return true;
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
