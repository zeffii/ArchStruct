// Plain tests, no framework: CHECK prints what failed, and the program returns how many did.
#include "core/drawing.h"
#include "core/history.h"
#include "core/starter_model.h"
#include <cstdio>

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
  const Drawing d = drawSection(m, buildSolids(m), {{-1000, 3000}, {1, 0}});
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

// Cutting exactly at a sill, a head or a floor must still cut the walls that pass through it.
static void cutOnAnEdgeStillCuts() {
  const Model m = demoHouse();
  const Building b = buildSolids(m);
  for (double cut : {300.0, 900.0, 1050.0, 2100.0, 2850.0, 1200.0}) {
    ViewRange r = m.plans[0].range;
    moveLine(m, r, RangeLine::Cut, cut);
    double area = 0;
    for (const DrawnArea& a : drawPlan(m, b, r).areas)
      if (a.hatchMaterial != kNone) area += areaOf(a.region);
    CHECK(area > 5e6);
  }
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

int main() {
  cornerOfTheSameWall();
  cornersAtEveryAngleAndDirection();
  cavityMeetsTimberFrame();
  blockPartitionReachesTheBlock();
  threeWallsAreReported();
  openingsMakeHoles();
  sectionShowsTrueThicknesses();
  viewRange();
  cutOnAnEdgeStillCuts();
  hatchStaysInside();
  trianglesFillTheRegion();
  undoAndDrag();
  demoHouseIsSound();
  if (failures) std::printf("%d of %d checks failed\n", failures, checks);
  else std::printf("all tests passed (%d checks)\n", checks);
  return failures ? 1 : 0;
}
