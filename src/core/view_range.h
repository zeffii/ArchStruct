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

enum class Zone { Hidden, Overhead, Cut, Below, Beyond };
const char* nameOf(Zone z);
Zone zoneOf(const Model& m, const ViewRange& r, double bottom, double top);

// Why an element is or isn't in the plan, in words, and the line to move if it is hidden.
struct Explanation { Zone zone = Zone::Hidden; std::string reason; bool fixable = false; RangeLine line = RangeLine::Top; double height = 0; };
Explanation explain(const Model& m, const ViewRange& r, double bottom, double top);

}  // namespace archstruct
