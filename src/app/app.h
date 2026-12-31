// Everything the window knows: the model with its undo history, the selection, the tool in hand, and what each view is
// looking at. Each panel is a function that takes the App; see the matching .cpp file.
#pragma once
#include "app/canvas.h"
#include "app/files.h"
#include "app/view3d.h"
#include "core/history.h"
#include <map>
#include <set>
#include <string>

namespace archstruct {

enum class Tool { Select, Wall, Window, Door };

// Where a plan's depth strip cuts the building: an upright plane along x or along y.
struct StripState {
  bool alongX = false;
  double position = 0;
  Canvas canvas;
  int dragged = -1;                 // the RangeLine being dragged
};

struct PlanState { Canvas canvas; StripState strip; PreparedDrawing drawing; int version = 0; };
struct SectionState { Canvas canvas; PreparedDrawing drawing; int version = 0; };

struct WallToolState { bool drawing = false; Vec2 start; Id buildup = kNone; bool flipped = false; };

struct App {
  explicit App(SDL_Window* window);

  History history;
  Files files;
  Id selected = kNone;
  Tool tool = Tool::Select;
  WallToolState wallTool;
  Id currentPlan = kNone;           // the plan last looked at: Properties explains visibility for it
  Id activeView = kNone;            // the plan or section last looked at: the T key and the toolbar act on it
  std::set<Id> thinViews;           // shown with thin lines. For the screen only: not in the project, and never in a PDF
  bool showStrip = true, clip3dAtCut = false;
  Id editedBuildup = kNone;         // open in the buildup editor
  std::map<Id, PlanState> plans;
  std::map<Id, SectionState> sections;
  View3D view3d;
  bool view3dOpen = true;
  std::string hint, focusWindow;
  Vec2 cursor; bool cursorValid = false;
  bool quit = false, resetLayout = false;

  const Model& model() const { return history.model(); }
  const Building& building();       // rebuilt when the model has changed
  Shapes shapes(Detail detail);     // to draw from; the masses are only worked out when a view needs them
  bool thin(Id view) const { return thinViews.count(view) > 0; }
  void toggleThin(Id view);
  void setTool(Tool t);
  void select(Id element) { selected = element; }
  void deleteSelected();
  void startWith(Model m);          // a new or opened project

 private:
  void lookAtProject();
  Building building_;
  int buildingVersion_ = 0;
  Masses masses_;
  int massesVersion_ = 0;
};

// Panels, drawn every frame.
void drawApp(App& app);
void drawMenuBar(App& app);
void drawToolbar(App& app);
void drawStatusBar(App& app);
void drawProjectTree(App& app);
void drawProperties(App& app);
void drawPlanWindow(App& app, const PlanView& plan);
void drawDepthStrip(App& app, const PlanView& plan, PlanState& state, ImVec2 size);
void drawSectionWindow(App& app, const SectionView& section);
void drawViewBar(App& app, Id view, Detail detail);   // detail and line thickness, under a plan or section
void drawView3dWindow(App& app);
void drawBuildupEditor(App& app);

// The wall tool, used by the plan. Returns true while it owns the mouse.
void updateWallTool(App& app, const PlanView& plan, const Canvas& canvas, bool hovered);
Vec2 snapped(const App& app, const PlanView& plan, const Canvas& canvas, Vec2 at, const Vec2* from, Id ignore);

std::string windowName(const App& app, const PlanView& p);
std::string windowName(const App& app, const SectionView& s);

// A number box that makes one named undo step when you leave it. Returns true with the new value then.
bool numberBox(const char* label, double& value, const char* format = "%.0f");

}  // namespace archstruct
