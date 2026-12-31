#include "core/starter_model.h"

namespace archstruct {

Id buildupNamed(const Model& m, const std::string& name) {
  for (const Buildup& b : m.buildups)
    if (b.name == name) return b.id;
  return kNone;
}

Model emptyProject() {
  Model m;
  m.session = newSession();
  const auto material = [&](const char* name, Hatch hatch, Colour colour, double weight) {
    m.materials.push_back({m.newId(), name, hatch, colour, weight, false});
    return m.lastId;
  };
  const Id block = material("Block", Hatch::Diagonal, {186, 186, 180}, 0.5);
  const Id concrete = material("Concrete", Hatch::Speckle, {200, 198, 190}, 0.5);
  const Id insulation = material("Insulation", Hatch::Crossed, {240, 214, 130}, 0.18);
  const Id render = material("Render", Hatch::None, {226, 220, 206}, 0.25);
  const Id plaster = material("Plaster", Hatch::None, {238, 236, 230}, 0.25);
  const Id board = material("Plasterboard", Hatch::None, {232, 232, 228}, 0.25);
  const Id sheathing = material("OSB", Hatch::Grain, {204, 168, 112}, 0.25);
  const Id timber = material("Timber", Hatch::Grain, {206, 164, 104}, 0.35);
  const Id membrane = material("Membrane", Hatch::Solid, {50, 60, 70}, 0.25);
  const Id screed = material("Screed", Hatch::Speckle, {214, 210, 200}, 0.25);
  const Id hardcore = material("Hardcore", Hatch::Crossed, {170, 160, 146}, 0.18);
  const Id air = material("Air", Hatch::None, {255, 255, 255}, 0);
  m.materials.back().air = true;
  material("Glass", Hatch::None, {150, 196, 214}, 0.18);

  using F = Function;
  const auto layer = [](F f, Id mat, double thickness) { return Layer{f, mat, thickness, usualPriority(f), {}}; };
  const auto framed = [&](F f, Id infill, double thickness, double spacing) {
    Layer l = layer(f, infill, thickness);
    l.priority = 80;   // a block wall outranks a stud wall
    l.framing = Framing{timber, 44, spacing};
    return l;
  };
  const auto buildup = [&](BuildupKind kind, const char* name, double settingOut, std::vector<Layer> layers) {
    m.buildups.push_back({m.newId(), kind, name, std::move(layers), settingOut});
  };
  buildup(BuildupKind::Wall, "Cavity wall, block", 19,
          {layer(F::Finish, render, 19), layer(F::Structure, block, 100), layer(F::Cavity, air, 40), layer(F::Insulation, insulation, 110),
           layer(F::Structure, block, 100), layer(F::Finish, plaster, 15)});
  buildup(BuildupKind::Wall, "Timber frame, block outer leaf", 19,
          {layer(F::Finish, render, 19), layer(F::Structure, block, 100), layer(F::Cavity, air, 50), layer(F::Membrane, membrane, 2),
           layer(F::Board, sheathing, 9), framed(F::Structure, insulation, 140, 400), layer(F::Membrane, membrane, 2),
           layer(F::Cavity, air, 38), layer(F::Finish, board, 12.5)});
  buildup(BuildupKind::Wall, "Block partition", 65, {layer(F::Finish, plaster, 15), layer(F::Structure, block, 100), layer(F::Finish, plaster, 15)});
  buildup(BuildupKind::Wall, "Stud partition", 60, {layer(F::Finish, board, 12.5), framed(F::Structure, insulation, 95, 400), layer(F::Finish, board, 12.5)});
  buildup(BuildupKind::Floor, "Ground floor slab", 0,
          {layer(F::Finish, screed, 75), layer(F::Insulation, insulation, 150), layer(F::Membrane, membrane, 2), layer(F::Structure, concrete, 150),
           layer(F::Structure, hardcore, 225)});
  buildup(BuildupKind::Floor, "Timber joist floor", 0,
          {layer(F::Board, sheathing, 22), framed(F::Structure, air, 225, 400), layer(F::Finish, board, 12.5)});
  buildup(BuildupKind::Roof, "Flat roof, warm deck", 170,
          {layer(F::Membrane, membrane, 2), layer(F::Insulation, insulation, 150), layer(F::Board, sheathing, 18), framed(F::Structure, air, 200, 400)});

  // Colours for coarse views, in the order of the buildups above.
  constexpr Colour colours[] = {{150, 160, 168}, {196, 158, 104}, {178, 178, 170}, {222, 200, 150}, {168, 166, 156}, {206, 180, 134}, {124, 142, 128}};
  for (size_t i = 0; i < m.buildups.size(); ++i) m.buildups[i].colour = colours[i];

  m.levels = {{m.newId(), "Ground floor", 0}, {m.newId(), "First floor", 2850}, {m.newId(), "Roof", 5700}};
  for (int i = 0; i < 2; ++i) {
    PlanView p{m.newId(), m.levels[i].name + " plan", m.levels[i].id, 50, {}};
    p.range.at(RangeLine::Top) = {m.levels[i].id, 2300};
    p.range.at(RangeLine::Cut) = {m.levels[i].id, 1200};
    p.range.at(RangeLine::Bottom) = {m.levels[i].id, -50};
    p.range.at(RangeLine::Depth) = {m.levels[i].id, -500};
    m.plans.push_back(p);
  }
  m.sections.push_back({m.newId(), "Section A", {-1200, 3000}, {10200, 3000}, 50});
  return m;
}

Model demoHouse() {
  Model m = emptyProject();
  const Id outer = buildupNamed(m, "Cavity wall, block"), blockwork = buildupNamed(m, "Block partition"), stud = buildupNamed(m, "Stud partition");
  const Id ground = m.levels[0].id, first = m.levels[1].id, roof = m.levels[2].id;
  const auto wall = [&](Id buildup, Id level, Vec2 a, Vec2 b, double height) {
    m.walls.push_back({m.newId(), buildup, level, a, b, 0, height, false});
    return m.lastId;
  };
  const auto opening = [&](Id onWall, OpeningKind kind, double centre, double width, double sill, double head) {
    m.openings.push_back({m.newId(), onWall, kind, centre, width, sill, head});
  };
  using K = OpeningKind;
  // Clockwise, so the outside is on the left.
  const Vec2 corners[] = {{0, 0}, {0, 6500}, {9000, 6500}, {9000, 0}};
  for (Id level : {ground, first}) {
    Id outside[4];
    for (int i = 0; i < 4; ++i) outside[i] = wall(outer, level, corners[i], corners[(i + 1) % 4], 2850);
    opening(outside[0], K::Window, 4600, 1500, 900, 2100);
    opening(outside[1], K::Window, 2200, 1800, 900, 2100);
    opening(outside[1], K::Window, 6900, 1200, 1050, 2100);
    opening(outside[2], K::Window, 3500, 1200, 900, 2100);
    if (level == ground) opening(outside[3], K::Door, 4500, 1000, 0, 2100);
    opening(outside[3], K::Window, 1900, 1800, level == ground ? 300 : 900, 2100);
    opening(outside[3], K::Window, 7000, 1500, 900, 2100);
  }
  const double inner = 350, height = 2600;   // partitions run from the inside of the outer leaf
  const Id spine = wall(blockwork, ground, {inner, 3700}, {9000 - inner, 3700}, height);
  opening(spine, K::Door, 1300, 900, 0, 2100);
  opening(spine, K::Door, 7000, 900, 0, 2100);
  const Id hall = wall(stud, ground, {5600, inner}, {5600, 3700}, height);
  opening(hall, K::Door, 1300, 850, 0, 2100);
  wall(stud, ground, {4300, 3700}, {4300, 6500 - inner}, height);
  const Id landing = wall(stud, first, {inner, 3700}, {9000 - inner, 3700}, height);
  opening(landing, K::Door, 3000, 850, 0, 2100);
  wall(stud, first, {4300, 3700}, {4300, 6500 - inner}, height);

  const double in = 365;   // the inside face of the outer walls
  const std::vector<Vec2> room{{in, in}, {9000 - in, in}, {9000 - in, 6500 - in}, {in, 6500 - in}};
  m.slabs.push_back({m.newId(), buildupNamed(m, "Ground floor slab"), ground, room, 0});
  m.slabs.push_back({m.newId(), buildupNamed(m, "Timber joist floor"), first, room, 0});
  m.slabs.push_back({m.newId(), buildupNamed(m, "Flat roof, warm deck"), roof, {{-300, -300}, {9300, -300}, {9300, 6800}, {-300, 6800}}, 200});
  return m;
}

}  // namespace archstruct
