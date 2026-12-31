#include "app/app.h"
#include "app/theme.h"
#include "core/starter_model.h"
#include <limits>
#include "imgui_internal.h"   // for laying the panels out the first time (DockBuilder)

namespace archstruct {

App::App(SDL_Window* window) : history(demoHouse()), files(window) { lookAtProject(); }

// Points everything that refers to things in the model at the project that is open now.
void App::lookAtProject() {
  selected = editedBuildup = kNone;
  currentPlan = model().plans.empty() ? kNone : model().plans.front().id;
  wallTool = {};
  for (const Buildup& b : model().buildups)
    if (b.kind == BuildupKind::Wall && (wallTool.buildup == kNone || b.name == "Block partition")) wallTool.buildup = b.id;
  activeView = currentPlan;
  thinViews.clear();
  plans.clear();
  sections.clear();
  tool = Tool::Select;
}

void App::startWith(Model m) {
  const size_t before = model().plans.size() + model().sections.size();
  history.startWith(std::move(m));
  lookAtProject();
  view3d.refit();
  if (model().plans.size() + model().sections.size() != before) resetLayout = true;   // more or fewer tabs than there were
  if (currentPlan) focusWindow = windowName(*this, model().plans.front());
}

const Building& App::building() {
  if (buildingVersion_ != history.version()) {
    building_ = buildSolids(model());
    buildingVersion_ = history.version();
  }
  return building_;
}

Shapes App::shapes(Detail detail) {
  if (detail != Detail::Fine && massesVersion_ != history.version()) {
    masses_ = massesOf(model());
    massesVersion_ = history.version();
  }
  return {model(), building(), detail == Detail::Fine ? nullptr : &masses_};
}

void App::toggleThin(Id view) {
  if (view == kNone) return;
  if (!thinViews.erase(view)) thinViews.insert(view);
}

void App::setTool(Tool t) {
  if (wallTool.drawing) {
    history.cancelDrag();
    wallTool.drawing = false;
  }
  tool = t;
}

void App::deleteSelected() {
  if (history.dragging() || !extentOf(model(), selected)) return;
  const Id victim = selected;
  history.edit("Delete", [&](Model& m) { removeElement(m, victim); });
  selected = kNone;
}

// Windows go by their place in the list, so the panels stay where you put them when another project opens.
std::string windowName(const App& app, const PlanView& p) {
  return p.name + "###plan" + std::to_string(find(app.model().plans, p.id) - app.model().plans.data());
}
std::string windowName(const App& app, const SectionView& s) {
  return s.name + "###section" + std::to_string(find(app.model().sections, s.id) - app.model().sections.data());
}

bool numberBox(const char* label, double& value, const char* format) {
  // ImGui changes the number as you type; keep that aside and hand it over only when the box is left.
  static ImGuiID editing = 0;
  static double typed = 0;
  const ImGuiID id = ImGui::GetID(label);
  double shown = editing == id ? typed : value;
  if (ImGui::InputDouble(label, &shown, 0, 0, format)) editing = id, typed = shown;
  if (editing != id || !ImGui::IsItemDeactivated()) return false;
  editing = 0;
  const bool changed = ImGui::IsItemDeactivatedAfterEdit() && typed != value;
  if (changed) value = typed;
  return changed;
}

static void layOutPanels(const App& app, ImGuiID space) {
  ImGui::DockBuilderRemoveNode(space);
  ImGui::DockBuilderAddNode(space, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(space, ImGui::GetMainViewport()->WorkSize);
  ImGuiID middle = space;
  const ImGuiID left = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Left, 0.16f, nullptr, &middle);
  const ImGuiID right = ImGui::DockBuilderSplitNode(middle, ImGuiDir_Right, 0.22f, nullptr, &middle);
  ImGui::DockBuilderDockWindow("Project", left);
  ImGui::DockBuilderDockWindow("Properties", right);
  for (const PlanView& p : app.model().plans) ImGui::DockBuilderDockWindow(windowName(app, p).c_str(), middle);
  for (const SectionView& s : app.model().sections) ImGui::DockBuilderDockWindow(windowName(app, s).c_str(), middle);
  ImGui::DockBuilderDockWindow("3D", middle);
  ImGui::DockBuilderFinish(space);
}

static void handleKeys(App& app) {
  const ImGuiIO& io = ImGui::GetIO();
  const auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  if (ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    // Esc closes a menu or list, as everywhere in Windows. Questions (modal) answer to Esc themselves.
    if (pressed(ImGuiKey_Escape) && !ImGui::GetTopMostPopupModal()) ImGui::ClosePopupToLevel(0, true);
    return;
  }
  // Saving works while a box is being typed in: the box is left first, so what was typed is saved too.
  static int saveIn = 0;
  static bool saveAs = false;
  if (io.KeyCtrl && pressed(ImGuiKey_S)) {
    saveIn = io.WantTextInput ? 3 : 1;
    saveAs = io.KeyShift;
    if (io.WantTextInput) ImGui::ClearActiveID();
  }
  if (saveIn > 0 && --saveIn == 0) app.files.save(app, saveAs);
  if (io.WantTextInput) return;
  if (io.KeyCtrl) {
    if (ImGui::IsKeyPressed(ImGuiKey_Z)) io.KeyShift ? app.history.redo() : app.history.undo();
    if (ImGui::IsKeyPressed(ImGuiKey_Y)) app.history.redo();
    if (pressed(ImGuiKey_O)) app.files.open(app);
    if (pressed(ImGuiKey_N)) app.files.newProject(app);
    return;
  }
  if (pressed(ImGuiKey_Escape)) {   // first out of the wall being drawn, then out of the tool, then drop the selection
    if (app.wallTool.drawing) app.setTool(Tool::Wall);
    else if (app.tool != Tool::Select) app.setTool(Tool::Select);
    else app.select(kNone);
  }
  if (pressed(ImGuiKey_Delete)) app.deleteSelected();
  if (pressed(ImGuiKey_W)) app.setTool(Tool::Wall);
  if (pressed(ImGuiKey_N)) app.setTool(Tool::Window);
  if (pressed(ImGuiKey_D)) app.setTool(Tool::Door);
  if (pressed(ImGuiKey_T)) app.toggleThin(app.activeView);
}

void drawApp(App& app) {
  handleKeys(app);
  drawMenuBar(app);
  drawToolbar(app);
  drawStatusBar(app);   // shows what the panels set last frame; they set it afresh below
  app.cursorValid = false;
  app.hint.clear();
  const ImGuiID space = ImGui::GetID("panels");
  const bool first = !ImGui::DockBuilderGetNode(space) || app.resetLayout;
  if (first) {
    layOutPanels(app, space);
    app.focusWindow = windowName(app, app.model().plans.front());
    app.resetLayout = false;
  }
  ImGui::DockSpaceOverViewport(space);

  drawProjectTree(app);
  for (size_t i = 0; i < app.model().plans.size(); ++i) {   // copies: a panel may change the model while it draws
    const PlanView plan = app.model().plans[i];
    drawPlanWindow(app, plan);
  }
  for (size_t i = 0; i < app.model().sections.size(); ++i) {
    const SectionView section = app.model().sections[i];
    drawSectionWindow(app, section);
  }
  drawView3dWindow(app);
  drawProperties(app);
  drawBuildupEditor(app);
  if (!app.focusWindow.empty()) {
    ImGui::SetWindowFocus(app.focusWindow.c_str());
    app.focusWindow.clear();
  }
  app.files.update(app);   // last: moving the focus after this would close its messages
}

void drawView3dWindow(App& app) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
  const bool open = ImGui::Begin("3D");
  ImGui::PopStyleVar();
  if (open) {
    ImGui::SetCursorPos({ImGui::GetCursorPosX() + 8, ImGui::GetCursorPosY() + 4});
    ImGui::Checkbox("Cut away above the plan's cut line", &app.clip3dAtCut);
    double clip = std::numeric_limits<double>::infinity();
    if (const PlanView* p = find(app.model().plans, app.currentPlan); p && app.clip3dAtCut) clip = heightOf(app.model(), p->range, RangeLine::Cut);
    if (app.view3d.version != app.history.version() || app.view3d.clipHeight != clip) {
      app.view3d.setBuilding(app.model(), app.building(), clip);
      app.view3d.version = app.history.version();
    }
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x > 8 && size.y > 8) {
      const float density = ImGui::GetIO().DisplayFramebufferScale.x;
      const ImVec2 at = ImGui::GetCursorScreenPos();
      ImGui::Image(reinterpret_cast<ImTextureID>(app.view3d.picture(static_cast<int>(size.x * density), static_cast<int>(size.y * density))), size);
      ImGui::SetCursorScreenPos(at);
      ImGui::InvisibleButton("orbit", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
      const ImGuiIO& io = ImGui::GetIO();
      if (ImGui::IsItemActive()) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || io.KeyShift) app.view3d.pan(io.MouseDelta.x * density, io.MouseDelta.y * density);
        else app.view3d.orbit(io.MouseDelta.x, io.MouseDelta.y);
      }
      if (ImGui::IsItemHovered()) {
        app.hint = "Drag to orbit, Shift or right drag to pan, wheel to zoom, F to fit";
        if (io.MouseWheel != 0) app.view3d.zoom(io.MouseWheel);
        if (!io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false)) app.view3d.fit();
      }
    }
  }
  ImGui::End();
}

}  // namespace archstruct
