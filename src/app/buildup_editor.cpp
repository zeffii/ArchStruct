// The buildup editor: one list of layers for walls, floors and roofs, beside a live drawing of the result.
#include "app/app.h"
#include "app/theme.h"
#include <cmath>
#include <cstdio>
#include <algorithm>

namespace archstruct {
namespace {

// A short piece of wall, or a slab, made of just this buildup, drawn by the same code as the real drawings.
Drawing sampleOf(const Model& source, const Buildup& b) {
  Model m;
  m.materials = source.materials;
  m.buildups = {b};
  m.levels = {{1, "Level", 0}};
  if (b.kind == BuildupKind::Wall) {
    m.walls.push_back({2, b.id, 1, {0, 0}, {1300, 0}, 0, 1000, false});
    PlanView p;
    p.range.at(RangeLine::Top) = {1, 900}, p.range.at(RangeLine::Cut) = {1, 500}, p.range.at(RangeLine::Bottom) = p.range.at(RangeLine::Depth) = {1, 0};
    const Building building = buildSolids(m);
    return drawPlan({m, building}, p.range);
  }
  m.slabs.push_back({2, b.id, 1, {{0, 0}, {1300, 0}, {1300, 1000}, {0, 1000}}, 0});
  const Building building = buildSolids(m);
  return drawSection({m, building}, {{0, 500}, {1, 0}});
}

bool functionCombo(Layer& l) {
  bool changed = false;
  if (ImGui::BeginCombo("##function", nameOf(l.function))) {
    for (int i = 0; i <= static_cast<int>(Function::Finish); ++i) {
      const Function f = static_cast<Function>(i);
      if (ImGui::Selectable(nameOf(f), f == l.function) && f != l.function) l.function = f, l.priority = usualPriority(f), changed = true;
    }
    ImGui::EndCombo();
  }
  return changed;
}

bool materialCombo(const char* label, const Model& m, Id& material) {
  bool changed = false;
  const Material* current = find(m.materials, material);
  if (ImGui::BeginCombo(label, current ? current->name.c_str() : "")) {
    for (const Material& x : m.materials)
      if (ImGui::Selectable(x.name.c_str(), x.id == material) && x.id != material) material = x.id, changed = true;
    ImGui::EndCombo();
  }
  return changed;
}

// Returns true when something in the table was changed for good.
bool drawLayers(const Model& m, Buildup& b) {
  bool changed = false;
  int from = -1, to = -1, removed = -1;
  const float em = ImGui::GetFontSize();
  if (!ImGui::BeginTable("layers", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) return false;
  ImGui::TableSetupColumn("", 0, em * 1.4f);
  ImGui::TableSetupColumn("Function", 0, em * 6.4f);
  ImGui::TableSetupColumn("Material", 0, em * 7.4f);
  ImGui::TableSetupColumn("mm", 0, em * 3.6f);
  ImGui::TableSetupColumn("Priority", 0, em * 3.6f);
  ImGui::TableSetupColumn("Framed at", 0, em * 5.8f);
  ImGui::TableSetupColumn("", 0, em * 1.6f);
  ImGui::TableHeadersRow();
  for (int i = 0; i < static_cast<int>(b.layers.size()); ++i) {
    Layer& l = b.layers[static_cast<size_t>(i)];
    ImGui::PushID(i);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::Selectable("=", false, 0, {0, ImGui::GetFrameHeight()});   // the handle
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag to reorder");
    if (ImGui::BeginDragDropSource()) {
      ImGui::SetDragDropPayload("layer", &i, sizeof i);
      const Material* material = find(m.materials, l.material);
      ImGui::Text("%s %.0f", material ? material->name.c_str() : "", l.thickness);
      ImGui::EndDragDropSource();
    }
    if (ImGui::BeginDragDropTarget()) {
      if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("layer")) from = *static_cast<const int*>(p->Data), to = i;
      ImGui::EndDragDropTarget();
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    changed |= functionCombo(l);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    changed |= materialCombo("##material", m, l.material);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    double thickness = l.thickness;
    if (numberBox("##thickness", thickness, "%g") && thickness > 0) l.thickness = thickness, changed = true;
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    double priority = l.priority;
    if (numberBox("##priority", priority)) l.priority = std::clamp(static_cast<int>(priority), 0, 100), changed = true;
    ImGui::TableNextColumn();
    bool framed = l.framing.has_value();
    if (ImGui::Checkbox("##framed", &framed)) {
      l.framing.reset();
      if (framed) {
        l.framing.emplace();
        for (const Material& x : m.materials)
          if (x.name == "Timber") l.framing->material = x.id;
      }
      changed = true;
    }
    if (l.framing) {
      ImGui::SameLine();
      ImGui::SetNextItemWidth(-1);
      double spacing = l.framing->spacing;
      if (numberBox("##spacing", spacing) && spacing >= l.framing->width) l.framing->spacing = spacing, changed = true;
    }
    ImGui::TableNextColumn();
    if (ImGui::Button("x", {-1, 0})) removed = i;
    ImGui::PopID();
  }
  ImGui::EndTable();
  if (from >= 0 && from != to) {
    const Layer moved = b.layers[static_cast<size_t>(from)];
    b.layers.erase(b.layers.begin() + from);
    b.layers.insert(b.layers.begin() + to, moved);
    changed = true;
  }
  if (removed >= 0 && b.layers.size() > 1) b.layers.erase(b.layers.begin() + removed), changed = true;
  return changed;
}

}  // namespace

void drawBuildupEditor(App& app) {
  const Buildup* found = find(app.model().buildups, app.editedBuildup);
  if (!found) return;
  const float em = ImGui::GetFontSize();
  const ImVec2 screen = ImGui::GetMainViewport()->Size;
  ImGui::SetNextWindowSize({std::min(em * 58, screen.x * 0.9f), std::min(em * 30, screen.y * 0.8f)}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos({screen.x / 2, screen.y / 2}, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
  bool open = true;
  if (ImGui::Begin("Buildup editor", &open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
    Buildup b = *found;
    ImGui::PushID(b.id);
    ImGui::BeginChild("left", {em * 34.5f, 0});
    ImGui::SetNextItemWidth(em * 18);
    if (ImGui::BeginCombo("##which", b.name.c_str())) {
      for (const Buildup& other : app.model().buildups)
        if (ImGui::Selectable(other.name.c_str(), other.id == b.id)) app.editedBuildup = other.id;
      ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Duplicate")) {
      app.history.edit("Duplicate buildup", [&](Model& m) {
        Buildup copy = b;
        copy.id = m.newId();
        copy.guid.clear();
        copy.name += " copy";
        m.buildups.push_back(copy);
      });
      app.editedBuildup = app.model().buildups.back().id;
    }
    int uses = 0;
    for (const Wall& w : app.model().walls) uses += w.buildup == b.id;
    for (const Slab& s : app.model().slabs) uses += s.buildup == b.id;
    ImGui::SameLine();
    ImGui::TextDisabled("used %d time%s", uses, uses == 1 ? "" : "s");

    static char name[96];
    static Id nameOfBuildup = kNone;
    if (nameOfBuildup != b.id || !ImGui::IsAnyItemActive()) std::snprintf(name, sizeof name, "%s", b.name.c_str()), nameOfBuildup = b.id;
    bool changed = false;
    ImGui::SetNextItemWidth(em * 18);
    ImGui::InputText("Name", name, sizeof name);
    if (ImGui::IsItemDeactivatedAfterEdit() && name[0]) b.name = name, changed = true;

    // The colour is settled when the picker closes, so choosing it is one undo step.
    static float picked[3];
    ImGui::SameLine(0, em * 1.5f);
    const float now[3] = {b.colour.r / 255.0f, b.colour.g / 255.0f, b.colour.b / 255.0f};
    static bool picking = false;
    if (ImGui::ColorButton("Colour in coarse views", {now[0], now[1], now[2], 1}, ImGuiColorEditFlags_NoAlpha | ImGuiColorEditFlags_NoDragDrop, {em * 2, 0})) {
      std::copy(now, now + 3, picked);
      picking = true;
      ImGui::OpenPopup("colour");
    }
    ImGui::SameLine();
    ImGui::TextUnformatted("Coarse colour");
    if (ImGui::BeginPopup("colour")) {
      ImGui::ColorPicker3("##picker", picked, ImGuiColorEditFlags_NoSidePreview);
      ImGui::EndPopup();
    } else if (picking) {
      picking = false;
      const auto part = [](float v) { return static_cast<unsigned char>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255)); };
      const Colour c{part(picked[0]), part(picked[1]), part(picked[2])};
      if (c.r != b.colour.r || c.g != b.colour.g || c.b != b.colour.b) b.colour = c, changed = true;
    }

    const bool wall = b.kind == BuildupKind::Wall;
    ImGui::TextDisabled("%s", wall ? "Outside" : "Top");
    changed |= drawLayers(app.model(), b);
    ImGui::TextDisabled("%s", wall ? "Inside" : "Underside");
    if (ImGui::Button("Add layer")) b.layers.push_back(b.layers.back()), b.layers.back().framing.reset(), changed = true;
    ImGui::SameLine();
    ImGui::Text("Total %g mm", b.thickness());
    ImGui::SameLine(0, em * 2);
    ImGui::SetNextItemWidth(em * 4.5f);
    changed |= numberBox("Setting out", b.settingOut, "%g");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Depth of the setting-out plane from the %s face", wall ? "outside" : "top");
    ImGui::EndChild();
    ImGui::SameLine();

    static Canvas canvas;
    static PreparedDrawing sample;
    static Id sampleOfBuildup = kNone;
    static int sampleVersion = 0;
    if (sampleVersion != app.history.version() || sampleOfBuildup != b.id) {
      sample = prepare(sampleOf(app.model(), *find(app.model().buildups, b.id)), app.model(), {10, true});
      if (sampleOfBuildup != b.id) canvas.fitted = false;
      sampleVersion = app.history.version(), sampleOfBuildup = b.id;
    }
    canvas.begin("sample", ImGui::GetContentRegionAvail(), theme::kPaper);
    Vec2 low, high;
    if (!canvas.fitted && boundsOf(sample, low, high)) canvas.fit(low, high, 24);
    ImDrawList* d = ImGui::GetWindowDrawList();
    drawPrepared(d, canvas, sample, false);
    const float y = canvas.toScreen({0, 0}).y;   // the setting-out plane
    d->AddLine({canvas.origin.x, y}, {canvas.origin.x + canvas.size.x, y}, theme::kRangeColours[1], 1.5f);
    d->AddText({canvas.origin.x + 5, y + 2}, theme::kRangeColours[1], "Setting out");
    canvas.end();

    if (changed) app.history.edit("Change buildup", [&](Model& m) { *find(m.buildups, b.id) = b; });
    ImGui::PopID();
  }
  ImGui::End();
  if (!open) app.editedBuildup = kNone;
}

}  // namespace archstruct
