// Plain tests, no framework: CHECK prints what failed, and the program returns how many did.
#include "core/drawing.h"
#include "core/history.h"
#include "core/ifc.h"
#include "core/starter_model.h"
#include "core/step_file.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <set>

using namespace archstruct;
static int failures = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; std::printf("FAILED %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)
static bool near(double a, double b, double tolerance = 0.5) { return std::abs(a - b) <= tolerance; }

static const Region& runOf(const WallPlan& p, Id wall, int layer) {
  static const Region none;
  for (const LayerRun& r : p.runs)
    if (r.wall == wall && r.layer == layer) return r.region;
  return none;
}
static Id addWall(Model& m, const char* buildup, Vec2 a, Vec2 b) {
  m.walls.push_back({m.newId(), buildupNamed(m, buildup), m.levels[0].id, a, b, 0, 2700, false});
  return m.lastId;
}
static Region together(const Region& a, const Region& b) { return unite(a, b); }

// No two layers may claim the same place, whatever the join.
static double overlapIn(const WallPlan& p) {
  double sum = 0;
  Region all;
  for (const LayerRun& r : p.runs) sum += areaOf(r.region), all.insert(all.end(), r.region.begin(), r.region.end());
  return sum - areaOf(unite(all));
}

static void cornerOfTheSameWall() {
  Model m = emptyProject();
  const Id a = addWall(m, "Cavity wall, block", {0, 0}, {0, 4000}), b = addWall(m, "Cavity wall, block", {0, 4000}, {5000, 4000});
  const WallPlan p = joinWalls(m);
  CHECK(p.joins.size() == 1 && p.joins[0].kind == JoinKind::Corner);
  for (int layer = 0; layer < 6; ++layer) {
    const Region turned = together(runOf(p, a, layer), runOf(p, b, layer));
    CHECK(turned.size() == 1);        // each layer turns the corner in one piece
    CHECK(turned.empty() || turned[0].size() == 6);   // and is a plain L
  }
  CHECK(near(overlapIn(p), 0));
  CHECK(contains(runOf(p, a, 1), {-0 + 50, 3950}) || contains(runOf(p, b, 1), {50, 3950}));   // block in the outer corner
}

static void cornersAtEveryAngleAndDirection() {
  for (const char* second : {"Cavity wall, block", "Timber frame, block outer leaf", "Stud partition"})
    for (double degrees : {30.0, 60.0, 90.0, 135.0, 160.0, -45.0, -90.0, -120.0})
      for (int reversed = 0; reversed < 4; ++reversed) {
        Model m = emptyProject();
        const double t = degrees * 3.14159265358979 / 180;
        const Vec2 far = Vec2{std::cos(t), std::sin(t)} * 6000;
        Id a = reversed & 1 ? addWall(m, "Cavity wall, block", {0, 0}, {-6000, 0}) : addWall(m, "Cavity wall, block", {-6000, 0}, {0, 0});
        Id b = reversed & 2 ? addWall(m, second, far, {0, 0}) : addWall(m, second, {0, 0}, far);
        const WallPlan p = joinWalls(m);
        CHECK(p.joins.size() == 1 && p.joins[0].kind == JoinKind::Corner);
        CHECK(near(overlapIn(p), 0, 5));
        // The walls leave no gap between them: together they are one piece without holes.
        Region all;
        for (const LayerRun& r : p.runs) all.insert(all.end(), r.region.begin(), r.region.end());
        CHECK(unite(all).size() == 1);
        (void)a, (void)b;
      }
}

static void cavityMeetsTimberFrame() {
  Model m = emptyProject();
  const Id a = addWall(m, "Cavity wall, block", {0, 0}, {0, 4000}), b = addWall(m, "Timber frame, block outer leaf", {0, 4000}, {5000, 4000});
  const WallPlan p = joinWalls(m);
  CHECK(together(runOf(p, a, 0), runOf(p, b, 0)).size() == 1);   // render to render
  CHECK(together(runOf(p, a, 1), runOf(p, b, 1)).size() == 1);   // outer leaf to outer leaf
  CHECK(together(runOf(p, a, 4), runOf(p, b, 5)).size() == 1);   // inner leaf to stud
}

static void blockPartitionReachesTheBlock() {
  Model m = emptyProject();
  const Id outer = addWall(m, "Cavity wall, block", {0, 0}, {0, 6000}), partition = addWall(m, "Block partition", {350, 3000}, {4000, 3000});
  const WallPlan p = joinWalls(m);
  CHECK(p.joins.size() == 1 && p.joins[0].kind == JoinKind::Tee);
  CHECK(together(runOf(p, outer, 4), runOf(p, partition, 1)).size() == 1);   // block touches block
  CHECK(runOf(p, outer, 5).size() == 2);                                     // the plaster is interrupted
  CHECK(together(runOf(p, outer, 5), runOf(p, partition, 0)).size() == 2);   // and returns along each side
  CHECK(near(areaOf(runOf(p, outer, 4)), 100 * 6000.0, 1));                  // the inner leaf itself is untouched
  CHECK(near(overlapIn(p), 0));
}

static void threeWallsAreReported() {
  Model m = emptyProject();
  addWall(m, "Stud partition", {0, 0}, {3000, 0}), addWall(m, "Stud partition", {0, 0}, {-3000, 0}), addWall(m, "Stud partition", {0, 0}, {0, 3000});
  const WallPlan p = joinWalls(m);
  CHECK(p.joins.size() == 1 && p.joins[0].kind == JoinKind::Unresolved);
}

static void openingsMakeHoles() {
  Model m = emptyProject();
  const Id w = addWall(m, "Block partition", {0, 0}, {4000, 0});
  const auto volume = [&] {
    double v = 0;
    for (const Solid& s : buildSolids(m).solids)
      if (s.element == w) v += areaOf(s.region) * (s.top - s.bottom);
    return v;
  };
  const double whole = volume();
  CHECK(near(whole, 4000.0 * 130 * 2700, 1e3));
  m.openings.push_back({m.newId(), w, OpeningKind::Window, 2000, 1200, 900, 2100});
  CHECK(near(whole - volume(), 1200.0 * 130 * 1200, 1e3));
}

static void sectionShowsTrueThicknesses() {
  Model m = emptyProject();
  addWall(m, "Cavity wall, block", {0, 0}, {0, 6000});
  const Building b = buildSolids(m);
  const Drawing d = drawSection({m, b}, {{-1000, 3000}, {1, 0}});
  double area = 0;
  for (const DrawnArea& a : d.areas) area += areaOf(a.region);
  CHECK(near(area, (19 + 100 + 110 + 100 + 15) * 2700.0, 1));   // everything but the cavity
}

static void viewRange() {
  Model m = emptyProject();
  ViewRange r = m.plans[0].range;
  CHECK(zoneOf(m, r, 0, 2700) == Zone::Cut);
  CHECK(zoneOf(m, r, 2200, 2700) == Zone::Overhead);
  CHECK(zoneOf(m, r, 2850, 3100) == Zone::Hidden);
  CHECK(zoneOf(m, r, 0, 900) == Zone::Below);
  CHECK(zoneOf(m, r, -400, -100) == Zone::Beyond);
  CHECK(zoneOf(m, r, -900, -600) == Zone::Hidden);
  // Dragging one line past another takes it along.
  moveLine(m, r, RangeLine::Cut, 2500);
  CHECK(heightOf(m, r, RangeLine::Top) == 2500 && heightOf(m, r, RangeLine::Bottom) == -50);
  moveLine(m, r, RangeLine::Top, -800);
  for (int i = 0; i < kRangeLines; ++i) CHECK(heightOf(m, r, static_cast<RangeLine>(i)) == -800);
  // Doing what the explanation offers always makes the element show.
  for (const auto& [bottom, top] : {std::pair{2850.0, 3100.0}, std::pair{2300.0, 2400.0}, std::pair{-900.0, -600.0}}) {
    ViewRange fixed = m.plans[0].range;
    const Explanation e = explain(m, fixed, bottom, top);
    CHECK(e.zone == Zone::Hidden && e.fixable);
    moveLine(m, fixed, e.line, e.height);
    CHECK(zoneOf(m, fixed, bottom, top) != Zone::Hidden);
  }
  // A line tied to a level moves with it.
  const double before = heightOf(m, m.plans[1].range, RangeLine::Cut);
  m.levels[1].height += 150;
  CHECK(heightOf(m, m.plans[1].range, RangeLine::Cut) == before + 150);
}

static void viewPresets() {
  Model m = demoHouse();
  CHECK(m.presets.size() >= 5);
  for (int storey : {2850, 300})   // an ordinary storey, and one lower than the presets were made for
    for (const RangePreset& p : m.presets) {
      m.levels[1].height = storey;
      for (const Level& l : m.levels) {
        const ViewRange r = rangeFrom(m, p, l.id);
        for (int i = 1; i < kRangeLines; ++i) CHECK(heightOf(m, r, static_cast<RangeLine>(i - 1)) >= heightOf(m, r, static_cast<RangeLine>(i)));
        CHECK(sameHeights(m, rangeFrom(m, presetFrom(m, r, l.id), l.id), r));   // saving it and using it again changes nothing
      }
    }
  // "Down to the floor below" on the first floor follows the ground floor.
  const Id first = m.levels[1].id;
  const auto below = std::find_if(m.presets.begin(), m.presets.end(), [](const RangePreset& p) { return p.name == "Down to the floor below"; });
  CHECK(below != m.presets.end() && rangeFrom(m, *below, first).at(RangeLine::Depth).level == m.levels[0].id);
}

// Cutting exactly at a sill, a head or a floor must still cut the walls that pass through it.
static void cutOnAnEdgeStillCuts() {
  const Model m = demoHouse();
  const Building b = buildSolids(m);
  for (double cut : {300.0, 900.0, 1050.0, 2100.0, 2850.0, 1200.0}) {
    ViewRange r = m.plans[0].range;
    moveLine(m, r, RangeLine::Cut, cut);
    double area = 0;
    for (const DrawnArea& a : drawPlan({m, b}, r).areas)
      if (a.hatchMaterial != kNone) area += areaOf(a.region);
    CHECK(area > 5e6);
  }
}

static void levelsOfDetail() {
  const Model m = demoHouse();
  const Building b = buildSolids(m);
  const Masses masses = massesOf(m);
  const Shapes shapes{m, b, &masses};
  const Line plane{{-1200, 3000}, {1, 0}};
  for (const bool plan : {true, false}) {
    const auto draw = [&](Detail d) { return plan ? drawPlan(shapes, m.plans[0].range, d) : drawSection(shapes, plane, d); };
    const auto count = [](const Drawing& d, auto wanted) { return std::count_if(d.areas.begin(), d.areas.end(), wanted); };
    const auto cut = [](const DrawnArea& a) { return a.hatchMaterial != kNone; };
    const auto lined = [](const DrawnArea& a) { return a.hatchMaterial != kNone && a.outline.weight > 0; };
    const Drawing fine = draw(Detail::Fine), medium = draw(Detail::Medium), coarse = draw(Detail::Coarse);
    CHECK(count(fine, [&](const DrawnArea& a) { return a.flat; }) == 0);
    CHECK(count(medium, cut) == count(fine, cut) && count(medium, lined) == 2);   // the same colours; only the window parts have lines
    CHECK(count(medium, [&](const DrawnArea& a) { return cut(a) && !a.flat; }) == 0);
    CHECK(count(coarse, cut) == (plan ? 5 : 7));   // one per buildup in sight, and glass and frame
  }
  // As a mass, a wall is as thick as its buildup, cavity and all, and a partition stops at its face.
  const Wall& outer = m.walls[0];
  double area = 0;
  for (const Solid& s : masses.building.solids)
    if (s.element == outer.id && s.bottom == 0) area += areaOf(s.region);
  const double thickness = find(m.buildups, outer.buildup)->thickness();
  CHECK(near(area, 6500 * thickness, thickness * thickness * 1.1));
}

static void hatchStaysInside() {
  const Region ring = subtract(polygon({{0, 0}, {1000, 0}, {1000, 1000}, {0, 1000}}), polygon({{300, 300}, {700, 300}, {700, 700}, {300, 700}}));
  for (Hatch h : {Hatch::Diagonal, Hatch::Crossed, Hatch::Speckle, Hatch::Grain}) {
    std::vector<std::pair<Vec2, Vec2>> lines;
    for (const HatchFamily& f : familiesOf(h)) addHatchLines(ring, f, 20, lines);
    CHECK(!lines.empty());
    for (const auto& [a, b] : lines) CHECK(contains(ring, (a + b) * 0.5));
  }
}

static void trianglesFillTheRegion() {
  for (const Solid& s : buildSolids(demoHouse()).solids) {
    const std::vector<Vec2> t = trianglesOf(s.region);
    double area = 0;
    for (size_t i = 0; i + 2 < t.size(); i += 3) area += std::abs(cross(t[i + 1] - t[i], t[i + 2] - t[i])) / 2;
    CHECK(near(area, areaOf(s.region), areaOf(s.region) * 2e-3 + 2));
  }
}

static void undoAndDrag() {
  History h(demoHouse());
  const size_t walls = h.model().walls.size();
  const Id victim = h.model().walls[1].id;
  h.edit("Delete wall", [&](Model& m) { removeElement(m, victim); });
  CHECK(h.model().walls.size() == walls - 1);
  for (const Opening& o : h.model().openings) CHECK(o.wall != victim);
  h.undo();
  CHECK(h.model().walls.size() == walls && h.canRedo());
  h.redo();
  CHECK(h.model().walls.size() == walls - 1);
  h.beginDrag("Move level");
  for (int i = 1; i <= 5; ++i) h.preview([&](Model& m) { m.levels[1].height += i * 10; });
  h.finishDrag();
  CHECK(h.model().levels[1].height == 2900);
  h.undo();
  CHECK(h.model().levels[1].height == 2850 && h.undoName() == "Delete wall");
}

// Every number, name and link in the model, with ids replaced by GlobalIds or names: equal texts mean equal models.
static std::string describe(const Model& m) {
  std::string s = m.name;
  const auto n = [&](double v) { s += " " + step::real(std::round(v * 1e5) / 1e5); };
  const auto name = [&](auto& list, Id id) { const auto* x = find(list, id); s += x ? " " + x->name : " -"; };
  for (const Material& x : m.materials) s += "\nmaterial " + x.name + " " + std::to_string(static_cast<int>(x.cutHatch)) + (x.air ? " air" : ""), n(x.cutWeight), n(x.colour.r), n(x.colour.g), n(x.colour.b);
  for (const Buildup& b : m.buildups) {
    s += "\nbuildup " + b.name + " " + std::to_string(static_cast<int>(b.kind)), n(b.settingOut), n(b.colour.r), n(b.colour.g), n(b.colour.b);
    for (const Layer& l : b.layers) {
      s += "\n  " + std::string(nameOf(l.function)), name(m.materials, l.material), n(l.thickness), n(l.priority);
      if (l.framing) name(m.materials, l.framing->material), n(l.framing->width), n(l.framing->spacing);
    }
  }
  for (const Level& l : m.levels) s += "\nlevel " + l.name, n(l.height);
  for (const Wall& w : m.walls) s += "\nwall", name(m.buildups, w.buildup), name(m.levels, w.level), n(w.start.x), n(w.start.y), n(w.end.x), n(w.end.y), n(w.baseOffset), n(w.height), n(w.flipped);
  for (const Slab& x : m.slabs) {
    s += "\nslab", name(m.buildups, x.buildup), name(m.levels, x.level), n(x.offset);
    for (const Vec2& p : x.outline) n(p.x), n(p.y);
  }
  for (const Opening& o : m.openings) {
    size_t wall = 0;
    while (m.walls[wall].id != o.wall) ++wall;
    s += "\nopening", n(static_cast<double>(wall)), n(static_cast<int>(o.kind)), n(o.centre), n(o.width), n(o.sill), n(o.head);
  }
  for (const PlanView& p : m.plans) {
    s += "\nplan " + p.name, name(m.levels, p.level), n(p.scale), s += nameOf(p.detail);
    for (const RangeHeight& h : p.range.lines) name(m.levels, h.level), n(h.offset);
  }
  for (const RangePreset& p : m.presets) {
    s += "\npreset " + p.name;
    for (const PresetHeight& h : p.lines) n(static_cast<int>(h.from)), n(h.offset);
  }
  for (const SectionView& x : m.sections) s += "\nsection " + x.name, n(x.start.x), n(x.start.y), n(x.end.x), n(x.end.y), n(x.scale), s += nameOf(x.detail);
  return s;
}
static std::set<std::string> guidsOf(const Model& m) {
  std::set<std::string> g{m.guid};
  const auto add = [&](const auto& list) { for (const auto& x : list) g.insert(x.guid); };
  add(m.levels), add(m.buildups), add(m.walls), add(m.openings), add(m.slabs), add(m.plans), add(m.sections);
  return g;
}

// The demo house with the awkward things added: an angled flipped wall off the ground, and names that need coding.
static Model awkwardHouse() {
  Model m = demoHouse();
  m.name = "Teach Uí Bhriain \\ 'An Bóthar' \xF0\x9F\x8F\xA0";
  m.presets.erase(m.presets.begin() + 1), m.presets.back().name = "Dhíon";
  m.plans[0].detail = Detail::Coarse, m.sections[0].detail = Detail::Medium, m.buildups[2].colour = {12, 200, 99};
  m.walls.push_back({m.newId(), buildupNamed(m, "Timber frame, block outer leaf"), m.levels[0].id, {12000, 1000}, {15333.3, 4217.7}, 150, 2412.5, true});
  const Id wall = m.lastId;
  m.openings.push_back({m.newId(), wall, OpeningKind::Window, 2100, 912.5, 800, 1900});
  return m;
}

static void ifcComesBackTheSame() {
  for (const Model& m : {demoHouse(), emptyProject(), awkwardHouse()}) {
    const ReadResult r = readIfc(writeIfc(m, "test.ifc"));
    CHECK(r.error.empty());
    if (!r.error.empty()) { std::printf("  %s\n", r.error.c_str()); continue; }
    CHECK(r.leftOut.empty());
    CHECK(describe(r.model) == describe(m));
    // GlobalIds are all different, and stay the same through a second save.
    const std::set<std::string> ids = guidsOf(r.model);
    CHECK(ids.size() == 1 + m.levels.size() + m.buildups.size() + m.walls.size() + m.openings.size() + m.slabs.size() + m.plans.size() + m.sections.size());
    CHECK(guidsOf(readIfc(writeIfc(r.model, "test.ifc")).model) == ids);
    // Something new in an opened file gets an id of its own.
    Model more = r.model;
    more.levels.push_back({more.newId(), "Attic", 9000});
    CHECK(guidsOf(readIfc(writeIfc(more, "test.ifc")).model).size() == ids.size() + 1);
  }
}

// Files saved before views had a detail and buildups a colour (build 003) open with the usual ones.
static void olderFilesStillOpen() {
  Model m = demoHouse();
  m.plans[0].detail = Detail::Coarse;
  std::string text = writeIfc(m, "old.ifc");
  for (const char* gone : {"'Detail'", "'Red'", "'ArchStruct_ViewPreset"})
    for (size_t at = 0; (at = text.find(gone, at)) != std::string::npos;) text.replace(at, std::strlen(gone), std::string(gone).back() == '\'' ? "'x'" : "'x");
  const ReadResult r = readIfc(text);
  CHECK(r.error.empty() && r.model.plans.size() == 2);
  CHECK(r.model.presets.size() == standardPresets().size());
  for (const PlanView& p : r.model.plans) CHECK(p.detail == Detail::Fine);
}

static void badFilesAreRefused() {
  const std::string good = writeIfc(demoHouse(), "test.ifc");
  CHECK(!readIfc("").error.empty());
  CHECK(!readIfc("hello").error.empty());
  CHECK(readIfc("ISO-10303-21;HEADER;ENDSEC;DATA;#1=IFCPROJECT('x',$,'P',$,$,$,$,$,$);ENDSEC;").error.find("not made by") != std::string::npos);
  for (size_t length = 0; length < good.size() - 40; length += 997) CHECK(!readIfc(good.substr(0, length)).error.empty());   // cut short
  for (size_t i = 300; i < good.size(); i += 611) {   // damaged: any answer will do, except a crash
    std::string bad = good;
    bad[i] = "#$(,'0"[i % 6];
    (void)readIfc(bad);
  }
}

static void demoHouseIsSound() {
  const Model m = demoHouse();
  const Building b = buildSolids(m);
  int corners = 0, tees = 0;
  for (const Join& j : b.joins) {
    CHECK(j.kind != JoinKind::Unresolved);
    ++(j.kind == JoinKind::Corner ? corners : tees);
  }
  CHECK(corners == 8);
  CHECK(tees == 10);   // six on the ground floor, four on the first
}

int main(int count, char** arguments) {
  if (count == 3 && !std::strcmp(arguments[1], "--write")) {   // sample files for tests/check_ifc.py
    std::ofstream(std::string(arguments[2]) + "/demo.ifc", std::ios::binary) << writeIfc(demoHouse(), "demo.ifc");
    std::ofstream(std::string(arguments[2]) + "/awkward.ifc", std::ios::binary) << writeIfc(awkwardHouse(), "awkward.ifc");
    return 0;
  }
  cornerOfTheSameWall();
  cornersAtEveryAngleAndDirection();
  cavityMeetsTimberFrame();
  blockPartitionReachesTheBlock();
  threeWallsAreReported();
  openingsMakeHoles();
  sectionShowsTrueThicknesses();
  viewRange();
  viewPresets();
  cutOnAnEdgeStillCuts();
  levelsOfDetail();
  hatchStaysInside();
  trianglesFillTheRegion();
  undoAndDrag();
  ifcComesBackTheSame();
  olderFilesStillOpen();
  badFilesAreRefused();
  demoHouseIsSound();
  if (failures) std::printf("%d of %d checks failed\n", failures, checks);
  else std::printf("all tests passed (%d checks)\n", checks);
  return failures ? 1 : 0;
}
