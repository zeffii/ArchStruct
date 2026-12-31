# The project file

ArchStruct saves IFC4, and the IFC file is the whole project. Nothing is kept beside it.

| In ArchStruct | In the file |
|---|---|
| Level | `IfcBuildingStorey` with its elevation |
| Material | `IfcMaterial`; hatch, colour, cut weight and "air" in `ArchStruct_Material`; colour also as a surface style |
| Buildup | `IfcWallType` or `IfcSlabType` with an `IfcMaterialLayerSet`: thickness, function (as category) and priority |
| Setting out, framing, coarse colour | `ArchStruct_Buildup` on the type |
| Wall | `IfcWall`: placed at its start along its line, `Axis` line, one body per layer with the joins worked out, height in `Qto_WallBaseQuantities`, side in the layer set usage |
| Floor, flat roof | `IfcSlab`: `FootPrint` line and one body per layer |
| Window, door | `IfcOpeningElement` that voids the wall, filled by an `IfcWindow` or `IfcDoor` |
| View depth presets | `ArchStruct_ViewPreset1000` and up, on the project |
| Plan, section | `IfcAnnotation` with `ArchStruct_Plan` (scale, detail and the four view heights) or `ArchStruct_Section` |

- **Bodies are only for other programs.** ArchStruct reads the lines, numbers and buildups, and works the bodies out again.
- **GlobalIds never change** once an element has been saved, so other programs can follow it from one save to the next.
- **Studs and joists** are not written as members yet: others see a framed layer as solid insulation.
- **Only ArchStruct's own files open so far.** If another program added something to one, you are told what, and the next save asks for a new name.

The code is `src/core/step_file` (the text format), `ifc_write.cpp` and `ifc_read.cpp`. We read and write the format ourselves
rather than through IfcOpenShell: it is a few hundred lines, and keeps the build small. IfcOpenShell will come in when files from
other programs need opening, because their shapes need a full geometry kernel. It already checks our files: see `tests/check_ifc.py`.
