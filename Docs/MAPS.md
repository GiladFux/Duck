# Duck - How Our Maps Are Built, and Why

Read this before touching a stage. Code: `Source/Duck/Stage/DuckRegionPlans.cpp` (the 15 drawings), `DuckRegion.cpp` (ground), `DuckRegionPlaces.cpp` (places), `DuckRegionRelief.cpp` (how each place lies, ravines), `DuckDecks.cpp` (second floor), `DuckRegionDressing.cpp` (scenery). Tests: `Duck.Terrain`, `Duck.HighGround`.

## What makes a map interesting
Learned from Risk of Rain 2 (Titanic Plains, Distant Roost, Abandoned Aqueduct, Scorched Acres, Rallypoint Delta, Abyssal Depths, Sundered Grove, Siren's Call).

1. **High ground is a place, not a wall.** If you can see a hill, you can stand on it, and there is often a chest on top. Rock nobody can climb is rare: a ridge that splits the map, or the rim of the world.
2. **Two ways up: a slow one for all, a fast one for the mobile.** A road winds up the back of the hill. The side facing the traveller has ledges that need a double jump or a dash. So mobility relics save time on every map.
3. **Jump pads are the third way.** They throw anyone onto a hill, an island or across a gap. They save time, they are never the only way.
4. **One sentence describes the map.** "The one with the islands", "the one with two lakes and the aqueduct". If the sentence would fit another stage too, the map is not done.
5. **Open country, few corridors.** Fights need room, and a player should choose where to go instead of following a road. Narrow places (a cave, a pass, a bridge) are special because they are few.
6. **Layers.** Something to walk over and under: ravine, land bridge, aqueduct, island on a pillar, rock shelf, roof, cave.
7. **Landmarks you can steer by**, visible from most of the map.
8. **Reward the detour.** All large chests and a quarter (stages 1-3) to about half (stages 4 and 5) of all chests sit on high places.

## The five stages
| # | Stage | In one sentence | What only this stage has |
|---|---|---|---|
| 1 | Gilded Highlands | Green table hills around the great tree | Many hills to climb, one cave, natural stone arches |
| 2 | Frostbound Mire | Two frozen lakes with a barrier between them, and an aqueduct above | Two wide open basins, few ways across, the high walkway |
| 3 | Moonlit Cliffs | Islands over a bottomless drop | No mainland: causeways, long pad flights, floating stepping stones |
| 4 | Ashen Caldera | Two floors: a lava field, and islands on pillars tied together by chains | A whole second map overhead |
| 5 | Obsidian Spire | A city on terraces, streets below and roofs above | Square, stairs, roofs joined by ramparts, tunnels under the houses |

## The variations
A variation moves the big pieces. It never drops the sentence above.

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

## Ravines and other layers (stages 1, 2, 4 and invented maps)
* **Ravine** (`FRavine`): a gorge of 10-20 m by 7-10 m with a floor to walk on, a ramp at both ends, sometimes a third way out. One kind winds through the widest country between the roads (`CutRavines`), the other has a road on its floor (`SinkRoad`, never a road from the start). `RavineAt` tells floor from wall. No road crosses one: enemies on the height grid cannot see bridges.
* **Land bridge** (`EDeck::Land`): 7-10 m wide, thick, grown over. It crosses a ravine from rim to rim, spans the bays of stage 1 and ties the larger islets of stage 3 on.
* **Shelf** (`EDeck::Shelf`): rock that juts out from a hilltop, with shelter below. Up to two on a map.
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

## Adding or changing a map
1. Write its one sentence into the tables above first.
2. Draw it in `DuckRegionPlans.cpp`: clearings (`Hub`), roads (`Path`), then what makes it itself (`Zone` for ridges, seas and lakes, `AddHill`, `AddIsle`, `Span`, `Throw`). Units are shares of 215 m, heights go from 0 to 1. A new variation also needs a case in `Draw` and a higher `NumVariants`.
3. Look at it from above in two minutes, without playing: run `Duck.Terrain` with `-DuckSketch` and open `Saved/DuckQA/<run>/plan-<stage>-<variation>.png`.
4. Then in the game: `Duck.Terrain -DuckShots -DuckChapter=N`. In the editor, `Duck.LayoutVariant N` and `Duck.LayoutSeed N` pin a map.
5. `Duck.Terrain` (every place reachable, at least 6 high places, 2 pads and a cave; ravine floors walkable, headroom under bridges), `Duck.HighGround` (chests up there, pads land, enemies climb), `Duck.Scenery` and `Duck.Traversal` must pass.

Scenery (`DuckRegionDressing.cpp`) stays off hill roads, ledges, pads and their flights, bridge ends and chest places. Chests (`DuckHighlandRewards.cpp`, `PlaceHigh`) go to high places first, up to 60 % of them.

## The random map test
`[R] RANDOM MAP (TEST)` next to EMBARK starts a run whose first stage is invented on the spot: `DuckRegionWild.cpp` picks one of eight big features (two-storey mountain, ridge with a cave, bays, gorge, hills joined by arches, ring valley, moat island, many hills) and builds clearings, roads and hills around it by the rules above. Later stages are the drawn ones. Such a run earns no achievements. Test: `Duck.WildMap`.
