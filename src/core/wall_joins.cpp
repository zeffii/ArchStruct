#include "core/wall_joins.h"
#include <algorithm>
#include <limits>

namespace archstruct {
namespace {

constexpr double kSamePoint = 1.0;   // ends this close (mm) meet

struct Band { double lo = 0, hi = 0; };   // offsets to the left of the setting-out line

struct WallGeometry {
  const Wall* wall = nullptr;
  const Buildup* buildup = nullptr;
  Vec2 direction, left;
  std::vector<Band> bands;   // one per layer
  double lo = 0, hi = 0;     // the two faces
  Line lineAt(double offset) const { return {wall->start + left * offset, direction}; }
  Vec2 endPoint(bool atStart) const { return atStart ? wall->start : wall->end; }
};

WallGeometry geometryOf(const Model& m, const Wall& w) {
  WallGeometry g;
  g.wall = &w;
  g.buildup = find(m.buildups, w.buildup);
  g.direction = normalised(w.end - w.start);
  g.left = leftOf(g.direction);
  double depth = 0;
  for (const Layer& layer : g.buildup->layers) {
    double outer = g.buildup->settingOut - depth, inner = outer - layer.thickness;
    if (w.flipped) outer = -outer, inner = -inner;
    g.bands.push_back({std::min(outer, inner), std::max(outer, inner)});
    depth += layer.thickness;
  }
  g.lo = g.hi = 0;
  if (!g.bands.empty()) {
    g.lo = std::min(g.bands.front().lo, g.bands.back().lo);
    g.hi = std::max(g.bands.front().hi, g.bands.back().hi);
  }
  return g;
}

Region cellOf(const WallGeometry& a, const Band& bandA, const WallGeometry& b, const Band& bandB) {
  return polygon({meet(a.lineAt(bandA.lo), b.lineAt(bandB.lo)), meet(a.lineAt(bandA.hi), b.lineAt(bandB.lo)),
                  meet(a.lineAt(bandA.hi), b.lineAt(bandB.hi)), meet(a.lineAt(bandA.lo), b.lineAt(bandB.hi))});
}

// Layer numbers listed from the outside of a corner to its inside.
std::vector<int> outsideIn(const WallGeometry& g, bool outsideIsLeft) {
  std::vector<int> order(g.bands.size());
  for (size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
  std::sort(order.begin(), order.end(), [&](int x, int y) {
    return outsideIsLeft ? g.bands[x].lo > g.bands[y].lo : g.bands[x].lo < g.bands[y].lo;
  });
  return order;
}

int likeness(const Layer& a, const Layer& b) {
  if (a.function != b.function) return 0;
  return (a.function == Function::Structure ? 8 : 2) + (a.material == b.material ? 1 : 0);
}

// Pairs up layers in order, giving the most weight to structure. partner[i] is B's position for A's position i, or -1.
std::vector<int> pairLayers(const std::vector<const Layer*>& a, const std::vector<const Layer*>& b) {
  const size_t rows = a.size(), cols = b.size();
  std::vector<std::vector<int>> best(rows + 1, std::vector<int>(cols + 1, 0));
  for (size_t i = rows; i-- > 0;)
    for (size_t j = cols; j-- > 0;) {
      const int like = likeness(*a[i], *b[j]);
      best[i][j] = std::max({best[i + 1][j], best[i][j + 1], like ? like + best[i + 1][j + 1] : 0});
    }
  std::vector<int> partner(rows, -1);
  for (size_t i = 0, j = 0; i < rows && j < cols;) {
    const int like = likeness(*a[i], *b[j]);
    if (like && best[i][j] == like + best[i + 1][j + 1]) partner[i++] = static_cast<int>(j++);
    else if (best[i][j] == best[i + 1][j]) ++i;
    else ++j;
  }
  return partner;
}

// The first position on the other wall that this layer may cover: its partner, or just past the previous pair.
std::vector<int> reaches(const std::vector<int>& partner) {
  std::vector<int> from(partner.size());
  int afterLastPair = 0;
  for (size_t i = 0; i < partner.size(); ++i) {
    from[i] = partner[i] >= 0 ? partner[i] : afterLastPair;
    if (partner[i] >= 0) afterLastPair = partner[i] + 1;
  }
  return from;
}

struct WallEnd { int wall; bool atStart; };

class Joiner {
 public:
  explicit Joiner(const Model& m) {
    for (const Wall& w : m.walls)
      if (find(m.buildups, w.buildup) && length(w.end - w.start) > kSamePoint) {
        walls_.push_back(geometryOf(m, w));
        levels_.push_back({wallBase(m, w), wallBase(m, w) + w.height});
      }
  }

  WallPlan run() {
    firstRun_.clear();
    for (size_t w = 0; w < walls_.size(); ++w) {
      const WallGeometry& g = walls_[w];
      stops_.push_back({{g.wall->start, g.left}, {g.wall->end, g.left}});   // square ends until a join says otherwise
      firstRun_.push_back(static_cast<int>(plan_.runs.size()));
      for (size_t i = 0; i < g.bands.size(); ++i) plan_.runs.push_back({g.wall->id, static_cast<int>(i), {}});
    }
    findJoins();
    // The bodies between the joins come first, then the cells, then what arriving walls cut out of the ones they meet.
    for (size_t w = 0; w < walls_.size(); ++w)
      for (size_t i = 0; i < walls_[w].bands.size(); ++i) addBody(static_cast<int>(w), static_cast<int>(i));
    for (const auto& [run, cell] : cells_) plan_.runs[run].region.push_back(cell.front());
    for (LayerRun& r : plan_.runs) r.region = unite(r.region);
    for (const auto& [run, cell] : cuts_) plan_.runs[run].region = subtract(plan_.runs[run].region, cell);
    return std::move(plan_);
  }

 private:
  struct Stops { Line start, end; };

  bool sameStorey(int a, int b) const { return levels_[a].first < levels_[b].second && levels_[b].first < levels_[a].second; }
  int runOf(int wall, int layer) const { return firstRun_[wall] + layer; }
  void stopAt(WallEnd e, const Line& line) { (e.atStart ? stops_[e.wall].start : stops_[e.wall].end) = line; }

  void addBody(int w, int layer) {
    const WallGeometry& g = walls_[w];
    const Line lo = g.lineAt(g.bands[layer].lo), hi = g.lineAt(g.bands[layer].hi);
    const Stops& s = stops_[w];
    const Vec2 a = meet(lo, s.start), b = meet(lo, s.end), c = meet(hi, s.end), d = meet(hi, s.start);
    if (dot(b - a, g.direction) <= 0 || dot(c - d, g.direction) <= 0) return;   // the joins at both ends use it all up
    plan_.runs[runOf(w, layer)].region = polygon({a, b, c, d});
  }

  void findJoins() {
    std::vector<WallEnd> ends;
    for (size_t w = 0; w < walls_.size(); ++w) ends.push_back({static_cast<int>(w), true}), ends.push_back({static_cast<int>(w), false});
    std::vector<bool> done(ends.size(), false);
    for (size_t i = 0; i < ends.size(); ++i) {
      if (done[i]) continue;
      const Vec2 at = walls_[ends[i].wall].endPoint(ends[i].atStart);
      std::vector<WallEnd> meeting{ends[i]};
      for (size_t j = i + 1; j < ends.size(); ++j)
        if (!done[j] && ends[j].wall != ends[i].wall && sameStorey(ends[i].wall, ends[j].wall) &&
            length(walls_[ends[j].wall].endPoint(ends[j].atStart) - at) <= kSamePoint) {
          meeting.push_back(ends[j]);
          done[j] = true;
        }
      if (meeting.size() == 1) tee(meeting[0], at);
      else if (meeting.size() == 2) corner(meeting[0], meeting[1], at);
      else record(JoinKind::Unresolved, at, meeting);
    }
  }

  void record(JoinKind kind, Vec2 at, const std::vector<WallEnd>& ends) {
    Join j{kind, at, {}};
    for (const WallEnd& e : ends) j.walls.push_back(walls_[e.wall].wall->id);
    plan_.joins.push_back(j);
  }

  void corner(WallEnd endA, WallEnd endB, Vec2 at) {
    const WallGeometry &a = walls_[endA.wall], &b = walls_[endB.wall];
    if (parallel(a.lineAt(0), b.lineAt(0))) return;   // in line: the square ends already meet
    // Walk in along A and out along B. Turning left means the outside of the corner is on the right.
    const Vec2 inward = endA.atStart ? a.direction * -1 : a.direction, outward = endB.atStart ? b.direction : b.direction * -1;
    const bool turnsLeft = cross(inward, outward) > 0;
    const bool outsideA = endA.atStart ? turnsLeft : !turnsLeft;    // is the outside on the left of the wall's own direction?
    const bool outsideB = endB.atStart ? !turnsLeft : turnsLeft;
    const std::vector<int> orderA = outsideIn(a, outsideA), orderB = outsideIn(b, outsideB);
    stopAt(endA, b.lineAt(outsideB ? b.lo : b.hi));   // each body stops at the other wall's inside face
    stopAt(endB, a.lineAt(outsideA ? a.lo : a.hi));

    std::vector<const Layer*> layersA, layersB;
    for (int i : orderA) layersA.push_back(&a.buildup->layers[i]);
    for (int j : orderB) layersB.push_back(&b.buildup->layers[j]);
    const std::vector<int> partnerA = pairLayers(layersA, layersB);
    std::vector<int> partnerB(layersB.size(), -1);
    for (size_t i = 0; i < partnerA.size(); ++i)
      if (partnerA[i] >= 0) partnerB[partnerA[i]] = static_cast<int>(i);
    const std::vector<int> reachA = reaches(partnerA), reachB = reaches(partnerB);
    for (size_t i = 0; i < orderA.size(); ++i)
      for (size_t j = 0; j < orderB.size(); ++j) {
        const bool wantsA = static_cast<int>(j) >= reachA[i], wantsB = static_cast<int>(i) >= reachB[j];
        const bool toA = wantsA && (!wantsB || layersA[i]->priority >= layersB[j]->priority);
        const Region cell = cellOf(a, a.bands[orderA[i]], b, b.bands[orderB[j]]);
        cells_.push_back({toA ? runOf(endA.wall, orderA[i]) : runOf(endB.wall, orderB[j]), cell});
      }
    record(JoinKind::Corner, at, {endA, endB});
  }

  // The end of a wall that lands on the side of another one.
  void tee(WallEnd arriving, Vec2 at) {
    const WallGeometry& b = walls_[arriving.wall];
    for (size_t w = 0; w < walls_.size(); ++w) {
      const WallGeometry& a = walls_[w];
      if (static_cast<int>(w) == arriving.wall || !sameStorey(static_cast<int>(w), arriving.wall) || parallel(a.lineAt(0), b.lineAt(0))) continue;
      const Vec2 local = at - a.wall->start;
      const double along = dot(local, a.direction), across = dot(local, a.left);
      if (along < 0 || along > length(a.wall->end - a.wall->start) || across < a.lo - kSamePoint || across > a.hi + kSamePoint) continue;
      // Which face does it arrive at? The one towards its other end.
      const bool fromLeft = dot(b.endPoint(!arriving.atStart) - at, a.left) > 0;
      stopAt(arriving, a.lineAt(fromLeft ? a.hi : a.lo));
      for (size_t j = 0; j < b.bands.size(); ++j)
        for (int i : outsideIn(a, fromLeft)) {
          const Layer& met = a.buildup->layers[i];
          if (met.function == Function::Structure || b.buildup->layers[j].priority <= met.priority) break;
          const Region cell = cellOf(a, a.bands[i], b, b.bands[j]);
          cells_.push_back({runOf(arriving.wall, static_cast<int>(j)), cell});
          cuts_.push_back({runOf(static_cast<int>(w), i), cell});
        }
      record(JoinKind::Tee, at, {arriving, {static_cast<int>(w), true}});
      return;
    }
  }

  std::vector<WallGeometry> walls_;
  std::vector<std::pair<double, double>> levels_;
  std::vector<Stops> stops_;
  std::vector<int> firstRun_;
  std::vector<std::pair<int, Region>> cells_, cuts_;
  WallPlan plan_;
};

}  // namespace

WallPlan joinWalls(const Model& m) { return Joiner(m).run(); }

Region wallStretch(const Model& m, const Wall& w, double from, double to) {
  if (!find(m.buildups, w.buildup)) return {};
  const WallGeometry g = geometryOf(m, w);
  constexpr double past = 1;   // a little past both faces, so nothing thin is left behind
  const Vec2 a = w.start + g.direction * from, b = w.start + g.direction * to;
  return polygon({a + g.left * (g.lo - past), b + g.left * (g.lo - past), b + g.left * (g.hi + past), a + g.left * (g.hi + past)});
}

}  // namespace archstruct
