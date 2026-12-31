// A 2D drawing: areas and lines in millimetres, with line weights in millimetres on paper.
// The screen draws from this now; PDF export will use the same list later. Thin lines on screen are a choice made while
// painting (see app/canvas), so they are never in here.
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
  bool flat = false;        // the material's plain colour, with no hatch
};
struct DrawnPath { std::vector<Vec2> points; LineStyle style; };

struct Drawing {
  std::vector<DrawnArea> areas;   // in order, first at the back
  std::vector<DrawnPath> paths;   // on top of the areas
};

// What to draw from: the building in layers and, for anything but Fine, as masses too (else that may be null).
struct Shapes {
  const Model& model;
  const Building& layers;
  const Masses* masses = nullptr;
  // The model whose materials a drawing at this detail names.
  const Model& materials(Detail d) const { return d == Detail::Coarse && masses ? masses->model : model; }
};

Drawing drawPlan(const Shapes& shapes, const ViewRange& range, Detail detail = Detail::Fine);

// What an upright plane through the line cuts. x runs along the line from its start, y is height.
Drawing drawSection(const Shapes& shapes, const Line& plane, Detail detail = Detail::Fine);

// Straight hatch lines for an area, as in a .pat file: angle, spacing and dashes in mm on paper, times the view's scale.
struct HatchFamily { double angle, spacing, shift; std::vector<double> dashes; };   // dash > 0: line, < 0: gap
const std::vector<HatchFamily>& familiesOf(Hatch h);
void addHatchLines(const Region& region, const HatchFamily& family, double scale, std::vector<std::pair<Vec2, Vec2>>& out);

}  // namespace archstruct
