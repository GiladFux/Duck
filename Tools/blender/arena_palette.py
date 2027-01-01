"""Colours of the boss arenas, shared by Tools/blender/build_arenas.py and Tools/unreal/import_arenas.py.

name: (sRGB hex, roughness, metal, glow). The meshes store the index in UV.x and the brightness in UV.y. Only add at the end.
"""
PALETTE = {
    # 5 The hall of the crow king
    "HallLight": ("8F8068", .78, 0, 0), "HallPale": ("6F6A8C", .8, 0, 0), "HallGrout": ("3A3552", .95, 0, 0),
    "HallStone": ("6A5E98", .85, 0, 0), "HallDark": ("453B6C", .85, 0, 0), "HallTrim": ("8C80B0", .7, 0, 0),
    "CrowBlack": ("17152B", .5, 0, 0), "CrowSheen": ("272D60", .38, 0, 0), "CrowEdge": ("454C92", .4, 0, 0),
    "Gold": ("E8AE3C", .32, .75, 0), "GoldDark": ("9A6420", .42, .7, 0), "Amber": ("FFB040", .5, 0, 5), "Violet": ("9B5BFF", .5, 0, 3.5),
    "Plum": ("7C2860", .85, 0, 0), "PlumDark": ("4A1740", .9, 0, 0), "SpireFar": ("4A3F78", .95, 0, 0),
    "Cloud": ("CFC6E0", .95, 0, 0), "CloudLow": ("8C80B4", .95, 0, 0),
    # 1 The shrine garden
    "CourtLight": ("CFC3A8", .85, 0, 0), "CourtPale": ("B5AC9A", .85, 0, 0), "CourtGrey": ("98948C", .85, 0, 0), "CourtGrout": ("6D6A50", .95, 0, 0),
    "Gravel": ("C9BEA2", .95, 0, 0), "Vermilion": ("D8401F", .55, 0, 0), "VermilionDark": ("96250F", .6, 0, 0), "Ink": ("2A2430", .6, 0, 0),
    "Stone": ("8E9189", .9, 0, 0), "StoneDark": ("5E635F", .9, 0, 0), "MossTop": ("7C8F3A", .95, 0, 0), "Wood": ("8A5A34", .8, 0, 0), "WoodDark": ("54341F", .85, 0, 0),
    "LeafRed": ("D9431E", .85, 0, 0), "LeafOrange": ("F08A24", .85, 0, 0), "LeafGold": ("F7C23C", .85, 0, 0), "Paper": ("FFD9A0", .6, 0, 2.2),
    "RoofTeal": ("2F5A5C", .6, 0, 0), "RoofEdge": ("4F8580", .6, 0, 0), "Plaster": ("EADFC6", .9, 0, 0), "Grass": ("93923F", .95, 0, 0), "HillFar": ("B5664A", .95, 0, 0),
    "HillFarther": ("C98F72", .95, 0, 0), "Lily": ("5C8C4A", .8, 0, 0), "LotusPink": ("F0A0B0", .7, 0, 0),
    "SunDisc": ("FF7A38", .9, 0, 2.2), "MoonDisc": ("FFF1CC", .9, 0, 2.4), "GravelLow": ("A89875", .95, 0, 0), "Trunk": ("5A3B33", .85, 0, 0), "Koi": ("F2703A", .5, 0, 0),
}
