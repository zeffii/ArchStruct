// The building: materials, buildups, levels, walls, openings, slabs and views. Plain data that can be copied whole
// (undo relies on that). Heights and lengths are in millimetres. docs/IFC.md says how each thing is stored in the file.
#pragma once
#include "core/geometry.h"
#include "core/view_range.h"
#include <optional>
#include <string>
#include <vector>

namespace archstruct {

using Id = int;
constexpr Id kNone = 0;

struct Colour { unsigned char r = 0, g = 0, b = 0; };

enum class Hatch { None, Diagonal, Crossed, Speckle, Grain, Solid };
struct Material {
  Id id = kNone;
  std::string name;
  Hatch cutHatch = Hatch::None;
  Colour colour;              // the 3D view, and the tint behind a hatch
  double cutWeight = 0.25;    // outline where cut, in mm on paper
  bool air = false;           // a cavity, or the gap between joists: takes up room but isn't drawn or counted
};

// What a layer is for. Joins connect like with like, so this decides which layers turn a corner together.
enum class Function { Structure, Insulation, Cavity, Membrane, Board, Finish };
const char* nameOf(Function f);
int usualPriority(Function f);

// Members at a spacing with the layer's own material between them (studs, joists, rafters).
struct Framing {
  Id material = kNone;
  double width = 44, spacing = 400;
  bool operator==(const Framing&) const = default;
};
struct Layer {
  Function function = Function::Structure;
  Id material = kNone;
  double thickness = 100;
  int priority = 90;          // 0 to 100: at a join the higher one runs through
  std::optional<Framing> framing;
};

enum class BuildupKind { Wall, Floor, Roof };
// How much of a buildup a view shows. Coarse: one mass in the buildup's own colour. Medium: its layers as plain colours
// inside one outline. Fine: every layer with its lines and hatch.
enum class Detail { Coarse, Medium, Fine };
const char* nameOf(Detail d);

struct Buildup {
  Id id = kNone;
  BuildupKind kind = BuildupKind::Wall;
  std::string name;
  std::vector<Layer> layers;  // walls: outside to inside. Floors and roofs: top to bottom.
  double settingOut = 0;      // depth of the setting-out plane from the first face
  double thickness() const;
  std::string guid{};         // its IFC GlobalId once it has been in a file; empty before that
  Colour colour{176, 176, 170};   // of the whole thing, in coarse views
};

struct Level { Id id = kNone; std::string name; double height = 0; std::string guid{}; };

struct Wall {
  Id id = kNone, buildup = kNone, level = kNone;
  Vec2 start, end;            // the setting-out line. The outside is on its left unless flipped.
  double baseOffset = 0, height = 2700;
  bool flipped = false;
  std::string guid{};
};

enum class OpeningKind { Window, Door };
struct Opening {
  Id id = kNone, wall = kNone;
  OpeningKind kind = OpeningKind::Window;
  double centre = 0;          // along the wall from its start
  double width = 1200, sill = 900, head = 2100;   // sill and head are above the wall's base
  std::string guid{};
};

struct Slab {                 // floors and flat roofs
  Id id = kNone, buildup = kNone, level = kNone;
  std::vector<Vec2> outline;
  double offset = 0;          // of the setting-out plane from the level
  std::string guid{};
};

struct PlanView { Id id = kNone; std::string name; Id level = kNone; double scale = 50; ViewRange range; std::string guid{}; Detail detail = Detail::Fine; };
struct SectionView { Id id = kNone; std::string name; Vec2 start, end; double scale = 50; std::string guid{}; Detail detail = Detail::Fine; };

std::string newSession();     // random: see Model::session

struct Model {
  std::string name = "Untitled", guid;
  std::string session;        // new for every project started or opened. GlobalIds of new elements are made from it.
  std::vector<Material> materials;
  std::vector<Buildup> buildups;
  std::vector<Level> levels;
  std::vector<Wall> walls;
  std::vector<Opening> openings;
  std::vector<Slab> slabs;
  std::vector<PlanView> plans;
  std::vector<SectionView> sections;
  std::vector<RangePreset> presets;   // view depths to choose from, on any floor
  Id lastId = 0;
  Id newId() { return ++lastId; }
};

// Finds the item with this id, or nullptr. Works for every list in the model.
template <class List> auto find(List& list, Id id) -> decltype(&list[0]) {
  for (auto& item : list)
    if (item.id == id) return &item;
  return nullptr;
}

double heightOf(const Model& m, Id level);
double wallBase(const Model& m, const Wall& w);
Interval slabExtent(const Model& m, const Slab& s);   // underside and top

struct Extent { double bottom, top; };
std::optional<Extent> extentOf(const Model& m, Id element);   // of a wall, opening or slab
std::string labelOf(const Model& m, Id element);

void removeElement(Model& m, Id element);   // a wall takes its openings with it

}  // namespace archstruct
