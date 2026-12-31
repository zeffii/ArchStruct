#include "app/app.h"
#include "app/theme.h"
#include "build_info.h"
#include "imgui_internal.h"   // for the side bars (toolbar and status bar)

namespace archstruct {

void drawMenuBar(App& app) {
  if (!ImGui::BeginMainMenuBar()) return;
  if (ImGui::BeginMenu("File")) {
    if (ImGui::MenuItem("New", "Ctrl+N")) app.files.newProject(app);
    if (ImGui::MenuItem("Open...", "Ctrl+O")) app.files.open(app);
    if (ImGui::MenuItem("Save", "Ctrl+S")) app.files.save(app);
    if (ImGui::MenuItem("Save as...", "Ctrl+Shift+S")) app.files.save(app, true);
    ImGui::Separator();
    if (ImGui::MenuItem("Exit", "Alt+F4")) app.files.quit(app);
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Edit")) {
    const std::string undo = "Undo " + app.history.undoName(), redo = "Redo " + app.history.redoName();
    if (ImGui::MenuItem((undo + "###undo").c_str(), "Ctrl+Z", false, app.history.canUndo())) app.history.undo();
    if (ImGui::MenuItem((redo + "###redo").c_str(), "Ctrl+Y", false, app.history.canRedo())) app.history.redo();
    ImGui::Separator();
    if (ImGui::MenuItem("Delete", "Del", false, app.selected != kNone)) app.deleteSelected();
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("View")) {
    const auto open = [&](const std::string& window, const char* name) {
      if (ImGui::MenuItem(name)) app.focusWindow = window;
    };
    for (const PlanView& p : app.model().plans) open(windowName(app, p), p.name.c_str());
    for (const SectionView& s : app.model().sections) open(windowName(app, s), s.name.c_str());
    open("3D", "3D");
    ImGui::Separator();
    ImGui::MenuItem("Depth strip", nullptr, &app.showStrip);
    if (ImGui::MenuItem("Thin lines in this view", "T", app.thin(app.activeView))) app.toggleThin(app.activeView);
    ImGui::Separator();
    if (ImGui::MenuItem("Reset panels")) app.resetLayout = true;
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Insert")) {
    if (ImGui::MenuItem("Wall", "W")) app.setTool(Tool::Wall);
    if (ImGui::MenuItem("Window", "N")) app.setTool(Tool::Window);
    if (ImGui::MenuItem("Door", "D")) app.setTool(Tool::Door);
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu("Buildups")) {
    for (const Buildup& b : app.model().buildups)
      if (ImGui::MenuItem(b.name.c_str())) app.editedBuildup = b.id;
    ImGui::EndMenu();
  }
  ImGui::EndMainMenuBar();
}

namespace {

enum class Icon { Arrow, Wall, Window, Door, Undo, Redo, Thin, Strip };

// Icons are a few lines each, on a 16 x 16 grid.
void drawIcon(ImDrawList* d, ImVec2 o, float k, Icon icon, ImU32 c) {
  const auto p = [&](float x, float y) { return ImVec2(o.x + x * k, o.y + y * k); };
  const float w = std::max(1.0f, 1.3f * k);
  switch (icon) {
    case Icon::Arrow: {
      const ImVec2 points[] = {p(4, 1.5f), p(4, 12.5f), p(6.8f, 10), p(8.6f, 14.2f), p(10.4f, 13.4f), p(8.6f, 9.4f), p(12, 9.2f)};
      d->AddPolyline(points, 7, c, w, ImDrawFlags_Closed);
      break;
    }
    case Icon::Wall:
      d->AddRect(p(1.5f, 5), p(14.5f, 11), c, 0, w);
      for (float x : {3.0f, 6.0f, 9.0f}) d->AddLine(p(x, 11), p(x + 3.5f, 5), c, 1);
      break;
    case Icon::Window:
      d->AddLine(p(1, 5), p(1, 11), c, w), d->AddLine(p(15, 5), p(15, 11), c, w);
      for (float y : {5.5f, 8.0f, 10.5f}) d->AddLine(p(1, y), p(15, y), c, 1);
      break;
    case Icon::Door:
      d->AddLine(p(3, 14), p(3, 3), c, w);
      d->PathArcTo(p(3, 14), 11 * k, -1.5708f, 0);
      d->PathStroke(c, 1);
      break;
    case Icon::Undo:
    case Icon::Redo: {
      const float s = icon == Icon::Undo ? 1.0f : -1.0f, m = 8;
      const ImVec2 line[] = {p(m - 5 * s, 6), p(m + 2 * s, 6), p(m + 5 * s, 9), p(m + 2 * s, 12), p(m - 2 * s, 12)};
      d->AddPolyline(line, 5, c, w);
      d->AddLine(p(m - 5 * s, 6), p(m - 2 * s, 3), c, w), d->AddLine(p(m - 5 * s, 6), p(m - 2 * s, 9), c, w);
      break;
    }
    case Icon::Thin:
      d->AddLine(p(2, 4), p(14, 4), c, 3 * k), d->AddLine(p(2, 8.5f), p(14, 8.5f), c, 1.8f * k), d->AddLine(p(2, 12), p(14, 12), c, 1);
      break;
    case Icon::Strip:
      d->AddRect(p(2, 2), p(14, 14), c, 0, 1);
      d->AddLine(p(2, 7), p(14, 7), theme::kRangeColours[1], w), d->AddLine(p(2, 4.5f), p(14, 4.5f), theme::kRangeColours[0], 1);
      d->AddLine(p(2, 11), p(14, 11), theme::kRangeColours[2], 1);
      break;
  }
}

bool iconButton(const char* id, Icon icon, const char* tip, bool on, bool enabled = true) {
  const float size = ImGui::GetFrameHeight() * 1.15f;
  ImGui::PushID(id);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::BeginDisabled(!enabled);
  const bool clicked = ImGui::InvisibleButton("button", {size, size});
  ImGui::EndDisabled();
  ImDrawList* d = ImGui::GetWindowDrawList();
  const ImVec2 to{at.x + size, at.y + size};
  const bool hovered = enabled && ImGui::IsItemHovered();
  if (on || hovered) {
    d->AddRectFilled(at, to, on ? IM_COL32(204, 228, 247, 255) : IM_COL32(229, 241, 251, 255));
    d->AddRect(at, to, IM_COL32(0, 120, 215, on ? 255 : 120));
  }
  const float k = size * 0.68f / 16;
  drawIcon(d, {at.x + (size - 16 * k) / 2, at.y + (size - 16 * k) / 2}, k, icon, enabled ? theme::kText : IM_COL32(170, 170, 170, 255));
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", tip);
  ImGui::PopID();
  ImGui::SameLine(0, 3);
  return clicked;
}

void gap() {
  ImGui::SameLine(0, 8);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  ImGui::GetWindowDrawList()->AddLine({at.x, at.y + 3}, {at.x, at.y + ImGui::GetFrameHeight()}, theme::kFrame);
  ImGui::SameLine(0, 17);
}

}  // namespace

void drawToolbar(App& app) {
  const float height = ImGui::GetFrameHeight() * 1.15f + ImGui::GetStyle().WindowPadding.y;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6, ImGui::GetStyle().WindowPadding.y / 2));
  if (ImGui::BeginViewportSideBar("##toolbar", ImGui::GetMainViewport(), ImGuiDir_Up, height, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings)) {
    if (iconButton("undo", Icon::Undo, ("Undo " + app.history.undoName() + " (Ctrl+Z)").c_str(), false, app.history.canUndo())) app.history.undo();
    if (iconButton("redo", Icon::Redo, ("Redo " + app.history.redoName() + " (Ctrl+Y)").c_str(), false, app.history.canRedo())) app.history.redo();
    gap();
    if (iconButton("select", Icon::Arrow, "Select (Esc)", app.tool == Tool::Select)) app.setTool(Tool::Select);
    if (iconButton("wall", Icon::Wall, "Wall (W)", app.tool == Tool::Wall)) app.setTool(Tool::Wall);
    if (iconButton("window", Icon::Window, "Window (N)", app.tool == Tool::Window)) app.setTool(Tool::Window);
    if (iconButton("door", Icon::Door, "Door (D)", app.tool == Tool::Door)) app.setTool(Tool::Door);
    gap();
    if (iconButton("thin", Icon::Thin, "Thin lines in this view (T)", app.thin(app.activeView))) app.toggleThin(app.activeView);
    if (iconButton("strip", Icon::Strip, "Depth strip beside plans", app.showStrip)) app.showStrip = !app.showStrip;
    if (app.tool == Tool::Wall) {   // what the tool in hand will make
      gap();
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted("Buildup");
      ImGui::SameLine();
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15);
      const Buildup* current = find(app.model().buildups, app.wallTool.buildup);
      if (ImGui::BeginCombo("##buildup", current ? current->name.c_str() : "")) {
        for (const Buildup& b : app.model().buildups)
          if (b.kind == BuildupKind::Wall && ImGui::Selectable(b.name.c_str(), b.id == app.wallTool.buildup)) app.wallTool.buildup = b.id;
        ImGui::EndCombo();
      }
    }
  }
  ImGui::End();
  ImGui::PopStyleVar();
}

void drawStatusBar(App& app) {
  const float height = ImGui::GetFrameHeight() + 2;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 2));
  if (ImGui::BeginViewportSideBar("##status", ImGui::GetMainViewport(), ImGuiDir_Down, height, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings)) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(app.hint.empty() ? "Ready" : app.hint.c_str());
    int unresolved = 0;
    for (const Join& j : app.building().joins) unresolved += j.kind == JoinKind::Unresolved;
    const std::string build = std::string(BUILD_DATE) + "  " + BUILD_HASH;
    const float width = ImGui::GetWindowWidth(), em = ImGui::GetFontSize();
    if (unresolved) {
      ImGui::SameLine(width - em * 33);
      ImGui::TextColored(ImColor(theme::kWarning), "%d join%s not worked out", unresolved, unresolved == 1 ? "" : "s");
    }
    if (app.cursorValid) {
      ImGui::SameLine(width - em * 21);
      ImGui::Text("x %.0f   y %.0f mm", app.cursor.x, app.cursor.y);
    }
    ImGui::SameLine(width - ImGui::CalcTextSize(build.c_str()).x - 10);
    ImGui::TextDisabled("%s", build.c_str());
  }
  ImGui::End();
  ImGui::PopStyleVar();
}

}  // namespace archstruct
