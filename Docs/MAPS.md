# Duck - How Our Maps Are Built, and Why

Read this before touching a stage. Code: `Source/Duck/Stage/DuckRegionWild.cpp` (invents the map of every stage), `DuckRegionPlans.cpp` (the 15 old drawings), `DuckRegion.cpp` (ground), `DuckRegionPlaces.cpp` (places), `DuckRegionRelief.cpp` (how each place lies, ravines), `DuckRegionLay.cpp` (levels, cliffs, slopes, blocks), `DuckDecks.cpp` (second floor), `DuckRegionDressing.cpp` and `DuckSceneryOpen.cpp` (scenery). Tests: `Duck.Terrain`, `Duck.HighGround`.

## What makes a map interesting
Learned from Risk of Rain 2 (Titanic Plains, Distant Roost, Abandoned Aqueduct, Scorched Acres, Rallypoint Delta, Abyssal Depths, Sundered Grove, Siren's Call).

1. **High ground is a place, not a wall.** If you can see a hill, you can stand on it, and there is often a chest on top. Rock nobody can climb is rare: a ridge that splits the map, or the rim of the world.
2. **Two ways up: a slow one for all, a fast one for the mobile.** A road winds up the back of the hill. The side facing the traveller has ledges that need a double jump or a dash. So mobility relics save time on every map.
3. **Jump pads are the third way.** They throw anyone onto a hill, an island or across a gap. They save time, they are never the only way.
4. **One sentence describes the map.** "The one with the islands", "the one with two lakes and the aqueduct". If the sentence would fit another stage too, the map is not done.
5. **Open country, few corridors.** Fights need room, and a player should choose where to go instead of following a road. Narrow places (a cave, a pass, a bridge) are special because they are few.
6. **Layers.** Something to walk over and under: ravine, land bridge, aqueduct, island on a pillar, rock shelf, roof, cave.
7. **Landmarks you can steer by**, visible from most of the map.
8. **The land as a whole has a shape.** Seen from above it is a crescent, a fork, two lands with a neck, never a disc. From one arm you look across the water to the next, and know where you have been.
9. **The land climbs, and what is climbed stays climbed.** One end, one flank or the middle of every map lies 50-90 m above the lowest place, in broad plateaus with cliffs between them, in the way of its stage. A bump that comes down again on the other side feels flat, however high it is.
10. **No level without a way.** Every level worth standing on has a slope, a pad, ledges or a bridge that leads there.
11. **Reward the detour.** All large chests and a quarter (stages 1-3) to about half (stages 4 and 5) of all chests sit on high places.

## The five stages
| # | Stage | In one sentence | What only this stage has |
|---|---|---|---|
| 1 | Gilded Highlands | Green table hills around the great tree | Many hills to climb, natural stone arches |
| 2 | Frostbound Mire | Two frozen lakes with a barrier between them, and an aqueduct above | Two wide open basins, few ways across, the high walkway |
| 3 | Moonlit Cliffs | Islands over a bottomless drop | No mainland: causeways, long pad flights, floating stepping stones |
| 4 | Ashen Caldera | Two floors: a lava field, and islands on pillars tied together by chains | A whole second map overhead |
| 5 | Obsidian Spire | A city on terraces, streets below and roofs above | Square, stairs, roofs joined by ramparts, tunnels under the houses |

## The land of each stage
**The great climb** (`FDuckRegion::RaiseHubs`, `DuckRegionLay.cpp`) sets the height of every clearing: along the roads from one end to the other, around a summit in the middle, or up one flank. If short roads would keep the land low that way, it takes another one. Clearings of about the same height share a plateau, and no road is steeper than `WildGrade`. The ground between them follows (`FitLay`).

**The form** (`FDuckRegion::Form`) adds what the ground does around that, a level up or down. Outlines, hills and roads differ from run to run, the form stays the same, so that a stage is always itself.
| # | Form of the land | One level | A plateau | Climb asked for |
|---|---|---|---|---|
| 1 | Broad green tables up to the top of the land | 11.5 m | 23 m | 80 m |
| 2 | High banks of rock and snow with winding valleys cut into them, a lake in a basin of its own | 14.3 m | 29 m | 86 m |
| 3 | Islands one above the other, their ground broken by low steps | 9.5 m | - | 70 m |
| 4 | Black terraces with craters sunk into them, one holds the lava lake | 9 m | 27 m | 81 m |
| 5 | Quarters of the city up a mountain, raised blocks with stairs in them, `DrawPlots` | - | - | 63 m |

* **Caves** (`PlaceCaves`): a road goes into the mountain and comes out 38-50 m further on, often a plateau higher. Up to 20 m wide and 12 m high, lamps along the walls, two rocks at each mouth. Three or four are asked for on a map; together with the cave blocks there are never fewer than two (`Judge`).

* **Slopes** (`CutRamps`): every level of 70 squares or more that nobody can walk to gets one where the least digging is needed. What stays out of reach is filled up (`FillBasins`).
* **Blocks** (`FBlock`): a block of rock with a cave right through it, a road's width inside. You walk through below and over the top, two paths wind up its sides. Three or four on small maps, up to two on the others.
* **Trails** (`FindTrails`): the easiest way from the start to every corner. Where it squeezes through a narrow place, nothing solid may stand on it, or a tree closes off a whole level. Wide country needs no trail.
* **Rows of isles** (stage 4) hang from a clearing higher than the ones beside them, and every isle goes on from the one before. An island no bridge came to fit is taken away again (`DropLoose`).
* **Bridges to islands** level out before the rock begins (`FlatA`, `FlatB`). A steep one would run into the rim a metre below its top.
* **Enemies on a narrow bridge** follow its middle and never dodge aside (`IsOnNarrowBridge`): aside is down. Between the last firm square and the first slab there may be no open square at all, so `Steer` looks for the way on (`Gates`) before it sends anyone back.
* **Two floors at most.** No bridge or island hangs above or below another one (`Crowded`): enemies know the ground and one floor over it. A row of stepping stones gives way to a bridge.
* **Big things in open country** (`DuckSceneryOpen.cpp`): looks for the widest gap without anything tall, puts one big thing of the stage there with a few small ones, and starts over until no gap is left. Crags, standing stones and ruins; glacier spires; crystals and obelisks; basalt and ribs; statues and fountains.

## Every run gets new maps
**Three sizes.** Large is the size of the old drawings and nothing is larger. Medium (`Breadth` .89) and small (.78) have less land but more caves, blocks and roads above each other: the headline `Warren` (many caves) is nearly always theirs. Stage 5 is small (.72) in three of ten runs. Clearings: 11 or more on large, 9 on medium, 6 on small maps. Everything that is measured against a full map (`Duck.WildMap`) is scaled by `Breadth`.

`FDuckPlan::Invent` (`DuckRegionWild.cpp`) makes up the map of every stage from the seed, in this order:
1. **Outline** (`FDuckPlan::Coast`): crescent, ribbon, elbow, two lobes, fork with three or four arms, loop around a sea or a mountain, comma, zigzag, pear, horseshoe. Turned any way, no two alike, fitted into the square of the grid. The bays are sea (or lava, or the drop) three times out of four, else rock.
2. **One big feature** (stages 1, 2 and 4): two-storey mountain, ridge with a cave, bays, gorge, hills joined by arches, ring valley, moat island or many hills. Then one or two small ones.
3. **What makes the stage itself**: 2 gets two frozen lakes and an aqueduct between two towers. 3 is islands and causeways only, with stepping stones and pad flights. 4 gets a lava lake, rows of isles on chains from its highest clearings, and pads up to them. 5 is a city: one of nine shapes on the lattice (L, U, T, cross, two quarters, H, square around a chasm, stair, Z), all crossings at first, then streets and crossings are built over until 13-16 courts are left. No dead ends.
4. **Clearings and roads**, short cuts over the bays (an arch where they are narrow, pads where they are wide), caves.
5. Several sketches are judged and the best one is built. A built map with anything cut off, a road too steep, a bridge nobody can reach, fewer than 6 high places, fewer than two caves, less than 28 m between its lowest and highest clearing or too little ground to walk on is thrown away for the next one (`IsSound`), at most 9 times.

`FDuckRegion::Inland(XY)` is how far a place lies inside the rim. **Never measure from the middle of the map**: `XY.Size()` says nothing about where the land ends. For a random place use `PickLand`, on the world builder `IsOnStage`.

`[R] OLD MAPS (TEST)` next to EMBARK plays a run on the drawings below instead, to compare. It earns no achievements.

## The old drawings
Round maps, drawn by hand. A variation moves the big pieces. It never drops the sentence above.

| Stage | 0 | 1 | 2 |
|---|---|---|---|
| 1 | **Crown Hill**: the tree on a hill in the middle, hills all round | **Long Ridge**: a ridge splits two vales. Cave through it, tree on its saddle | **Broken Shore**: sea bays between headlands, stone arches across them |
| 2 | **Twin Lakes**: a ridge between equal lakes. Cave, saddle, far pass | **High Lake**: one lake up on the mountain, the other at its foot | **Split Ice**: a gorge instead of the ridge, crossed on ice bridges |
| 3 | **Moonwell**: rings of islands around a great one | **Serpent**: one long winding chain. Pads and stones cut its bends | **Stair**: islands wind up to a summit |
| 4 | **Bowl**: a high shelf half around the crater, islands over its lava lake | **Red River**: a lava river, and a row of islands above it | **Black Crown**: a black mountain in the middle, islands in orbit |
| 5 | **Two Walls**: a high inner city inside a lower ring | **Three Terraces**: three long streets, each above the last | **Twin Keeps**: two quarters joined by one bridge street |

On top of that every seed turns and mirrors the drawing, bends it a little, picks other spots for spawn and rift, closes some ways and changes the hills.

## Places: why the ground looks as it does
`DividePlaces` cuts the land into 10 to 17 places. Each has one kind, one focal spot (`Heart`, the widest free ground in it, `Room` across) and a direction (`Tilt`, towards the road). Ground and scenery both follow it. Nothing in the open country is smaller than about 12 m, and neighbours blend over some 20 m.

| Kind | Ground |
|---|---|
| Open | Long calm swells |
| Wood | Soft rolling |
| Stone | Tilted beds of rock at the heart: walk up the back, 2-3 steps break off at the front |
| Ruin | A levelled terrace |
| Hollow | One dell, 4-7 m deep: gentle ways in, rock over it on the far side |

A place without room for its feature has only the rolling ground of its kind. The kind never depends on where the rift is.

On invented maps a place of which hardly anything can be walked on goes to its neighbours, and stages 1 and 2 always have one proper wood (`DropPlaces`). Big set pieces rarely fit between cliffs, so stony places also get small groups of rock and ruins get corners of houses (`Rubble`, `Corners`).

## Ravines and other layers (stages 1, 2 and 4)
* **Ravine** (`FRavine`): a gorge of 10-20 m by 7-10 m with a floor to walk on, a ramp at both ends, sometimes a third way out. One kind winds through the widest country between the roads (`CutRavines`), the other has a road on its floor (`SinkRoad`, never a road from the start). `RavineAt` tells floor from wall. No road crosses one: enemies on the height grid cannot see bridges.
* **Land bridge** (`EDeck::Land`): 7-10 m wide, thick, grown over. It crosses a ravine from rim to rim, spans the bays of stage 1 and ties the larger islets of stage 3 on.
* **Shelf** (`EDeck::Shelf`): rock that juts out from a hilltop, with shelter below. Up to two on a map, never with its root over a path up the side of a block.
* There is a chest place on every land bridge of a ravine, on each shelf and in each ravine.
* The lowest land of stages 1, 2 and 4 lies 4-5 m above 0, so that there is something to cut into. A ravine's floor stays above 0.

Hills have lobes, shoulders and broken ledges, but every ledge is `LedgeRise` high and overlaps the next one, and the top is level.

## Numbers to build with
What a hero can do decides every height and gap.
| | |
|---|---|
| One jump | 1.6 m up, 5.6 m far |
| Two jumps | 3.2 m up |
| Dash | about 4.8 m |
| Ledge on the fast side of a hill | 2.85 m: two jumps or a skill, never one jump (`LedgeRise`) |
| Gap between stepping stones | 7 m: a second jump or a dash |
| Slope anyone walks | up to 50 degrees |
| Headroom under a bridge | 3.3 m or more |

Colours in the plan pictures: green can be walked, brown is too steep, white is the start, red the rift, yellow the great tree, violet a cave, blue an arch over the road, cyan a jump pad and its flight, orange a bridge or island reached on foot, magenta a place for a chest, purple the floor of a ravine. The tint of the ground is the kind of place (yellow open, dark green wood, grey stone, red-brown ruin, blue-green hollow) and the black dot its heart. **A red bridge or island cannot be reached on foot: fix it.**

## Changing what gets invented
1. Outlines are in `TryCoast`, city shapes in `DrawCity`, big features in `DrawHeadline`. Units are shares of 215 m, as in the drawings. `Shore`, `Room` and `Inland` keep things off the rim.
2. Run `Duck.WildMap` with `-DuckSketch -DuckPlans` (two minutes; `-DuckChapter=N` for 24 pictures of one stage) and open `Saved/DuckQA/<run>/wild-<stage>-<n>.png`. Colour is height: green, yellow, red, violet, white at 105 m, a line every 10 m. Violet bars are caves. The report says how many maps were thrown away: more than one per map means that something fits badly.
3. Then in the game: `Duck.Terrain -DuckWild -DuckShots -DuckChapter=N`.
4. `Duck.WildMap`, `Duck.Terrain -DuckWild`, `Duck.HighGround`, `Duck.Places`, `Duck.PartyScaling` and `Duck.Traversal` must pass.
5. The same seed has to give the same map on Windows and Linux: snap every place (`Snap`), one random number per argument list, stable sorts.

## Adding or changing a drawing
1. Write its one sentence into the tables above first.
2. Draw it in `DuckRegionPlans.cpp`: clearings (`Hub`), roads (`Path`), then what makes it itself (`Zone` for ridges, seas and lakes, `AddHill`, `AddIsle`, `Span`, `Throw`). Units are shares of 215 m, heights go from 0 to 1. A new variation also needs a case in `Draw` and a higher `NumVariants`.
3. Look at it from above in two minutes, without playing: run `Duck.Terrain` with `-DuckSketch` and open `Saved/DuckQA/<run>/plan-<stage>-<variation>.png`.
4. Then in the game: `Duck.Terrain -DuckShots -DuckChapter=N`. In the editor, `Duck.LayoutVariant N` and `Duck.LayoutSeed N` pin a map.
5. `Duck.Terrain` (every place reachable, at least 6 high places, 2 pads and a cave; ravine floors walkable, headroom under bridges), `Duck.HighGround` (chests up there, pads land, enemies climb), `Duck.Scenery` and `Duck.Traversal` must pass.

Scenery (`DuckRegionDressing.cpp`) stays off hill roads, ledges, pads and their flights, bridge ends and chest places. Chests (`DuckHighlandRewards.cpp`, `PlaceHigh`) go to high places first, up to 60 % of them.
