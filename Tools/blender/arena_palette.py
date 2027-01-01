"""Colours of the boss arenas, shared by Tools/blender/build_arenas.py and Tools/unreal/import_arenas.py.

name: (sRGB hex, roughness, metal, glow). The meshes store the index in UV.x and the brightness in UV.y. Only add at the end: the index is
divided by ROOM, so that new colours leave finished meshes as they are.
"""
PALETTE = {
    # 5 The hall of the crow king
    "HallLight": ("574A68", .62, 0, 0), "HallPale": ("332B4D", .58, 0, 0), "HallGrout": ("110D1C", .8, 0, 0),
    "HallStone": ("42376A", .7, 0, 0), "HallDark": ("241D3C", .6, 0, 0), "HallTrim": ("63558C", .5, 0, 0),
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
    # 2 The frozen keep
    "BoardPale": ("A3B9C6", .8, 0, 0), "BoardEdge": ("7F9AB0", .8, 0, 0), "BoardGrout": ("2C4A68", .9, 0, 0), "KeepStone": ("7E94B4", .85, 0, 0), "KeepDark": ("4A5F88", .85, 0, 0),
    "Snow": ("DCE9F0", .95, 0, 0), "SnowShade": ("B4CCDE", .95, 0, 0), "IceBlue": ("58B4DC", .25, 0, .12), "IceGlow": ("58E6FF", .4, 0, 4.), "Navy": ("26345F", .6, 0, 0), "NavyEdge": ("3F5490", .55, 0, 0),
    "Ivory": ("C9CEDA", .7, 0, 0), "BannerRed": ("B4283C", .85, 0, 0), "PeakNear": ("6C87A8", .95, 0, 0), "PeakFar": ("93AEC8", .95, 0, 0), "Bill": ("E9A62C", .5, 0, 0), "EyeGlow": ("BFF6FF", .4, 0, 3.),
    # 4 The lava forge
    "BasaltDark": ("252228", .88, .05, 0), "BasaltMid": ("3B363F", .85, .05, 0), "BasaltLight": ("524A56", .82, .05, 0), "BasaltGrout": ("1A161C", .95, 0, 0),
    "ForgeIron": ("31343D", .42, .82, 0), "ForgeIronEdge": ("585D6B", .35, .85, 0), "ForgeBronze": ("8F5A2B", .38, .78, 0),
    "SlagDark": ("381814", .92, 0, 0), "CraterNear": ("472622", .94, 0, 0), "CraterFar": ("6B3528", .95, 0, 0),
    "EmberGrout": ("FF5E14", .55, 0, 2.2), "EmberGlow": ("FF8A1E", .4, 0, 5.2), "MoltenHot": ("FFD24C", .35, 0, 7.),
    # 5 again: the throne, its guards and the carpet
    "Blood": ("FF0A1C", .4, 0, 2.6), "Carpet": ("5A1236", .95, 0, 0), "CarpetDark": ("35091F", .95, 0, 0), "Flame": ("FF9A38", .5, 0, 6.5),
}
ROOM = 128
