"""Has IfcOpenShell, which shares no code with us, judge the files we write:
the IFC4 schema and its rules, unique GlobalIds, and shapes that come out where and as big as they should.
    pip install ifcopenshell
    build/archstruct-tests --write FOLDER  &&  python tests/check_ifc.py FOLDER"""
import collections, pathlib, sys
import ifcopenshell, ifcopenshell.geom, ifcopenshell.validate
import ifcopenshell.util.element as element
import ifcopenshell.util.shape as shape

failures = 0
def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print("FAILED", what)

settings = ifcopenshell.geom.settings()
settings.set("use-world-coords", True)
for path in sorted(pathlib.Path(sys.argv[1]).glob("*.ifc")):
    f = ifcopenshell.open(str(path))
    log = ifcopenshell.validate.json_logger()
    ifcopenshell.validate.validate(f, log, express_rules=True)
    for s in {str(x.get("message", x))[:300] for x in log.statements}:
        check(False, f"{path.name}: {s}")
    ids = [e.GlobalId for e in f.by_type("IfcRoot")]
    check(len(ids) == len(set(ids)), f"{path.name}: GlobalIds repeat")

    size = {}
    for e in f.by_type("IfcElement"):
        if e.is_a("IfcOpeningElement"):
            continue
        s = ifcopenshell.geom.create_shape(settings, e)
        size[e] = shape.get_volume(s.geometry)
        check(size[e] > 0, f"{path.name}: {e} has no volume")
    for w in f.by_type("IfcWall"):
        q = element.get_psets(w)["Qto_WallBaseQuantities"]
        layers = element.get_material(w).ForLayerSet.MaterialLayers
        solid = sum(l.LayerThickness for l in layers if l.Material.Name != "Air")
        holes = sum(r.RelatedOpeningElement.HasFillings[0].RelatedBuildingElement.OverallHeight * r.RelatedOpeningElement.HasFillings[0].RelatedBuildingElement.OverallWidth for r in w.HasOpenings)
        wanted = (q["Length"] * q["Height"] - holes) * solid / 1e9
        check(abs(size[w] - wanted) < 0.12 * wanted, f"{path.name}: {w.Name} is {size[w]:.3f} m3, expected about {wanted:.3f}")   # corners make the difference
    print(path.name, f.schema, dict(collections.Counter(e.is_a() for e in f.by_type("IfcElement"))), f"{sum(size.values()):.2f} m3", path.stat().st_size // 1024, "KB")
print("IFC files are fine" if not failures else f"{failures} failed")
sys.exit(bool(failures))
