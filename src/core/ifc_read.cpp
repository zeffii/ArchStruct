#include "core/ifc.h"
#include "core/step_file.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <set>

namespace archstruct {
namespace {
using step::Entity;
using step::Value;

double tidy(double v) { return std::round(v * 1e6) / 1e6; }   // turning and turning back leaves dust in the last digits

class IfcReader {
 public:
  explicit IfcReader(const step::File& f) : f_(f) {}

  ReadResult run() {
    for (const auto& [id, e] : f_.entities) byType_[e.type].push_back(&e);
    collectProperties();
    if (const Entity* p = first("IFCPROJECT")) {
      if (!sets_[p->id].count(ifc::kProject)) throw step::Error("This IFC file was not made by ArchStruct. Opening files from other programs comes later.");
      if (number(p->id, ifc::kProject, "Format", 1) > 1) throw step::Error("This file was saved by a newer version of ArchStruct.");
      m_.guid = textAt(*p, 0), m_.name = textAt(*p, 2);
    } else throw step::Error("There is no project in this file.");
    m_.session = newSession();
    presets(first("IFCPROJECT")->id);
    levels();
    materials();
    buildups();
    relate();
    walls();
    slabs();
    openings();
    views();
    ReadResult r;
    r.model = std::move(m_);
    r.leftOut = strangers();
    return r;
  }

 private:
  // ---- Reaching into entities. A missing or wrong value is an error with the entity's number in it.
  [[noreturn]] static void fail(const Entity& e, const std::string& what) { throw step::Error("#" + std::to_string(e.id) + " (" + e.type + "): " + what); }
  static const Value& at(const Entity& e, size_t i) {
    if (i >= e.values.size()) fail(e, "too few values");
    return e.values[i];
  }
  const Entity& entity(const Entity& from, const Value& v) const {
    if (v.kind != Value::Kind::Reference) fail(from, "expected a reference");
    const auto found = f_.entities.find(static_cast<int>(v.number));
    if (found == f_.entities.end()) fail(from, "refers to something that isn't there");
    return found->second;
  }
  const Entity& entityAt(const Entity& e, size_t i) const { return entity(e, at(e, i)); }
  static std::string textAt(const Entity& e, size_t i) { return at(e, i).text; }
  static double numberAt(const Entity& e, size_t i) {
    const Value& v = at(e, i);
    if (v.kind != Value::Kind::Real && v.kind != Value::Kind::Integer) fail(e, "expected a number");
    return v.number;
  }
  static const std::vector<Value>& listAt(const Entity& e, size_t i) { return at(e, i).items; }
  const std::vector<const Entity*>& all(const char* type) const {
    static const std::vector<const Entity*> nothing;
    const auto found = byType_.find(type);
    return found == byType_.end() ? nothing : found->second;
  }
  const Entity* first(const char* type) const { return all(type).empty() ? nullptr : all(type).front(); }

  // ---- Property sets: sets_[object][set name][property name]
  void addSet(int object, const Entity& set) {
    const bool quantities = set.type == "IFCELEMENTQUANTITY";
    if (!quantities && set.type != "IFCPROPERTYSET") return;
    auto& values = sets_[object][textAt(set, 2)];
    for (const Value& v : listAt(set, quantities ? 5 : 4)) {
      const Entity& p = entity(set, v);
      if (quantities && p.type == "IFCQUANTITYLENGTH") values[textAt(p, 0)] = at(p, 3);
      else if (p.type == "IFCPROPERTYSINGLEVALUE" && at(p, 2).kind == Value::Kind::Typed) values[textAt(p, 0)] = at(p, 2).items.front();
    }
  }
  void collectProperties() {
    for (const Entity* r : all("IFCRELDEFINESBYPROPERTIES"))
      for (const Value& v : listAt(*r, 4)) addSet(entity(*r, v).id, entityAt(*r, 5));
    for (const char* type : {"IFCWALLTYPE", "IFCSLABTYPE"})
      for (const Entity* t : all(type))
        for (const Value& v : listAt(*t, 5)) addSet(t->id, entity(*t, v));
    for (const Entity* p : all("IFCMATERIALPROPERTIES"))
      for (const Value& v : listAt(*p, 2)) {
        const Entity& single = entity(*p, v);
        if (single.type == "IFCPROPERTYSINGLEVALUE" && at(single, 2).kind == Value::Kind::Typed) sets_[entityAt(*p, 3).id][textAt(*p, 0)][textAt(single, 0)] = at(single, 2).items.front();
      }
  }
  const Value* property(int object, const char* set, const std::string& name) const {
    const auto o = sets_.find(object);
    if (o == sets_.end()) return nullptr;
    const auto s = o->second.find(set);
    if (s == o->second.end()) return nullptr;
    const auto p = s->second.find(name);
    return p == s->second.end() ? nullptr : &p->second;
  }
  double number(int object, const char* set, const std::string& name, double otherwise) const {
    const Value* v = property(object, set, name);
    return v ? v->number : otherwise;
  }
  std::string label(int object, const char* set, const std::string& name) const {
    const Value* v = property(object, set, name);
    return v ? v->text : "";
  }

  // ---- Placements. Each is relative to the storey or wall it hangs from.
  struct Place { Vec2 at; double z = 0; Vec2 along{1, 0}; };
  Vec2 pointOf(const Entity& p, double* z = nullptr) const {
    const auto& c = listAt(p, 0);
    if (c.size() < 2) fail(p, "expected two or three numbers");
    if (z) *z = c.size() > 2 ? c[2].number : 0;
    return {c[0].number, c[1].number};
  }
  Place placeOf(const Entity& product) const {
    const Entity& axes = entityAt(entityAt(product, 5), 1);
    Place p;
    p.at = pointOf(entityAt(axes, 0), &p.z);
    if (at(axes, 2).kind == Value::Kind::Reference) p.along = normalised(pointOf(entityAt(axes, 2)));
    return p;
  }
  // The points of the 2D line stored under this name (a wall's Axis, a slab's FootPrint).
  std::vector<Vec2> lineOf(const Entity& product, const char* name) const {
    std::vector<Vec2> points;
    if (at(product, 6).kind != Value::Kind::Reference) fail(product, "it has no shape");
    const Entity& shape = entityAt(product, 6);
    for (const Value& v : listAt(shape, 2)) {
      const Entity& part = entity(shape, v);
      if (textAt(part, 1) != name) continue;
      const Entity& line = entity(part, listAt(part, 3).at(0));
      if (line.type != "IFCPOLYLINE") fail(line, "expected a polyline");
      for (const Value& p : listAt(line, 0)) points.push_back(pointOf(entity(line, p)));
    }
    if (points.size() < 2) fail(product, std::string("it has no ") + name + " line");
    return points;
  }

  // ---- The model
  void presets(int project) {
    for (const auto& [set, values] : sets_[project]) {
      if (!set.starts_with(ifc::kPreset)) continue;
      RangePreset p;
      p.id = m_.newId();
      p.name = label(project, set.c_str(), "Name");
      for (int i = 0; i < kRangeLines; ++i) {
        const std::string line = nameOf(static_cast<RangeLine>(i));
        p.lines[i] = {static_cast<From>(indexIn(ifc::kFrom, label(project, set.c_str(), line + "From"))), number(project, set.c_str(), line + "Offset", 0)};
      }
      m_.presets.push_back(p);
    }
    if (!m_.presets.empty()) return;
    for (RangePreset p : standardPresets()) p.id = m_.newId(), m_.presets.push_back(p);   // a file from before there were presets
  }

  void levels() {
    for (const Entity* e : all("IFCBUILDINGSTOREY")) {
      m_.levels.push_back({m_.newId(), textAt(*e, 2), numberAt(*e, 9), textAt(*e, 0)});
      ids_[e->id] = m_.lastId;
    }
  }

  template <size_t N> static int indexIn(const char* const (&names)[N], const std::string& name) {
    for (size_t i = 0; i < N; ++i)
      if (name == names[i]) return static_cast<int>(i);
    return 0;
  }

  // Files from before a setting existed don't have it: those keep the usual value.
  Colour colour(int object, const char* set, Colour usual) const {
    const auto part = [&](const char* name, unsigned char otherwise) { return static_cast<unsigned char>(std::clamp(number(object, set, name, otherwise), 0.0, 255.0)); };
    return {part("Red", usual.r), part("Green", usual.g), part("Blue", usual.b)};
  }
  Detail detail(int object, const char* set) const {
    return property(object, set, "Detail") ? static_cast<Detail>(indexIn(ifc::kDetails, label(object, set, "Detail"))) : Detail::Fine;
  }

  void materials() {
    for (const Entity* e : all("IFCMATERIAL")) {
      Material x;
      x.id = ids_[e->id] = m_.newId();
      x.name = textAt(*e, 0);
      x.cutHatch = static_cast<Hatch>(indexIn(ifc::kHatches, label(e->id, ifc::kMaterial, "Hatch")));
      x.cutWeight = number(e->id, ifc::kMaterial, "CutLineWeight", 0.25);
      x.air = label(e->id, ifc::kMaterial, "Air") == "T";
      x.colour = colour(e->id, ifc::kMaterial, x.colour);
      m_.materials.push_back(x);
    }
  }

  void buildups() {
    std::map<int, const Entity*> layerSets;   // of each type
    for (const Entity* r : all("IFCRELASSOCIATESMATERIAL")) {
      const Entity& set = entityAt(*r, 5);
      if (set.type == "IFCMATERIALLAYERSET")
        for (const Value& v : listAt(*r, 4)) layerSets[entity(*r, v).id] = &set;
    }
    // In the order they were written, whichever kind they are.
    std::vector<const Entity*> types = all("IFCWALLTYPE");
    types.insert(types.end(), all("IFCSLABTYPE").begin(), all("IFCSLABTYPE").end());
    std::sort(types.begin(), types.end(), [](const Entity* a, const Entity* b) { return a->id < b->id; });
    for (const Entity* e : types) {
      if (!layerSets.count(e->id)) continue;   // not one of ours: reported by strangers()
      Buildup b;
      b.id = ids_[e->id] = m_.newId();
      b.guid = textAt(*e, 0);
      b.name = textAt(*e, 2);
      b.kind = e->type == "IFCWALLTYPE" ? BuildupKind::Wall : textAt(*e, 9) == "ROOF" ? BuildupKind::Roof : BuildupKind::Floor;
      b.settingOut = number(e->id, ifc::kBuildup, "SettingOut", 0);
      b.colour = colour(e->id, ifc::kBuildup, b.colour);
      for (const Value& v : listAt(*layerSets[e->id], 0)) {
        const Entity& l = entity(*layerSets[e->id], v);
        Layer layer;
        layer.material = at(l, 0).kind == Value::Kind::Reference ? ids_[entityAt(l, 0).id] : kNone;
        layer.thickness = numberAt(l, 1);
        layer.function = static_cast<Function>(indexIn(ifc::kFunctions, textAt(l, 5)));
        layer.priority = at(l, 6).kind == Value::Kind::Null ? usualPriority(layer.function) : static_cast<int>(numberAt(l, 6));
        const std::string framing = "Layer" + std::to_string(b.layers.size() + 1) + "Framing";
        if (property(e->id, ifc::kBuildup, framing + "Spacing")) {
          Framing f{kNone, number(e->id, ifc::kBuildup, framing + "Width", 44), number(e->id, ifc::kBuildup, framing + "Spacing", 400)};
          for (const Material& x : m_.materials)
            if (x.name == label(e->id, ifc::kBuildup, framing + "Material")) f.material = x.id;
          layer.framing = f;
        }
        b.layers.push_back(layer);
      }
      m_.buildups.push_back(b);
    }
  }

  void relate() {
    for (const Entity* r : all("IFCRELCONTAINEDINSPATIALSTRUCTURE"))
      for (const Value& v : listAt(*r, 4)) storeyOf_[entity(*r, v).id] = idOf(entityAt(*r, 5));
    for (const Entity* r : all("IFCRELDEFINESBYTYPE"))
      for (const Value& v : listAt(*r, 4)) buildupOf_[entity(*r, v).id] = idOf(entityAt(*r, 5));
    for (const Entity* r : all("IFCRELASSOCIATESMATERIAL")) {
      const Entity& usage = entityAt(*r, 5);
      if (usage.type == "IFCMATERIALLAYERSETUSAGE")
        for (const Value& v : listAt(*r, 4)) flipped_[entity(*r, v).id] = textAt(usage, 2) == "POSITIVE";
    }
  }
  Id idOf(const Entity& e) const {
    const auto found = ids_.find(e.id);
    return found == ids_.end() ? kNone : found->second;
  }
  Id lookUp(const std::map<int, Id>& of, const Entity& e) const {
    const auto found = of.find(e.id);
    return found == of.end() ? kNone : found->second;
  }
  // Only elements on one of our storeys with one of our buildups can be shown.
  bool known(const Entity& e) const { return lookUp(storeyOf_, e) != kNone && lookUp(buildupOf_, e) != kNone; }

  void walls() {
    for (const char* type : {"IFCWALL", "IFCWALLSTANDARDCASE"})
      for (const Entity* e : all(type)) {
        if (!known(*e)) continue;
        const Place p = placeOf(*e);
        const std::vector<Vec2> axis = lineOf(*e, "Axis");
        const auto turned = [&](Vec2 v) {
          const Vec2 t = p.at + p.along * v.x + leftOf(p.along) * v.y;
          return Vec2{tidy(t.x), tidy(t.y)};
        };
        Wall w;
        w.id = ids_[e->id] = m_.newId();
        w.guid = textAt(*e, 0);
        w.buildup = lookUp(buildupOf_, *e), w.level = lookUp(storeyOf_, *e);
        w.start = turned(axis.front()), w.end = turned(axis.back());
        w.baseOffset = p.z;
        w.height = number(e->id, "Qto_WallBaseQuantities", "Height", 2700);
        w.flipped = flipped_.count(e->id) && flipped_.at(e->id);
        m_.walls.push_back(w);
      }
  }

  void slabs() {
    for (const Entity* e : all("IFCSLAB")) {
      if (!known(*e)) continue;
      const Place p = placeOf(*e);
      Slab s;
      s.id = ids_[e->id] = m_.newId();
      s.guid = textAt(*e, 0);
      s.buildup = lookUp(buildupOf_, *e), s.level = lookUp(storeyOf_, *e);
      s.offset = p.z;
      for (const Vec2& v : lineOf(*e, "FootPrint")) {
        const Vec2 t = p.at + p.along * v.x + leftOf(p.along) * v.y;
        s.outline.push_back({tidy(t.x), tidy(t.y)});
      }
      if (s.outline.size() > 1 && s.outline.front() == s.outline.back()) s.outline.pop_back();
      m_.slabs.push_back(s);
    }
  }

  void openings() {
    std::map<int, const Entity*> wallOfHole;
    for (const Entity* r : all("IFCRELVOIDSELEMENT")) wallOfHole[entityAt(*r, 5).id] = &entityAt(*r, 4);
    for (const Entity* r : all("IFCRELFILLSELEMENT")) {
      const Entity &hole = entityAt(*r, 4), &e = entityAt(*r, 5);
      const bool door = e.type == "IFCDOOR";
      if ((!door && e.type != "IFCWINDOW") || !wallOfHole.count(hole.id) || idOf(*wallOfHole[hole.id]) == kNone) continue;
      const Place p = placeOf(hole);
      Opening o;
      o.id = ids_[e.id] = m_.newId();
      o.guid = textAt(e, 0);
      o.wall = idOf(*wallOfHole[hole.id]);
      o.kind = door ? OpeningKind::Door : OpeningKind::Window;
      o.width = numberAt(e, 9);
      o.centre = tidy(p.at.x + o.width / 2);
      o.sill = p.z, o.head = tidy(p.z + numberAt(e, 8));
      m_.openings.push_back(o);
    }
  }

  void views() {
    const auto levelWith = [&](const std::string& guid) {
      for (const Level& l : m_.levels)
        if (l.guid == guid) return l.id;
      return kNone;
    };
    for (const Entity* e : all("IFCANNOTATION")) {
      if (textAt(*e, 4) == ifc::kPlan) {
        PlanView p;
        p.id = ids_[e->id] = m_.newId();
        p.guid = textAt(*e, 0), p.name = textAt(*e, 2), p.level = lookUp(storeyOf_, *e);
        p.scale = number(e->id, ifc::kPlan, "Scale", 50);
        p.detail = detail(e->id, ifc::kPlan);
        for (int i = 0; i < kRangeLines; ++i) {
          const std::string line = nameOf(static_cast<RangeLine>(i));
          p.range.lines[i] = {levelWith(label(e->id, ifc::kPlan, line + "Level")), number(e->id, ifc::kPlan, line + "Offset", 0)};
        }
        m_.plans.push_back(p);
      } else if (textAt(*e, 4) == ifc::kSection) {
        const auto n = [&](const char* name) { return number(e->id, ifc::kSection, name, 0); };
        SectionView s;
        s.id = ids_[e->id] = m_.newId();
        s.guid = textAt(*e, 0), s.name = textAt(*e, 2);
        s.start = {n("StartX"), n("StartY")}, s.end = {n("EndX"), n("EndY")};
        s.scale = number(e->id, ifc::kSection, "Scale", 50);
        s.detail = detail(e->id, ifc::kSection);
        m_.sections.push_back(s);
      }
    }
  }

  // Objects in the building that were not taken in: anything placed in a storey, plus types and materials of other kinds.
  std::vector<std::string> strangers() const {
    std::map<std::string, int> count;
    for (const auto& [object, storey] : storeyOf_)
      if (!ids_.count(object)) ++count[f_.entities.at(object).type];
    for (const Entity* r : all("IFCRELAGGREGATES")) {
      static const std::set<std::string> ours{"IFCSITE", "IFCBUILDING", "IFCBUILDINGSTOREY"};
      for (const Value& v : listAt(*r, 5))
        if (const Entity& part = entity(*r, v); !ours.count(part.type)) ++count[part.type];
    }
    std::vector<std::string> names;
    for (const auto& [type, n] : count) names.push_back(std::to_string(n) + " x " + type);
    return names;
  }

  const step::File& f_;
  std::map<std::string, std::vector<const Entity*>> byType_;
  std::map<int, std::map<std::string, std::map<std::string, Value>>> sets_;
  std::map<int, Id> ids_, storeyOf_, buildupOf_;   // from an entity's number to our own ids
  std::map<int, bool> flipped_;
  Model m_;
};

}  // namespace

ReadResult readIfc(std::string_view text) {
  try {
    return IfcReader(step::parse(text)).run();
  } catch (const std::exception& e) {
    ReadResult r;
    r.error = e.what();
    return r;
  }
}

}  // namespace archstruct
