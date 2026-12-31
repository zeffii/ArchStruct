# Plan

## Agreed

- **The IFC file is the project.** Anything IFC has no place for goes in property sets.
- **Every edit is a named command with undo.** The UI and Python use the same ones.
- **Drawings are live cuts through the model**, with 2D detailing stored on top. Line weights are in mm on paper.
- **Core and window are separate.** `src/core` has no UI, so tests and Python can use it alone.
- **A local origin with a survey offset**, so grid coordinates never lose precision on the graphics card.
- **UI:** conventional, Win32 style: menus, toolbar, project tree, properties, tabbed views, status bar.

| Job | Library | In use |
|---|---|---|
| Window, 3D, UI | SDL3 (GPU API), Dear ImGui (docking), FreeType | yes |
| 2D regions | Clipper2 | yes |
| IFC | our own reader and writer; IfcOpenShell checks the files, and will open other programs' files later | partly |
| Solid cuts | Manifold; OpenCASCADE for awkward imports | not yet |
| PDF underlays | PDFium | not yet |
| Python | CPython with nanobind | not yet |
| Rendering | Blender as a separate process | not yet |

## Order

1. **Model** (started)
   - [x] Levels, walls, floors, flat roofs, windows, doors; undo
   - [x] Buildups with framed layers; the buildup editor
   - [x] Layer-driven corners and T-joins
   - [x] 3D view
   - [x] IFC save, and opening our own files ([IFC.md](IFC.md))
   - [ ] Opening IFC files from Revit and others
   - [ ] Three-way joins, crossings, changing a join by hand
   - [ ] Floors and partitions that follow the walls they meet
   - [ ] Grids, beams and columns, drawing floors, pitched roofs
   - [ ] Survey offset and rotation
   - [ ] Properties, schedules and tags, with Python formulas and labels ([SCHEDULES_AND_TAGS.md](SCHEDULES_AND_TAGS.md)); CSV and Excel
2. **Sections, line weights, hatches** (started)
   - [x] Cut geometry with weights and hatches
   - [x] Level of detail per view: coarse, medium, fine
   - [x] Thin lines per view, on screen only: PDF export always uses the real weights
   - [x] View depth strip for plans, with "why is it hidden"
   - [x] View depth presets that work on any floor
   - [ ] Placing and moving sections
   - [ ] What lies beyond the cut (hidden lines)
   - [ ] Style overrides: class and material, view template, depth zone, filter, single object
   - [ ] Plan regions with their own depth lines
   - [ ] Hatch editor, reading `.pat` files (from HatchTool)
   - [ ] True-scale PDF export
   - [ ] Timber framing: plates, noggins, lintels, cripples; framing elevations; cut list
3. **2D detailing**: lines, snaps, dimensions, text, regions; Python console
4. **Structural steel**: section library, members with end offsets, marks, schedules
5. **Underlays**: PDF and SVG, scaled by two points, traced and snapped to
6. **Callouts and sheets**
7. **Blender rendering**
8. **Later**: topo import; floor and roof framing; real Windows menu bar and file dialogs

## Stand-ins to replace

The wall, floor and roof buildups in `src/core/starter_model.cpp` are typical ones, not the user's own.
