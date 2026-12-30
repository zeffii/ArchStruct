#include "app/app.h"
#include "app/theme.h"
#include <cmath>
#include <cstdio>

namespace archstruct {
namespace {

// Label on the left, box on the right.
void row(const char* label) {
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(label);
  ImGui::TableNextColumn();
  ImGui::SetNextItemWidth(-1);
}
bool numberRow(const char* label, double& value) {
  row(label);
  return numberBox((std::string("##") + label).c_str(), value);
}
void textRow(const char* label, const std::string& text) {
  row(label);
  ImGui::TextUnformatted(text.c_str());
}

bool buildupRow(const Model& m, BuildupKind kind, Id& buildup) {
  row("Buildup");
  const Buildup* current = find(m.buildups, buildup);
  bool changed = false;
  if (ImGui::BeginCombo("##buildup", current ? current->name.c_str() : "")) {
    for (const Buildup& b : m.buildups)
      if (b.kind == kind && ImGui::Selectable(b.name.c_str(), b.id == buildup)) buildup = b.id, changed = true;
    ImGui::EndCombo();
  }
  return changed;
}

bool beginRows() {
  if (!ImGui::BeginTable("rows", 2, ImGuiTableFlags_BordersInnerH)) return false;
  ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6.5f);
  ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
  return true;
}

std::string rounded(double v) {   // to a tenth of a millimetre
  char text[32];
  std::snprintf(text, sizeof text, "%.10g", std::round(v * 10) / 10);
  return text;
}

void drawVisibility(App& app) {
  const PlanView* plan = find(app.model().plans, app.currentPlan);
  const auto extent = extentOf(app.model(), app.selected);
  if (!plan || !extent) return;
  const Explanation e = explain(app.model(), plan->range, extent->bottom, extent->top);
  ImGui::SeparatorText(("In " + plan->name).c_str());
  if (e.zone == Zone::Hidden) ImGui::TextColored(ImColor(theme::kWarning), "Hidden");
  else ImGui::TextUnformatted(nameOf(e.zone));
  ImGui::TextWrapped("%s", e.reason.c_str());
  if (e.fixable && ImGui::Button((std::string("Move ") + nameOf(e.line) + " to show it").c_str())) {
    const Id id = plan->id;
    app.history.edit("Show in plan", [&](Model& m) { moveLine(m, find(m.plans, id)->range, e.line, e.height); });
  }
}

template <class T> void apply(App& app, const char* name, std::vector<T> Model::* list, const T& changed) {
  app.history.edit(name, [&](Model& m) { *find(m.*list, changed.id) = changed; });
}

}  // namespace

void drawProperties(App& app) {
  if (ImGui::Begin("Properties")) {
    const Model& m = app.model();
    if (const Wall* found = find(m.walls, app.selected)) {
      Wall w = *found;
      ImGui::SeparatorText("Wall");
      bool changed = false;
      if (beginRows()) {
        changed |= buildupRow(m, BuildupKind::Wall, w.buildup);
        textRow("Length", rounded(length(w.end - w.start)));
        const Buildup* b = find(m.buildups, w.buildup);
        textRow("Thickness", b ? rounded(b->thickness()) : "");
        changed |= numberRow("Height", w.height);
        changed |= numberRow("Base offset", w.baseOffset);
        row("Flipped");
        changed |= ImGui::Checkbox("##flipped", &w.flipped);
        ImGui::EndTable();
      }
      if (changed && w.height > 0) apply(app, "Change wall", &Model::walls, w);
      if (ImGui::Button("Edit buildup...")) app.editedBuildup = w.buildup;
      drawVisibility(app);
    } else if (const Opening* foundOpening = find(m.openings, app.selected)) {
      Opening o = *foundOpening;
      ImGui::SeparatorText(o.kind == OpeningKind::Door ? "Door" : "Window");
      bool changed = false;
      if (beginRows()) {
        changed |= numberRow("Width", o.width);
        changed |= numberRow("Sill", o.sill);
        changed |= numberRow("Head", o.head);
        changed |= numberRow("Along wall", o.centre);
        ImGui::EndTable();
      }
      if (changed && o.width > 0 && o.head > o.sill) apply(app, "Change opening", &Model::openings, o);
      drawVisibility(app);
    } else if (const Slab* foundSlab = find(m.slabs, app.selected)) {
      Slab s = *foundSlab;
      const Buildup* b = find(m.buildups, s.buildup);
      const BuildupKind kind = b ? b->kind : BuildupKind::Floor;
      ImGui::SeparatorText(kind == BuildupKind::Roof ? "Roof" : "Floor");
      bool changed = false;
      if (beginRows()) {
        changed |= buildupRow(m, kind, s.buildup);
        textRow("Thickness", b ? rounded(b->thickness()) : "");
        changed |= numberRow("Offset", s.offset);
        const auto [bottom, top] = slabExtent(m, s);
        textRow("Top", rounded(top));
        textRow("Underside", rounded(bottom));
        ImGui::EndTable();
      }
      if (changed) apply(app, "Change slab", &Model::slabs, s);
      if (ImGui::Button("Edit buildup...")) app.editedBuildup = s.buildup;
      drawVisibility(app);
    } else if (const PlanView* foundPlan = find(m.plans, app.currentPlan)) {
      PlanView p = *foundPlan;
      ImGui::SeparatorText(p.name.c_str());
      bool changed = false;
      if (beginRows()) {
        changed |= numberRow("Scale 1:", p.scale);
        ImGui::EndTable();
      }
      if (changed && p.scale >= 1) apply(app, "Change scale", &Model::plans, p);
      ImGui::SeparatorText("Levels");
      if (beginRows()) {
        for (size_t i = 0; i < app.model().levels.size(); ++i) {
          Level l = app.model().levels[i];
          ImGui::PushID(l.id);
          if (numberRow(l.name.c_str(), l.height)) apply(app, "Move level", &Model::levels, l);
          ImGui::PopID();
        }
        ImGui::EndTable();
      }
      ImGui::Spacing();
      ImGui::TextDisabled("Nothing selected");
    }
  }
  ImGui::End();
}

}  // namespace archstruct
