#include "app/app.h"

namespace archstruct {

static bool leaf(const char* label, bool chosen) {
  ImGui::TreeNodeEx(label, ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_SpanAvailWidth | (chosen ? ImGuiTreeNodeFlags_Selected : 0));
  return ImGui::IsItemClicked();
}

void drawProjectTree(App& app) {
  if (ImGui::Begin("Project")) {
    const Model& m = app.model();
    if (ImGui::TreeNodeEx("Views", ImGuiTreeNodeFlags_DefaultOpen)) {
      for (const PlanView& p : m.plans)
        if (leaf(p.name.c_str(), p.id == app.currentPlan)) app.focusWindow = windowName(app, p);
      for (const SectionView& s : m.sections)
        if (leaf(s.name.c_str(), false)) app.focusWindow = windowName(app, s);
      if (leaf("3D", false)) app.focusWindow = "3D";
      ImGui::TreePop();
    }
    if (ImGui::TreeNodeEx("Buildups", ImGuiTreeNodeFlags_DefaultOpen)) {
      constexpr const char* names[] = {"Walls", "Floors", "Roofs"};
      for (int kind = 0; kind < 3; ++kind)
        if (ImGui::TreeNodeEx(names[kind], ImGuiTreeNodeFlags_DefaultOpen)) {
          for (const Buildup& b : m.buildups)
            if (static_cast<int>(b.kind) == kind && leaf((b.name + "###" + std::to_string(b.id)).c_str(), b.id == app.editedBuildup)) app.editedBuildup = b.id;
          ImGui::TreePop();
        }
      ImGui::TreePop();
    }
    for (const Level& l : m.levels)
      if (ImGui::TreeNodeEx((l.name + "###level" + std::to_string(l.id)).c_str())) {
        const auto element = [&](Id id) {
          if (leaf((labelOf(m, id) + "###" + std::to_string(id)).c_str(), id == app.selected)) app.select(id);
        };
        for (const Slab& s : m.slabs)
          if (s.level == l.id) element(s.id);
        for (const Wall& w : m.walls)
          if (w.level == l.id) {
            element(w.id);
            ImGui::Indent();
            for (const Opening& o : m.openings)
              if (o.wall == w.id) element(o.id);
            ImGui::Unindent();
          }
        ImGui::TreePop();
      }
  }
  ImGui::End();
}

}  // namespace archstruct
