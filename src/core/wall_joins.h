// Works out where every layer of every wall runs in plan, including at corners and T-joins.
//
// Where two walls overlap, their layers cross in a grid of small parallelograms ("cells"), and each cell goes to one
// layer of one wall:
//
//   Corner: layers with the same function are paired from the outside in. Each layer runs on until it reaches its
//           partner. A layer without a partner runs on until the next pair stops it.
//   T-join: the arriving wall's layers push through the other wall while their priority is higher, and always stop
//           at its first structural layer.
//
// See docs/JOINS.md. No UI here, so the rules can be tested alone.
#pragma once
#include "core/model.h"

namespace archstruct {

struct LayerRun { Id wall = kNone; int layer = 0; Region region; };   // region is seen from above

enum class JoinKind { Corner, Tee, Unresolved };
struct Join { JoinKind kind; Vec2 at; std::vector<Id> walls; };

struct WallPlan { std::vector<LayerRun> runs; std::vector<Join> joins; };

WallPlan joinWalls(const Model& m);

// The band a stretch of wall covers, face to face (openings are cut with this).
Region wallStretch(const Model& m, const Wall& w, double from, double to);

}  // namespace archstruct
