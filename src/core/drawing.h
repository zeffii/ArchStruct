// A 2D drawing: areas and lines in millimetres, with line weights in millimetres on paper.
// The screen draws from this now; PDF export will use the same list later.
#pragma once
#include "core/solids.h"

namespace archstruct {

enum class Dash { Solid, Dashed };
struct LineStyle { double weight = 0.18; Dash dash = Dash::Solid; Colour colour{30, 30, 30}; };   // weight 0: no line

struct DrawnArea {
  Region region;
  bool filled = true;       // covers what was drawn before it
  Id hatchMaterial = kNone; // fill and hatch as this material when cut; kNone: plain paper
  LineStyle outline;
};
struct DrawnPath { std::vector<Vec2> points; LineStyle style; };

struct Drawing {
  std::vector<DrawnArea> areas;   // in order, first at the back
  std::vector<DrawnPath> paths;   // on top of the areas
};

Drawing drawPlan(const Model& m, const Building& b, const ViewRange& range);

// What an upright plane through the line cuts. x runs along the line from its start, y is height.
Drawing drawSection(const Model& m, const Building& b, const Line& plane);

// Straight hatch lines for an area, as in a .pat file: angle, spacing and dashes in mm on paper, times the view's scale.
struct HatchFamily { double angle, spacing, shift; std::vector<double> dashes; };   // dash > 0: line, < 0: gap
const std::vector<HatchFamily>& familiesOf(Hatch h);
void addHatchLines(const Region& region, const HatchFamily& family, double scale, std::vector<std::pair<Vec2, Vec2>>& out);

}  // namespace archstruct
