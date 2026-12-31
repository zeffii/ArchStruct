#include "core/ifc.h"
#include "core/solids.h"
#include "core/step_file.h"
#include <ctime>
#include <map>

namespace archstruct {

std::string guidFrom(const std::string& seed) {
  uint64_t h[2] = {0xcbf29ce484222325u, 0x9e3779b97f4a7c15u};
  for (int k = 0; k < 2; ++k) {
    for (unsigned char c : seed) h[k] = (h[k] ^ c) * 0x100000001b3u;
    h[k] ^= h[k] >> 30, h[k] *= 0xbf58476d1ce4e5b9u;
    h[k] ^= h[k] >> 27, h[k] *= 0x94d049bb133111ebu;
    h[k] ^= h[k] >> 31;
  }
  constexpr char letters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_$";
  std::string guid(22, '0');
  for (size_t i = 22; i-- > 0;) {   // 128 bits, six at a time from the end; the first letter gets the last two
    guid[i] = letters[h[1] & 63];
    h[1] = h[1] >> 6 | h[0] << 58;
    h[0] >>= 6;
  }
  return guid;
}

namespace {
using namespace step;
using Values = std::vector<std::string>;
const std::string none = "$";

class IfcWriter {
 public:
  explicit IfcWriter(const Model& m) : m_(m), plan_(joinWalls(m)), building_(buildSolids(m)) {}

  std::string run(const std::string& fileName) {
    project();
    for (const Material& mat : m_.materials) material(mat);
    for (const Buildup& b : m_.buildups) buildup(b);
    for (const Wall& w : m_.walls) wall(w);
    for (const Slab& s : m_.slabs) slab(s);
    for (const Opening& o : m_.openings) opening(o);
    for (const PlanView& p : m_.plans) planView(p);
    for (const SectionView& s : m_.sections) sectionView(s);
    relations();
    const std::time_t now = std::time(nullptr);
    char date[32];
    std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%S", std::gmtime(&now));
    return w_.finish(fileName, date, "ArchStruct", "IFC4", "ViewDefinition [DesignTransferView_V1.0]");
  }

 private:
  // An element keeps the id it came with. A new one gets an id from this session and its number, the same at every save.
  template <class T> std::string guid(const T& item) const { return item.guid.empty() ? guidFrom(m_.session + "/" + std::to_string(item.id)) : item.guid; }
  std::string related(const std::string& of, const char* role) const { return text(guidFrom(of + "/" + role)); }

  int point(std::initializer_list<double> v) {
    Values c;
    for (double x : v) c.push_back(real(x));
    return w_.add("IFCCARTESIANPOINT", {list(c)});
  }
  int direction(std::initializer_list<double> v) {
    Values c;
    for (double x : v) c.push_back(real(x));
    return w_.add("IFCDIRECTION", {list(c)});
  }
  int axes(double x, double y, double z, Vec2 along = {1, 0}) {
    const bool turned = !(along == Vec2{1, 0});
    return w_.add("IFCAXIS2PLACEMENT3D", {ref(point({x, y, z})), turned ? ref(up_) : none, turned ? ref(direction({along.x, along.y, 0})) : none});
  }
  int placed(int on, double x, double y, double z, Vec2 along = {1, 0}) { return w_.add("IFCLOCALPLACEMENT", {on ? ref(on) : none, ref(axes(x, y, z, along))}); }

  int polyline(const std::vector<Vec2>& points, bool closed) {
    Values p;
    for (const Vec2& v : points) p.push_back(ref(point({v.x, v.y})));
    if (closed) p.push_back(p.front());
    return w_.add("IFCPOLYLINE", {list(p)});
  }

  // One upright solid for every separate piece of a region, holes included, coloured as its material.
  void extrude(const Region& region, double bottom, double top, Id mat, Values& items) {
    for (size_t i = 0; i < region.size(); ++i) {
      if (Clipper2Lib::Area(region[i]) <= 0) continue;   // a hole: taken along by the piece around it
      const auto curve = [&](const Clipper2Lib::PathD& path) {
        std::vector<Vec2> points;
        for (const auto& p : path) points.push_back({p.x, p.y});
        return ref(polyline(points, true));
      };
      Values holes;
      for (const auto& path : region)
        if (Clipper2Lib::Area(path) < 0 && Clipper2Lib::PointInPolygon(path[0], region[i]) != Clipper2Lib::PointInPolygonResult::IsOutside) holes.push_back(curve(path));
      const int profile = holes.empty() ? w_.add("IFCARBITRARYCLOSEDPROFILEDEF", {".AREA.", none, curve(region[i])})
                                        : w_.add("IFCARBITRARYPROFILEDEFWITHVOIDS", {".AREA.", none, curve(region[i]), list(holes)});
      const int solid = w_.add("IFCEXTRUDEDAREASOLID", {ref(profile), ref(axes(0, 0, bottom)), ref(up_), real(top - bottom)});
      if (styles_.count(mat)) w_.add("IFCSTYLEDITEM", {ref(solid), list({ref(styles_[mat])}), none});
      items.push_back(ref(solid));
    }
  }

  std::string shape(const Values& body, const char* lineName, int lineContext, int line) {
    Values parts;
    if (line) parts.push_back(ref(w_.add("IFCSHAPEREPRESENTATION", {ref(lineContext), text(lineName), text("Curve2D"), list({ref(line)})})));
    if (!body.empty()) parts.push_back(ref(w_.add("IFCSHAPEREPRESENTATION", {ref(body_), text("Body"), text("SweptSolid"), list(body)})));
    return parts.empty() ? none : ref(w_.add("IFCPRODUCTDEFINITIONSHAPE", {none, none, list(parts)}));
  }

  std::string property(const std::string& name, const char* type, const std::string& value) {
    return ref(w_.add("IFCPROPERTYSINGLEVALUE", {text(name), none, std::string(type) + "(" + value + ")", none}));
  }
  std::string label(const std::string& name, const std::string& v) { return property(name, "IFCLABEL", text(v)); }
  std::string mm(const std::string& name, double v) { return property(name, "IFCLENGTHMEASURE", real(v)); }
  std::string number(const std::string& name, double v) { return property(name, "IFCREAL", real(v)); }
  std::string yes(const std::string& name, bool v) { return property(name, "IFCBOOLEAN", v ? ".T." : ".F."); }
  int properties(const std::string& owner, const char* name, const Values& values) {
    return w_.add("IFCPROPERTYSET", {related(owner, name), none, text(name), none, list(values)});
  }
  void define(const std::string& owner, int object, int set, const char* role) {
    w_.add("IFCRELDEFINESBYPROPERTIES", {related(owner, role), none, none, none, list({ref(object)}), ref(set)});
  }
  void quantities(const std::string& owner, int object, const char* name, const std::vector<std::pair<const char*, double>>& lengths) {
    Values q;
    for (const auto& [n, v] : lengths) q.push_back(ref(w_.add("IFCQUANTITYLENGTH", {text(n), none, none, real(v), none})));
    define(owner, object, w_.add("IFCELEMENTQUANTITY", {related(owner, name), none, text(name), none, none, list(q)}), "quantities");
  }

  void project() {
    up_ = direction({0, 0, 1});
    const Values units{ref(w_.add("IFCSIUNIT", {"*", ".LENGTHUNIT.", ".MILLI.", ".METRE."})), ref(w_.add("IFCSIUNIT", {"*", ".AREAUNIT.", none, ".SQUARE_METRE."})),
                       ref(w_.add("IFCSIUNIT", {"*", ".VOLUMEUNIT.", none, ".CUBIC_METRE."})), ref(w_.add("IFCSIUNIT", {"*", ".PLANEANGLEUNIT.", none, ".RADIAN."}))};
    const int world = w_.add("IFCGEOMETRICREPRESENTATIONCONTEXT", {none, text("Model"), "3", real(1e-3), ref(axes(0, 0, 0)), none});
    const auto context = [&](const char* name, const char* view) {
      return w_.add("IFCGEOMETRICREPRESENTATIONSUBCONTEXT", {text(name), text("Model"), "*", "*", "*", "*", ref(world), none, view, none});
    };
    body_ = context("Body", ".MODEL_VIEW."), axis_ = context("Axis", ".GRAPH_VIEW."), foot_ = context("FootPrint", ".PLAN_VIEW.");
    const std::string g = m_.guid.empty() ? guidFrom(m_.session) : m_.guid;
    const int p = w_.add("IFCPROJECT", {text(g), none, text(m_.name), none, none, none, none, list({ref(world)}), ref(w_.add("IFCUNITASSIGNMENT", {list(units)}))});
    define(g, p, properties(g, ifc::kProject, {property("Format", "IFCINTEGER", "1")}), "properties");
    for (size_t i = 0; i < m_.presets.size(); ++i) {
      const std::string set = ifc::kPreset + std::to_string(1000 + i);   // so that sorting by name keeps the order
      Values v{label("Name", m_.presets[i].name)};
      for (int k = 0; k < kRangeLines; ++k) {
        const std::string line = nameOf(static_cast<RangeLine>(k));
        v.push_back(label(line + "From", ifc::kFrom[static_cast<int>(m_.presets[i].lines[k].from)]));
        v.push_back(mm(line + "Offset", m_.presets[i].lines[k].offset));
      }
      define(g, p, properties(g, set.c_str(), v), (set + "/properties").c_str());
    }
    const int sitePlace = placed(0, 0, 0, 0), buildingPlace = placed(sitePlace, 0, 0, 0);
    const int site = w_.add("IFCSITE", {related(g, "site"), none, text("Site"), none, none, ref(sitePlace), none, none, ".ELEMENT.", none, none, none, none, none});
    const int building = w_.add("IFCBUILDING", {related(g, "building"), none, text("Building"), none, none, ref(buildingPlace), none, none, ".ELEMENT.", none, none, none});
    Values storeys;
    for (const Level& l : m_.levels) {
      storeyPlace_[l.id] = placed(buildingPlace, 0, 0, l.height);
      storey_[l.id] = w_.add("IFCBUILDINGSTOREY", {text(guid(l)), none, text(l.name), none, none, ref(storeyPlace_[l.id]), none, none, ".ELEMENT.", real(l.height)});
      storeys.push_back(ref(storey_[l.id]));
    }
    const auto within = [&](const char* role, int whole, const Values& parts) {
      if (!parts.empty()) w_.add("IFCRELAGGREGATES", {related(g, role), none, none, none, ref(whole), list(parts)});
    };
    within("sites", p, {ref(site)});
    within("buildings", site, {ref(building)});
    within("storeys", building, storeys);
  }

  void addColour(Colour c, Values& to) {
    for (const auto& [name, v] : {std::pair{"Red", c.r}, std::pair{"Green", c.g}, std::pair{"Blue", c.b}}) to.push_back(property(name, "IFCINTEGER", std::to_string(v)));
  }

  void material(const Material& x) {
    const int id = material_[x.id] = w_.add("IFCMATERIAL", {text(x.name), none, none});
    Values values{label("Hatch", ifc::kHatches[static_cast<int>(x.cutHatch)]), number("CutLineWeight", x.cutWeight), yes("Air", x.air)};
    addColour(x.colour, values);
    w_.add("IFCMATERIALPROPERTIES", {text(ifc::kMaterial), none, list(values), ref(id)});
    const int rgb = w_.add("IFCCOLOURRGB", {none, real(x.colour.r / 255.0), real(x.colour.g / 255.0), real(x.colour.b / 255.0)});
    const int shading = w_.add("IFCSURFACESTYLESHADING", {ref(rgb), real(x.name == "Glass" ? 0.6 : 0)});
    styles_[x.id] = w_.add("IFCSURFACESTYLE", {text(x.name), ".BOTH.", list({ref(shading)})});
  }

  void buildup(const Buildup& b) {
    const std::string g = guid(b);
    Values layers, extra{mm("SettingOut", b.settingOut)};
    addColour(b.colour, extra);
    for (size_t i = 0; i < b.layers.size(); ++i) {
      const Layer& l = b.layers[i];
      const Material* material = find(m_.materials, l.material);
      layers.push_back(ref(w_.add("IFCMATERIALLAYER", {material ? ref(material_[l.material]) : none, real(l.thickness), material && material->air ? ".U." : ".F.", text(material ? material->name : ""),
                                                       none, text(ifc::kFunctions[static_cast<int>(l.function)]), std::to_string(l.priority)})));
      if (l.framing) {
        const std::string name = "Layer" + std::to_string(i + 1) + "Framing";
        const Material* member = find(m_.materials, l.framing->material);
        extra.push_back(label(name + "Material", member ? member->name : ""));
        extra.push_back(mm(name + "Width", l.framing->width));
        extra.push_back(mm(name + "Spacing", l.framing->spacing));
      }
    }
    layerSet_[b.id] = w_.add("IFCMATERIALLAYERSET", {list(layers), text(b.name), none});
    const std::string sets = list({ref(properties(g, ifc::kBuildup, extra))});
    const bool wall = b.kind == BuildupKind::Wall;
    type_[b.id] = w_.add(wall ? "IFCWALLTYPE" : "IFCSLABTYPE",
                         {text(g), none, text(b.name), none, none, sets, none, none, none, wall ? ".SOLIDWALL." : b.kind == BuildupKind::Roof ? ".ROOF." : ".FLOOR."});
    w_.add("IFCRELASSOCIATESMATERIAL", {related(g, "layers"), none, none, none, list({ref(type_[b.id])}), ref(layerSet_[b.id])});
  }

  // Ties an element to its storey and its buildup. `sense` is the side the layers are on, counted from the first face.
  void belong(const std::string& g, int object, Id level, Id buildup, const char* axis, const char* sense, double offset) {
    inStorey_[level].push_back(ref(object));
    ofType_[buildup].push_back(ref(object));
    const int usage = w_.add("IFCMATERIALLAYERSETUSAGE", {ref(layerSet_[buildup]), axis, sense, real(offset), none});
    w_.add("IFCRELASSOCIATESMATERIAL", {related(g, "layers"), none, none, none, list({ref(object)}), ref(usage)});
  }

  void wall(const Wall& w) {
    const Buildup* b = find(m_.buildups, w.buildup);
    if (!b || !storey_.count(w.level)) return;
    const std::string g = guid(w);
    const Vec2 along = normalised(w.end - w.start), left = leftOf(along);
    const double len = length(w.end - w.start);
    wallPlace_[w.id] = placed(storeyPlace_[w.level], w.start.x, w.start.y, w.baseOffset, along);
    Values items;
    for (const LayerRun& run : plan_.runs) {
      if (run.wall != w.id) continue;
      const Layer& l = b->layers[static_cast<size_t>(run.layer)];
      const Material* material = find(m_.materials, l.material);
      if ((material && material->air) || run.region.empty()) continue;
      Region local = run.region;   // from the project's axes to the wall's own
      for (auto& path : local)
        for (auto& p : path) {
          const Vec2 d = Vec2{p.x, p.y} - w.start;
          p.x = std::round(dot(d, along) * 1e4) / 1e4, p.y = std::round(dot(d, left) * 1e4) / 1e4;
        }
      extrude(local, 0, w.height, l.material, items);
    }
    const std::string body = shape(items, "Axis", axis_, polyline({{0, 0}, {len, 0}}, false));
    const int id = wall_[w.id] = w_.add("IFCWALL", {text(g), none, text(b->name), none, none, ref(wallPlace_[w.id]), body, none, ".SOLIDWALL."});
    quantities(g, id, "Qto_WallBaseQuantities", {{"Length", len}, {"Width", b->thickness()}, {"Height", w.height}});
    belong(g, id, w.level, w.buildup, ".AXIS2.", w.flipped ? ".POSITIVE." : ".NEGATIVE.", w.flipped ? -b->settingOut : b->settingOut);
  }

  void slab(const Slab& s) {
    const Buildup* b = find(m_.buildups, s.buildup);
    if (!b || !storey_.count(s.level)) return;
    const std::string g = guid(s);
    const double plane = heightOf(m_, s.level) + s.offset;
    Values items;
    for (const Solid& x : building_.solids)
      if (x.element == s.id) extrude(x.region, x.bottom - plane, x.top - plane, x.material, items);
    const std::string body = shape(items, "FootPrint", foot_, polyline(s.outline, true));
    const int id = w_.add("IFCSLAB", {text(g), none, text(b->name), none, none, ref(placed(storeyPlace_[s.level], 0, 0, s.offset)), body, none,
                                      b->kind == BuildupKind::Roof ? ".ROOF." : ".FLOOR."});
    belong(g, id, s.level, s.buildup, ".AXIS3.", ".NEGATIVE.", b->settingOut);
  }

  void opening(const Opening& o) {
    const Wall* w = find(m_.walls, o.wall);
    const Buildup* b = w ? find(m_.buildups, w->buildup) : nullptr;
    if (!b || !wall_.count(o.wall)) return;
    const std::string g = guid(o);
    const Vec2 along = normalised(w->end - w->start), left = leftOf(along);
    const double from = o.centre - o.width / 2, height = o.head - o.sill;
    double lo = b->settingOut - b->thickness(), hi = b->settingOut;
    if (w->flipped) std::swap(lo, hi), lo = -lo, hi = -hi;
    const int place = placed(wallPlace_[o.wall], from, 0, o.sill);
    Values box;
    extrude(polygon({{0, lo - 10}, {o.width, lo - 10}, {o.width, hi + 10}, {0, hi + 10}}), 0, height, kNone, box);
    const int hole = w_.add("IFCOPENINGELEMENT", {related(g, "opening"), none, text("Opening"), none, none, ref(place), shape(box, "", 0, 0), none, ".OPENING."});
    w_.add("IFCRELVOIDSELEMENT", {related(g, "voids"), none, none, none, ref(wall_[o.wall]), ref(hole)});

    const Vec2 corner = w->start + along * from;
    const double sill = wallBase(m_, *w) + o.sill;
    Values items;
    for (const Solid& x : building_.solids) {
      if (x.element != o.id) continue;
      Region local = x.region;
      for (auto& path : local)
        for (auto& p : path) {
          const Vec2 d = Vec2{p.x, p.y} - corner;
          p.x = std::round(dot(d, along) * 1e4) / 1e4, p.y = std::round(dot(d, left) * 1e4) / 1e4;
        }
      extrude(local, x.bottom - sill, x.top - sill, x.material, items);
    }
    const bool door = o.kind == OpeningKind::Door;
    const int id = w_.add(door ? "IFCDOOR" : "IFCWINDOW", {text(g), none, text(door ? "Door" : "Window"), none, none, ref(placed(place, 0, 0, 0)), shape(items, "", 0, 0), none,
                                                           real(height), real(o.width), door ? ".DOOR." : ".WINDOW.", door ? ".SINGLE_SWING_LEFT." : ".SINGLE_PANEL.", none});
    w_.add("IFCRELFILLSELEMENT", {related(g, "fills"), none, none, none, ref(hole), ref(id)});
    inStorey_[w->level].push_back(ref(id));
  }

  // Views are annotations: IFC has no drawing entity, and this is where others look for them too.
  void view(const std::string& g, const std::string& name, const char* set, Id level, const Values& values) {
    const int id = w_.add("IFCANNOTATION", {text(g), none, text(name), none, text(set), none, none});
    define(g, id, properties(g, set, values), "properties");
    if (storey_.count(level)) inStorey_[level].push_back(ref(id));
    else if (!m_.levels.empty()) inStorey_[m_.levels.front().id].push_back(ref(id));
  }
  void planView(const PlanView& p) {
    Values v{number("Scale", p.scale), label("Detail", ifc::kDetails[static_cast<int>(p.detail)])};
    for (int i = 0; i < kRangeLines; ++i) {
      const std::string line = nameOf(static_cast<RangeLine>(i));
      const Level* level = find(m_.levels, p.range.lines[i].level);
      v.push_back(label(line + "Level", level ? guid(*level) : ""));   // the storey's GlobalId
      v.push_back(mm(line + "Offset", p.range.lines[i].offset));
    }
    view(guid(p), p.name, ifc::kPlan, p.level, v);
  }
  void sectionView(const SectionView& s) {
    view(guid(s), s.name, ifc::kSection, kNone, {number("Scale", s.scale), label("Detail", ifc::kDetails[static_cast<int>(s.detail)]), mm("StartX", s.start.x), mm("StartY", s.start.y), mm("EndX", s.end.x), mm("EndY", s.end.y)});
  }

  void relations() {
    for (const Level& l : m_.levels)
      if (!inStorey_[l.id].empty())
        w_.add("IFCRELCONTAINEDINSPATIALSTRUCTURE", {related(guid(l), "contents"), none, none, none, list(inStorey_[l.id]), ref(storey_[l.id])});
    for (const Buildup& b : m_.buildups)
      if (!ofType_[b.id].empty()) w_.add("IFCRELDEFINESBYTYPE", {related(guid(b), "occurrences"), none, none, none, list(ofType_[b.id]), ref(type_[b.id])});
  }

  const Model& m_;
  const WallPlan plan_;
  const Building building_;
  Writer w_;
  int up_ = 0, body_ = 0, axis_ = 0, foot_ = 0;
  std::map<Id, int> material_, styles_, layerSet_, type_, storey_, storeyPlace_, wall_, wallPlace_;
  std::map<Id, Values> inStorey_, ofType_;
};

}  // namespace

std::string writeIfc(const Model& m, const std::string& fileName) { return IfcWriter(m).run(fileName); }

}  // namespace archstruct
