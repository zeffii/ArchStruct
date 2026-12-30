// A zoomable, pannable drawing area inside an ImGui window, in millimetres with y up.
//   wheel: zoom at the pointer    middle or right drag: pan    F or double middle click: fit
#pragma once
#include "core/drawing.h"
#include "imgui.h"

namespace archstruct {

inline ImU32 toImU32(Colour c, int alpha = 255) { return IM_COL32(c.r, c.g, c.b, alpha); }

struct Canvas {
  Vec2 centre;                 // the model point in the middle
  double zoom = 0.08;          // pixels per mm
  ImVec2 origin{0, 0}, size{1, 1};
  bool fitted = false;         // false: fit to the drawing at the next chance
  bool moved = false;          // zoomed or panned by hand, so leave it be when the panel changes size

  ImVec2 toScreen(Vec2 p) const {
    return {static_cast<float>(origin.x + size.x / 2 + (p.x - centre.x) * zoom), static_cast<float>(origin.y + size.y / 2 - (p.y - centre.y) * zoom)};
  }
  Vec2 toModel(ImVec2 p) const { return {centre.x + (p.x - origin.x - size.x / 2) / zoom, centre.y - (p.y - origin.y - size.y / 2) / zoom}; }
  void fit(Vec2 low, Vec2 high, double margin = 40);

  // Reserves the area and handles zoom and pan. Returns true while the pointer is over it. Call end() when done drawing.
  bool begin(const char* id, ImVec2 wanted, ImU32 background);
  void end();
};

// A drawing with its triangles and hatch lines worked out once, ready to draw every frame.
struct PreparedArea { std::vector<Vec2> triangles; std::vector<std::pair<Vec2, Vec2>> hatch; ImU32 fill = 0; DrawnArea area; };
struct PreparedDrawing { std::vector<PreparedArea> areas; std::vector<DrawnPath> paths; double scale = 50; };

struct DrawOptions { double scale = 50; bool hatches = true; };
PreparedDrawing prepare(const Drawing& d, const Model& m, const DrawOptions& options);
void drawPrepared(ImDrawList* list, const Canvas& canvas, const PreparedDrawing& d, bool thinLines);
void drawRegionOutline(ImDrawList* list, const Canvas& canvas, const Region& r, ImU32 colour, float thickness);
bool boundsOf(const PreparedDrawing& d, Vec2& low, Vec2& high);

}  // namespace archstruct
