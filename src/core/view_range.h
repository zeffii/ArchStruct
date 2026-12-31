// What a plan shows, from four heights:
//
//   top   ----------------  above this: not shown
//         overhead          dashed
//   cut   ================  what crosses it is cut: heavy lines and hatches
//         below             medium lines
//   bottom ---------------
//         beyond            light lines
//   depth ----------------  under this: not shown
//
// Each height can hang from any level, so it moves with that level.
#pragma once
#include <string>
#include <vector>

namespace archstruct {
struct Model;

struct RangeHeight { int level = 0; double offset = 0; };
enum class RangeLine { Top, Cut, Bottom, Depth };
constexpr int kRangeLines = 4;
struct ViewRange {
  RangeHeight lines[kRangeLines];   // in the order of RangeLine: top to bottom
  RangeHeight& at(RangeLine l) { return lines[static_cast<int>(l)]; }
  const RangeHeight& at(RangeLine l) const { return lines[static_cast<int>(l)]; }
};
const char* nameOf(RangeLine l);
double heightOf(const Model& m, const ViewRange& r, RangeLine l);
// Moves one line to an absolute height, pushing the others along where needed so the order always holds.
void moveLine(const Model& m, ViewRange& r, RangeLine l, double height);

// A named set of the four heights that works on any floor: each one is measured from the plan's own level, or from the
// level above or below it.
enum class From { ThisLevel, LevelAbove, LevelBelow };
struct PresetHeight { From from = From::ThisLevel; double offset = 0; };
struct RangePreset { int id = 0; std::string name; PresetHeight lines[kRangeLines]; };
std::vector<RangePreset> standardPresets();   // what a new project starts with (ids still to be given)
ViewRange rangeFrom(const Model& m, const RangePreset& p, int level);
RangePreset presetFrom(const Model& m, const ViewRange& r, int level);
bool sameHeights(const Model& m, const ViewRange& a, const ViewRange& b);

enum class Zone { Hidden, Overhead, Cut, Below, Beyond };
const char* nameOf(Zone z);
Zone zoneOf(const Model& m, const ViewRange& r, double bottom, double top);

// Why an element is or isn't in the plan, in words, and the line to move if it is hidden.
struct Explanation { Zone zone = Zone::Hidden; std::string reason; bool fixable = false; RangeLine line = RangeLine::Top; double height = 0; };
Explanation explain(const Model& m, const ViewRange& r, double bottom, double top);

}  // namespace archstruct
