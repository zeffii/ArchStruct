# Schedules and tags (design, not built yet)

Both read the same **properties**, so a tag and a schedule can never disagree.

## Properties

Every element has a list of them, by name:

- **Measured** from the model: `length`, `height`, `area`, `volume`, `thickness`, `level`
- **From its type:** `buildup`, and later `section` and `kg_per_m`
- **Typed in:** `mark`, `comments`, `fire_rating`, and any you add yourself for a class ("every door has a `lock_type`")

Measured ones can only be read. The rest can be changed in Properties or in a schedule.
In the file they are ordinary IFC property sets and quantities, so other programs see them too.

## Schedules

- **Pick a class:** walls, doors, windows, slabs, layers, framing, steel, or everything
- **Fields:** any properties, in any order, with your own headings
- **Computed fields:** a Python expression, such as `length / 1000 * kg_per_m`
- **Filter:** a Python condition, such as `level == "First floor" and width > 900`
- **Sort and group** by several fields, with headers, counts and totals per group and overall
- **Every item or one row per group:** where the items differ, the cell says so
- **Live both ways:** change a mark in the table and the element changes; click a row and it is selected in the plan
- Placed on sheets, and exported to CSV and Excel

## Tags

A tag points at an element and shows a label. The label is the inside of a Python f-string:

| Label | Shows |
|---|---|
| `{mark}` | D04 |
| `{width:.0f} x {height:.0f}` | 900 x 2100 |
| `{section}  L={length:.0f}` | 203x133x25 UB  L=4350 |
| `{area / 1e6:.2f} m²` | 12.35 m² |
| `{mark}{" FD" + str(fire_rating) if fire_rating else ""}` | D04 FD30 |

- **Straight from the object:** pick a property from a list and the label is written for you
- **Tag types** hold a label, text size, frame (none, box, circle, hexagon) and leader. Changing a type changes all its tags.
- **Tag all** of a class in a view; tags follow their element, and can be moved by hand
- A label that fails shows `?` and says why when pointed at, without spoiling the rest of the drawing

## Python

It is real Python, embedded in the program, so `:.0f`, `if ... else`, `round`, `", ".join(...)` and string methods all work.

Labels, filters and computed fields travel inside the project file, and a project can come from someone else. So those are
**expressions only**: no imports, files or statements. Your own scripts, run from the Python console, can do anything.

## Order

1. Properties: the list per class, your own ones, and storing them in IFC
2. Embedded Python for expressions and labels
3. Schedules
4. Tags in plans and sections
