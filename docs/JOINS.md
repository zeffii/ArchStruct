# How walls join

The code is `src/core/wall_joins.cpp`; the tests are in `tests/main.cpp`.

Every layer has a **function** (structure, insulation, cavity, membrane, board, finish) and a **priority** from 0 to 100.
Where two walls overlap, their layers cross in a grid of cells, and each cell goes to one layer of one wall.

## Corner: two ends meet

1. List both walls' layers from the outside of the corner to the inside.
2. Pair layers with the same function, in order. Structure counts most, so an outer leaf finds an outer leaf and an inner leaf an inner leaf (or a stud).
3. A layer runs on until it reaches its partner. A layer without a partner runs until the next pair stops it.
4. If two layers want the same cell, the higher priority gets it.

## T-join: an end lands on the side of another wall

1. Each arriving layer pushes through the other wall's layers while its own priority is higher.
2. It always stops at the first structural layer. So blockwork passes the plaster and stops at the block.
3. The layers it passed through are cut away there.

## Drawing

Pieces of the same material are merged, so no line shows between block and block.

## Not done yet

- Three or more ends at one point: reported in the status bar and circled in the plan
- Two walls crossing in the middle
- Changing one join by hand
- Extra studs at corners and T-joins
- Wall to floor, and wall to roof
