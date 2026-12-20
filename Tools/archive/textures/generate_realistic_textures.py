"""
Procedural Realistic UI & Seamless Tileable PBR Texture Generator for Duck (UE 5.9).

Generates:
  UI Textures (AssetsStaging/Textures/UI/):
    - T_UI_ObsidianPanelBg.png (1024x1024 RGBA)
    - T_UI_SlotSocket.png      (512x512 RGBA)

  Seamless Tileable 1024x1024 PBR Textures (AssetsStaging/Textures/PBR/):
    - T_PBR_Stone_Albedo.png, T_PBR_Stone_Normal.png, T_PBR_Stone_Roughness.png
    - T_PBR_Grass_Albedo.png, T_PBR_Grass_Normal.png, T_PBR_Grass_Roughness.png
    - T_PBR_Metal_Albedo.png, T_PBR_Metal_Normal.png, T_PBR_Metal_Roughness.png

Run via Python with NumPy (or Blender's bundled Python):
    /home/gilad/.local/bin/blender --background --python Tools/textures/generate_realistic_textures.py
"""
import math
import os
import struct
import zlib
import numpy as np

try:
    from PIL import Image
    HAS_PIL = True
except ImportError:
    HAS_PIL = False

PROJECT_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
UI_OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Textures", "UI")
PBR_OUT_DIR = os.path.join(PROJECT_ROOT, "AssetsStaging", "Textures", "PBR")
os.makedirs(UI_OUT_DIR, exist_ok=True)
os.makedirs(PBR_OUT_DIR, exist_ok=True)


# ---------------------------------------------------------------------------
# PNG Writer (PIL if available, else exact zero-dependency zlib PNG writer)
# ---------------------------------------------------------------------------

def save_png(path: str, arr_u8: np.ndarray) -> None:
    """Save HxWx3 (RGB) or HxWx4 (RGBA) uint8 array to PNG."""
    assert arr_u8.dtype == np.uint8
    h, w, c = arr_u8.shape
    assert c in (3, 4), f"Expected 3 or 4 channels, got {c}"
    if HAS_PIL:
        mode = "RGBA" if c == 4 else "RGB"
        Image.fromarray(arr_u8, mode=mode).save(path, format="PNG", compress_level=6)
        return

    # Pure-Python PNG encoder with filter type 0 (None) per scanline
    color_type = 6 if c == 4 else 2

    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, color_type, 0, 0, 0)
    # Prepend filter byte 0 to each row
    raw_rows = np.concatenate(
        [np.zeros((h, 1), dtype=np.uint8), arr_u8.reshape(h, w * c)], axis=1
    ).tobytes()
    idat = zlib.compress(raw_rows, level=6)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", ihdr))
        f.write(chunk(b"IDAT", idat))
        f.write(chunk(b"IEND", b""))


def to_u8(arr: np.ndarray) -> np.ndarray:
    return np.clip(np.rint(arr * 255.0), 0, 255).astype(np.uint8)


# ---------------------------------------------------------------------------
# Mathematically Seamless Periodic Noise & Voronoi Primitives
# ---------------------------------------------------------------------------

def _fade(t: np.ndarray) -> np.ndarray:
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def periodic_value_noise(u: np.ndarray, v: np.ndarray, period_x: int, period_y: int, rng: np.random.Generator) -> np.ndarray:
    """Exact tileable 2D value noise on u, v in [0, 1) with integer periods."""
    grid = rng.random((period_y, period_x), dtype=np.float32)
    x = (u % 1.0) * period_x
    y = (v % 1.0) * period_y
    x0 = np.floor(x).astype(np.int32) % period_x
    y0 = np.floor(y).astype(np.int32) % period_y
    x1 = (x0 + 1) % period_x
    y1 = (y0 + 1) % period_y
    fx = _fade(x - np.floor(x))
    fy = _fade(y - np.floor(y))

    c00 = grid[y0, x0]
    c10 = grid[y0, x1]
    c01 = grid[y1, x0]
    c11 = grid[y1, x1]

    nx0 = c00 * (1.0 - fx) + c10 * fx
    nx1 = c01 * (1.0 - fx) + c11 * fx
    return (nx0 * (1.0 - fy) + nx1 * fy).astype(np.float32)


def periodic_fbm(
    u: np.ndarray,
    v: np.ndarray,
    base_px: int,
    base_py: int,
    octaves: int,
    rng: np.random.Generator,
    lacunarity: int = 2,
    gain: float = 0.5,
) -> np.ndarray:
    """Exact tileable multi-octave FBM normalized to [0, 1]."""
    total = np.zeros_like(u, dtype=np.float32)
    amp = 1.0
    norm = 0.0
    px, py = base_px, base_py
    for _ in range(octaves):
        total += amp * periodic_value_noise(u, v, px, py, rng)
        norm += amp
        amp *= gain
        px *= lacunarity
        py *= lacunarity
    return total / norm


def periodic_ridged_fbm(
    u: np.ndarray,
    v: np.ndarray,
    base_px: int,
    base_py: int,
    octaves: int,
    rng: np.random.Generator,
    gain: float = 0.52,
) -> np.ndarray:
    """Exact tileable ridged multifractal noise normalized to [0, 1]."""
    total = np.zeros_like(u, dtype=np.float32)
    amp = 1.0
    norm = 0.0
    px, py = base_px, base_py
    for _ in range(octaves):
        n = periodic_value_noise(u, v, px, py, rng)
        ridge = 1.0 - np.abs(n * 2.0 - 1.0)
        total += amp * (ridge * ridge)
        norm += amp
        amp *= gain
        px *= 2
        py *= 2
    return total / norm


def periodic_voronoi(
    u: np.ndarray,
    v: np.ndarray,
    cells_x: int,
    cells_y: int,
    rng: np.random.Generator,
    jitter: float = 0.85,
):
    """
    Exact toroidal/periodic Voronoi distance fields on [0, 1) x [0, 1).
    Returns: (f1, f2, edge_dist = f2 - f1, cell_id in [0, 1])
    """
    pts_x = (np.arange(cells_x, dtype=np.float32)[None, :] + 0.5 + (rng.random((cells_y, cells_x), dtype=np.float32) - 0.5) * jitter) % cells_x
    pts_y = (np.arange(cells_y, dtype=np.float32)[:, None] + 0.5 + (rng.random((cells_y, cells_x), dtype=np.float32) - 0.5) * jitter) % cells_y
    cell_val = rng.random((cells_y, cells_x), dtype=np.float32)

    gx = (u % 1.0) * cells_x
    gy = (v % 1.0) * cells_y
    ix = np.floor(gx).astype(np.int32) % cells_x
    iy = np.floor(gy).astype(np.int32) % cells_y

    f1 = np.full_like(u, 1e6, dtype=np.float32)
    f2 = np.full_like(u, 1e6, dtype=np.float32)
    best_val = np.zeros_like(u, dtype=np.float32)

    for dy in (-1, 0, 1):
        ny = (iy + dy) % cells_y
        for dx in (-1, 0, 1):
            nx = (ix + dx) % cells_x
            px = pts_x[ny, nx]
            py = pts_y[ny, nx]

            # Shortest wrapped displacement in cell units
            ddx = px - gx
            ddx -= np.round(ddx / cells_x) * cells_x
            ddy = py - gy
            ddy -= np.round(ddy / cells_y) * cells_y

            dist = np.sqrt(ddx * ddx + ddy * ddy + 1e-12)

            closer_1 = dist < f1
            closer_2 = (~closer_1) & (dist < f2)

            f2 = np.where(closer_1, f1, np.where(closer_2, dist, f2))
            f1 = np.where(closer_1, dist, f1)
            best_val = np.where(closer_1, cell_val[ny, nx], best_val)

    edge = np.clip(f2 - f1, 0.0, 2.0)
    return f1, f2, edge, best_val


def height_to_normal_periodic(height: np.ndarray, strength: float = 4.0) -> np.ndarray:
    """
    Convert a periodic heightmap [0, 1] into a seamless UE5 DirectX tangent-space normal map.
    Neutral flat normal = (128, 128, 255).
    Uses periodic Scharr 3x3 filter for crisp, rotationally symmetric gradients.
    """
    h = height.astype(np.float32)
    # Periodic Scharr kernel
    tl = np.roll(np.roll(h, 1, axis=0), 1, axis=1)
    tc = np.roll(h, 1, axis=0)
    tr = np.roll(np.roll(h, 1, axis=0), -1, axis=1)
    ml = np.roll(h, 1, axis=1)
    mr = np.roll(h, -1, axis=1)
    bl = np.roll(np.roll(h, -1, axis=0), 1, axis=1)
    bc = np.roll(h, -1, axis=0)
    br = np.roll(np.roll(h, -1, axis=0), -1, axis=1)

    dx = ((3.0 * tr + 10.0 * mr + 3.0 * br) - (3.0 * tl + 10.0 * ml + 3.0 * bl)) / 32.0
    dy = ((3.0 * bl + 10.0 * bc + 3.0 * br) - (3.0 * tl + 10.0 * tc + 3.0 * tr)) / 32.0

    # UE5 DirectX normal convention: +X = Right (R), +Y = Down (G), +Z = Out (B)
    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(nx, dtype=np.float32)

    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-12)
    nx *= inv_len
    ny *= inv_len
    nz *= inv_len

    out = np.empty((h.shape[0], h.shape[1], 3), dtype=np.float32)
    out[..., 0] = nx * 0.5 + 0.5
    out[..., 1] = ny * 0.5 + 0.5
    out[..., 2] = nz * 0.5 + 0.5
    return to_u8(out)


def height_to_normal_clamped(height: np.ndarray, strength: float = 4.0) -> np.ndarray:
    """Non-periodic normal computation for bounded UI elements (clamped border)."""
    h = np.pad(height.astype(np.float32), 1, mode="edge")
    dx = (
        (3.0 * h[:-2, 2:] + 10.0 * h[1:-1, 2:] + 3.0 * h[2:, 2:])
        - (3.0 * h[:-2, :-2] + 10.0 * h[1:-1, :-2] + 3.0 * h[2:, :-2])
    ) / 32.0
    dy = (
        (3.0 * h[2:, :-2] + 10.0 * h[2:, 1:-1] + 3.0 * h[2:, 2:])
        - (3.0 * h[:-2, :-2] + 10.0 * h[:-2, 1:-1] + 3.0 * h[:-2, 2:])
    ) / 32.0

    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(nx, dtype=np.float32)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-12)
    return nx * inv_len, ny * inv_len, nz * inv_len


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0 + 1e-12), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def make_uv(size: int):
    lin = np.linspace(0.0, 1.0, size, endpoint=False, dtype=np.float32)
    return np.meshgrid(lin, lin)


# ---------------------------------------------------------------------------
# UI Texture 1: T_UI_ObsidianPanelBg.png (1024x1024 RGBA)
# ---------------------------------------------------------------------------

def generate_ui_obsidian_panel_bg() -> str:
    size = 1024
    rng = np.random.default_rng(4201)
    u, v = make_uv(size)

    # 1. Multi-octave volcanic obsidian / hammered charcoal mottled variation
    warp_x = (periodic_fbm(u, v, 4, 4, 3, rng) - 0.5) * 0.06
    warp_y = (periodic_fbm(u, v, 4, 4, 3, rng) - 0.5) * 0.06
    mottle_macro = periodic_fbm(u + warp_x, v + warp_y, 3, 3, 5, rng, gain=0.55)
    mottle_fine = periodic_fbm(u, v, 16, 16, 4, rng, gain=0.52)

    # 2. Subtle forged hammered-iron dimples (soft Voronoi facets)
    f1_a, _, edge_a, _ = periodic_voronoi(u + warp_x * 0.4, v + warp_y * 0.4, 14, 14, rng, jitter=0.9)
    f1_b, _, _, _ = periodic_voronoi(u, v, 28, 28, rng, jitter=0.85)
    hammer_h = 0.65 * np.clip(f1_a, 0.0, 1.0) ** 1.4 + 0.35 * np.clip(f1_b, 0.0, 1.0) ** 1.5
    hammer_h = hammer_h * 0.55 + mottle_fine * 0.45

    # Directional lighting on subtle hammered relief
    nx, ny, nz = height_to_normal_clamped(hammer_h, strength=1.8)
    lx, ly, lz = -0.55, -0.68, 0.48
    ndotl = np.clip(nx * lx + ny * ly + nz * lz, 0.0, 1.0)

    # 3. Fine directional brushed-steel micro-grain (slight -5 deg diagonal)
    ang = math.radians(-5.0)
    bu = u * math.cos(ang) - v * math.sin(ang)
    bv = u * math.sin(ang) + v * math.cos(ang)
    brush_fine = periodic_fbm(bu, bv, 6, 180, 3, rng, gain=0.5)
    brush_ultra = periodic_value_noise(bu, bv, 16, 384, rng)
    brush = (brush_fine * 0.65 + brush_ultra * 0.35) - 0.5

    # Subtle micro-scratches across dark gunmetal
    scratch_layer = np.zeros((size, size), dtype=np.float32)
    yy, xx = np.mgrid[0:size, 0:size].astype(np.float32)
    for _ in range(36):
        cx = rng.uniform(0.05, 0.95) * size
        cy = rng.uniform(0.05, 0.95) * size
        s_ang = math.radians(rng.uniform(-16.0, 10.0))
        length = rng.uniform(60.0, 260.0)
        width = rng.uniform(0.7, 1.6)
        dx = xx - cx
        dy = yy - cy
        along = dx * math.cos(s_ang) + dy * math.sin(s_ang)
        perp = -dx * math.sin(s_ang) + dy * math.cos(s_ang)
        mask = np.exp(-(perp * perp) / (2.0 * width * width)) * smoothstep(length * 0.5, length * 0.12, np.abs(along))
        scratch_layer += mask * rng.uniform(0.08, 0.22)
    scratch_layer = np.clip(scratch_layer, 0.0, 0.35)

    # 4. Soft warm-lit radial studio sheen near upper-center (cx=0.50, cy=0.26)
    dist_sheen = np.sqrt(((u - 0.50) / 0.56) ** 2 + ((v - 0.26) / 0.44) ** 2)
    warm_sheen = np.exp(-dist_sheen * dist_sheen * 1.95)

    # 5. Deep dark vignette toward all 4 edges + crisp inner shadow frame
    dx_edge = np.minimum(u, 1.0 - u)
    dy_edge = np.minimum(v, 1.0 - v)
    edge_min = np.minimum(dx_edge, dy_edge)
    frame_vignette = smoothstep(0.0, 0.14, edge_min) * 0.48 + 0.52
    radial_vig = np.clip(1.0 - 0.58 * (((u - 0.5) * 1.45) ** 2 + ((v - 0.52) * 1.45) ** 2), 0.38, 1.0)
    vignette = frame_vignette * radial_vig

    # 6. Compose rich obsidian/gunmetal RGB (target average RGB ~16..24!)
    # Base volcanic obsidian cool charcoal (in 0..255 units)
    base_r = 16.5 + (mottle_macro - 0.5) * 8.5 + (mottle_fine - 0.5) * 4.0
    base_g = 17.8 + (mottle_macro - 0.5) * 8.5 + (mottle_fine - 0.5) * 4.2
    base_b = 21.8 + (mottle_macro - 0.5) * 10.0 + (mottle_fine - 0.5) * 4.8

    # Subtle mineral warm/cool color shift
    warm_patch = smoothstep(0.42, 0.78, periodic_fbm(u + 0.31, v + 0.17, 3, 3, 3, rng))
    base_r += warm_patch * 3.2
    base_g += warm_patch * 1.8
    base_b -= warm_patch * 1.5

    # Hammered relief modulation + subtle ridge glint
    relief_mod = 0.84 + 0.32 * ndotl
    crevice_ao = 0.90 + 0.10 * smoothstep(0.0, 0.12, edge_a)

    # Brushed steel grain + micro-scratches
    grain_r = brush * 6.5 + scratch_layer * 11.0
    grain_g = brush * 6.8 + scratch_layer * 11.5
    grain_b = brush * 7.6 + scratch_layer * 13.0

    # Warm-lit studio sheen near upper center (brushed obsidian specular)
    sheen_spec = warm_sheen * (0.72 + 0.55 * ndotl + brush * 0.45)
    r = (base_r * relief_mod * crevice_ao + grain_r + sheen_spec * 13.5) * vignette
    g = (base_g * relief_mod * crevice_ao + grain_g + sheen_spec * 11.2) * vignette
    b = (base_b * relief_mod * crevice_ao + grain_b + sheen_spec * 9.8) * vignette

    # Subtle 2px inner dark obsidian border hairlines for crisp RPG framing
    border_dark = smoothstep(0.0, 0.006, edge_min)
    inner_line = np.exp(-((edge_min - 0.011) / 0.0018) ** 2) * 5.5
    r = r * (0.45 + 0.55 * border_dark) + inner_line * (0.8 + 0.4 * warm_sheen)
    g = g * (0.45 + 0.55 * border_dark) + inner_line * (0.72 + 0.35 * warm_sheen)
    b = b * (0.45 + 0.55 * border_dark) + inner_line * (0.62 + 0.25 * warm_sheen)

    # Fine micro-dither (+/-0.35) to eliminate any 8-bit banding on dark gradients
    dither = rng.uniform(-0.4, 0.4, (size, size)).astype(np.float32)

    rgba = np.empty((size, size, 4), dtype=np.uint8)
    rgba[..., 0] = np.clip(np.rint(r + dither), 4, 255).astype(np.uint8)
    rgba[..., 1] = np.clip(np.rint(g + dither), 4, 255).astype(np.uint8)
    rgba[..., 2] = np.clip(np.rint(b + dither), 5, 255).astype(np.uint8)
    rgba[..., 3] = 255

    out_path = os.path.join(UI_OUT_DIR, "T_UI_ObsidianPanelBg.png")
    save_png(out_path, rgba)
    mean_rgb = rgba[..., :3].mean(axis=(0, 1))
    print(f"[UI] Saved {out_path} ({size}x{size} RGBA, mean RGB={mean_rgb.round(1).tolist()})")
    return out_path


# ---------------------------------------------------------------------------
# UI Texture 2: T_UI_SlotSocket.png (512x512 RGBA)
# ---------------------------------------------------------------------------

def _rounded_box_sdf(px: np.ndarray, py: np.ndarray, half_w: float, half_h: float, radius: float) -> np.ndarray:
    """Signed distance to centered rounded rectangle (negative inside, positive outside)."""
    qx = np.abs(px) - (half_w - radius)
    qy = np.abs(py) - (half_h - radius)
    outside = np.sqrt(np.maximum(qx, 0.0) ** 2 + np.maximum(qy, 0.0) ** 2)
    inside = np.minimum(np.maximum(qx, qy), 0.0)
    return outside + inside - radius


def generate_ui_slot_socket() -> str:
    size = 512
    rng = np.random.default_rng(7712)
    u, v = make_uv(size)

    # Pixel coordinates centered at (0, 0) in [-255.5, 255.5]
    coords = np.arange(size, dtype=np.float32) - (size - 1) * 0.5
    px, py = np.meshgrid(coords, coords)

    # Outer socket silhouette (rounded dark-iron frame, 2px margin for clean AA)
    outer_half = 254.0
    outer_r = 22.0
    sdf_outer = _rounded_box_sdf(px, py, outer_half, outer_half, outer_r)
    alpha = smoothstep(0.9, -0.9, sdf_outer)

    # Distance inward from outer edge (0 at outer boundary, increasing inward)
    d_in = -sdf_outer

    # Frame geometry dimensions (in px on 512x512):
    #   0..10px : Outer forged dark-iron rim (~6-10px crisp rim)
    #  10..13px : Recessed engraved seam groove
    #  13..42px : 3D beveled brushed-steel / antique-bronze collar (peaking at ~23px)
    #  42..54px : Steep inner chamfer sloping into recessed socket well
    #  > 54px   : Deep recessed obsidian/leather interior cavity
    rim_end = 10.0
    groove_c = 11.8
    ridge_c = 24.0
    inner_lip = 42.0
    well_start = 54.0

    # Procedural brushed metal & forged micro-grain
    brush_h = periodic_fbm(u, v, 8, 96, 3, rng) - 0.5
    brush_v = periodic_fbm(u, v, 96, 8, 3, rng) - 0.5
    # Choose brush direction aligned with each frame side (horizontal on top/bottom, vertical on left/right)
    horiz_side = smoothstep(-8.0, 8.0, np.abs(py) - np.abs(px))
    frame_brush = brush_h * horiz_side + brush_v * (1.0 - horiz_side)
    forged_mottle = periodic_fbm(u, v, 10, 10, 4, rng)
    micro_pitting = periodic_fbm(u, v, 40, 40, 3, rng)

    # Construct physical 3D heightfield for the forged bevel frame
    # Outer iron rim rises sharply from 0 to 0.42
    h_rim = smoothstep(0.0, 4.5, d_in) * 0.44
    # Engraved groove dips cleanly between outer rim and bronze bevel collar
    groove_dip = np.exp(-((d_in - groove_c) / 1.8) ** 2) * 0.22
    # Main 3D beveled collar rises from 12px to ridge at 24px (height 1.0), then slopes cleanly down to 0.0 at 54px
    h_collar_up = smoothstep(11.5, ridge_c, d_in)
    h_collar_down = smoothstep(well_start, ridge_c, d_in)
    h_collar = np.minimum(h_collar_up, h_collar_down)
    # Give collar a flat-ish slightly crowned forged top plateau + crisp chamfered slope into well
    h_bevel_profile = np.where(
        d_in < ridge_c,
        0.44 + 0.56 * smoothstep(11.8, ridge_c, d_in),
        np.where(
            d_in < inner_lip,
            1.0 - 0.14 * smoothstep(ridge_c, inner_lip, d_in),
            0.86 * smoothstep(well_start, inner_lip, d_in),
        ),
    )
    frame_height = np.where(d_in < 11.5, h_rim, h_bevel_profile) - groove_dip
    # Subtle forged hammer ripples & brushed micro-height on frame
    frame_mask = smoothstep(well_start + 2.0, well_start - 2.0, d_in)
    frame_height += frame_mask * (frame_brush * 0.025 + (forged_mottle - 0.5) * 0.045)

    # Add 4 metallic corner rivets/bolts centered on the mitered bevel collar
    rivet_offset = 224.0  # distance from center along X and Y (so ~30px from outer corner!)
    rivet_r = 11.5
    rivet_mask_all = np.zeros_like(px)
    rivet_ao_all = np.ones_like(px)
    rivet_spec_boost = np.zeros_like(px)

    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            rcx = sx * rivet_offset
            rcy = sy * rivet_offset
            rdx = px - rcx
            rdy = py - rcy
            rdist = np.sqrt(rdx * rdx + rdy * rdy)

            # Dark recessed rivet seat ring (AO) + slight cast shadow to bottom-right
            seat_ao = 1.0 - 0.68 * np.exp(-((rdist - (rivet_r + 1.8)) / 2.6) ** 2)
            s_dx = px - (rcx + 2.5)
            s_dy = py - (rcy + 2.8)
            cast_shadow = 1.0 - 0.45 * smoothstep(rivet_r + 3.5, rivet_r - 1.0, np.sqrt(s_dx * s_dx + s_dy * s_dy))
            rivet_ao_all *= np.minimum(seat_ao, np.where(rdist > rivet_r * 0.85, cast_shadow, 1.0))

            # Domed hemispherical metallic rivet height
            inside_r = rdist < rivet_r
            dome = np.sqrt(np.maximum(0.0, 1.0 - (rdist / rivet_r) ** 2))
            # Subtle recessed forged slot across rivet at 45 deg
            slot_coord = (rdx + rdy) * 0.7071
            slot_len = np.abs(rdx - rdy) * 0.7071
            slot_dip = np.exp(-(slot_coord / 1.35) ** 2) * smoothstep(rivet_r * 0.65, rivet_r * 0.45, slot_len) * 0.24
            rivet_h = 0.82 + 0.58 * dome - slot_dip

            rmask = smoothstep(rivet_r + 0.7, rivet_r - 0.7, rdist)
            frame_height = frame_height * (1.0 - rmask) + rivet_h * rmask
            rivet_mask_all = np.maximum(rivet_mask_all, rmask)

            # Crisp pinpoint specular glint on upper-left of each rivet dome
            gx = rdx + rivet_r * 0.34
            gy = rdy + rivet_r * 0.36
            glint = np.exp(-(gx * gx + gy * gy) / (2.0 * 2.1 * 2.1)) * rmask
            rivet_spec_boost = np.maximum(rivet_spec_boost, glint)

    # Compute physically lit 3D normals of frame + rivets
    nx, ny, nz = height_to_normal_clamped(frame_height, strength=10.5)

    # Studio key light from upper-left + subtle cool fill from lower-right
    lx, ly, lz = -0.62, -0.68, 0.39
    l_len = math.sqrt(lx * lx + ly * ly + lz * lz)
    lx, ly, lz = lx / l_len, ly / l_len, lz / l_len
    ndotl = np.clip(nx * lx + ny * ly + nz * lz, 0.0, 1.0)

    # Blinn-Phong specular highlight (view vector = (0, 0, 1))
    hx, hy, hz = lx, ly, lz + 1.0
    h_len = math.sqrt(hx * hx + hy * hy + hz * hz)
    hx, hy, hz = hx / h_len, hy / h_len, hz / h_len
    ndoth = np.clip(nx * hx + ny * hy + nz * hz, 0.0, 1.0)
    spec_broad = np.power(ndoth, 14.0)
    spec_sharp = np.power(ndoth, 58.0)

    # Secondary subtle rim catchlight from bottom-right so shadow side still reads as real forged metal
    rx, ry, rz = 0.58, 0.62, 0.52
    r_len = math.sqrt(rx * rx + ry * ry + rz * rz)
    rim_fill = np.clip(nx * (rx / r_len) + ny * (ry / r_len) + nz * (rz / r_len), 0.0, 1.0)

    # Material albedo zones on the frame:
    # 1) Outer forged dark-iron rim (0..11.5px): dark cold gunmetal
    # 2) Beveled brushed-steel / antique-bronze collar (11.5..54px): warm tarnished antique steel-bronze
    # 3) Corner rivets: slightly warmer burnished antique-bronze/brass-steel
    is_collar = smoothstep(10.2, 13.0, d_in)
    is_inner_chamfer = smoothstep(inner_lip - 1.5, inner_lip + 2.0, d_in)

    # Base RGB (0..1)
    # Dark forged iron rim
    iron_r = 0.14 + 0.04 * forged_mottle + frame_brush * 0.03
    iron_g = 0.15 + 0.04 * forged_mottle + frame_brush * 0.03
    iron_b = 0.18 + 0.05 * forged_mottle + frame_brush * 0.035

    # Antique-steel / weathered bronze bevel collar
    bronze_mix = 0.42 + 0.25 * forged_mottle  # blend of gunmetal steel and antique bronze patina
    collar_r = 0.36 + 0.10 * bronze_mix + frame_brush * 0.06 - (1.0 - micro_pitting) * 0.04
    collar_g = 0.34 + 0.06 * bronze_mix + frame_brush * 0.055 - (1.0 - micro_pitting) * 0.04
    collar_b = 0.32 - 0.01 * bronze_mix + frame_brush * 0.05 - (1.0 - micro_pitting) * 0.03

    # Darken the steep inner bevel slightly for recessed depth transition
    chamfer_dark = 1.0 - 0.28 * is_inner_chamfer

    albedo_r = (iron_r * (1.0 - is_collar) + collar_r * is_collar) * chamfer_dark
    albedo_g = (iron_g * (1.0 - is_collar) + collar_g * is_collar) * chamfer_dark
    albedo_b = (iron_b * (1.0 - is_collar) + collar_b * is_collar) * chamfer_dark

    # Warm burnished bronze-steel tint on rivets
    albedo_r = albedo_r * (1.0 - rivet_mask_all) + (0.50 + 0.08 * forged_mottle) * rivet_mask_all
    albedo_g = albedo_g * (1.0 - rivet_mask_all) + (0.43 + 0.06 * forged_mottle) * rivet_mask_all
    albedo_b = albedo_b * (1.0 - rivet_mask_all) + (0.34 + 0.04 * forged_mottle) * rivet_mask_all

    # Engraved groove AO darkening + outer hairline dark rim
    groove_ao = 1.0 - 0.65 * np.exp(-((d_in - groove_c) / 1.9) ** 2)
    outer_edge_ao = smoothstep(0.0, 2.6, d_in) * 0.55 + 0.45

    # Crisp specular highlight ridge right along the mitered bevel crest (top-left lit!)
    ridge_line = np.exp(-((d_in - ridge_c) / 2.2) ** 2)
    top_left_bias = np.clip((-px - py) / 360.0 + 0.55, 0.08, 1.0)
    ridge_glint = ridge_line * top_left_bias * (0.20 + 0.14 * np.abs(frame_brush))

    # Combine metallic lighting on frame
    diff_term = 0.18 + 0.88 * ndotl + 0.18 * rim_fill
    metal_r = albedo_r * diff_term + (0.28 * spec_broad + 0.48 * spec_sharp + ridge_glint) * (0.85 + 0.15 * is_collar)
    metal_g = albedo_g * diff_term + (0.25 * spec_broad + 0.44 * spec_sharp + ridge_glint * 0.92) * (0.85 + 0.15 * is_collar)
    metal_b = albedo_b * diff_term + (0.21 * spec_broad + 0.38 * spec_sharp + ridge_glint * 0.82) * (0.85 + 0.15 * is_collar)

    # Apply rivet AO and pinpoint specular glints
    metal_r = metal_r * rivet_ao_all * groove_ao * outer_edge_ao + rivet_spec_boost * 0.58
    metal_g = metal_g * rivet_ao_all * groove_ao * outer_edge_ao + rivet_spec_boost * 0.54
    metal_b = metal_b * rivet_ao_all * groove_ao * outer_edge_ao + rivet_spec_boost * 0.46

    # -----------------------------------------------------------------------
    # Deeply recessed dark obsidian/leather interior cavity (d_in > well_start)
    # -----------------------------------------------------------------------
    # Fine pebble leather / dark obsidian micro-grain inside the recessed well
    pebble_f1, _, pebble_edge, _ = periodic_voronoi(u, v, 44, 44, rng, jitter=0.92)
    well_fbm = periodic_fbm(u, v, 10, 10, 4, rng)
    leather_grain = (1.0 - np.clip(pebble_f1, 0.0, 1.0)) * 0.55 + smoothstep(0.0, 0.18, pebble_edge) * 0.45

    # Distance from each inner cavity wall (cavity spans approx [-200, 200] in px, py)
    inner_half = outer_half - well_start  # ~200px
    d_from_top = np.maximum(0.0, py + inner_half)
    d_from_left = np.maximum(0.0, px + inner_half)
    d_from_bottom = np.maximum(0.0, inner_half - py)
    d_from_right = np.maximum(0.0, inner_half - px)

    # Smooth deep inner drop-shadow AO along top & left inside edges (cast by raised bevel rim)
    ao_top = 1.0 - 0.78 * np.exp(-d_from_top / 26.0)
    ao_left = 1.0 - 0.74 * np.exp(-d_from_left / 24.0)
    ao_bottom = 1.0 - 0.36 * np.exp(-d_from_bottom / 12.0)
    ao_right = 1.0 - 0.34 * np.exp(-d_from_right / 12.0)
    inner_ao = ao_top * ao_left * ao_bottom * ao_right

    # Subtle recessed lip catchlight on bottom-right inner wall edge
    br_catch = (
        np.exp(-d_from_bottom / 3.5) * smoothstep(0.0, 25.0, d_from_top)
        + np.exp(-d_from_right / 3.5) * smoothstep(0.0, 25.0, d_from_left)
    ) * 0.055

    # Subtly lighter center well (RGB ~12..22) so icons pop cleanly
    center_dist = np.sqrt((px / inner_half) ** 2 + (py / inner_half) ** 2)
    center_glow = np.exp(-center_dist * center_dist * 1.45)

    # Target well RGB: deep shadow edges ~5..8, center well ~16..22 (in 0..1: ~0.06..0.088)
    well_base = 0.044 + 0.036 * center_glow + (well_fbm - 0.5) * 0.014 + (leather_grain - 0.5) * 0.014
    well_r = well_base * 0.96 * inner_ao + br_catch * 0.90
    well_g = well_base * 1.00 * inner_ao + br_catch * 0.85
    well_b = well_base * 1.15 * inner_ao + br_catch * 0.78

    # Smooth blend from inner chamfer into recessed well
    is_well = smoothstep(well_start - 1.5, well_start + 1.5, d_in)
    final_r = metal_r * (1.0 - is_well) + well_r * is_well
    final_g = metal_g * (1.0 - is_well) + well_g * is_well
    final_b = metal_b * (1.0 - is_well) + well_b * is_well

    # Crisp dark inner crevice seam right where inner chamfer meets cavity floor
    seam_ao = 1.0 - 0.55 * np.exp(-((d_in - well_start) / 2.2) ** 2)
    final_r *= seam_ao
    final_g *= seam_ao
    final_b *= seam_ao

    dither = rng.uniform(-0.0015, 0.0015, (size, size)).astype(np.float32)

    rgba = np.empty((size, size, 4), dtype=np.uint8)
    rgba[..., 0] = to_u8(final_r + dither)
    rgba[..., 1] = to_u8(final_g + dither)
    rgba[..., 2] = to_u8(final_b + dither)
    rgba[..., 3] = to_u8(alpha)

    out_path = os.path.join(UI_OUT_DIR, "T_UI_SlotSocket.png")
    save_png(out_path, rgba)
    well_center = rgba[180:332, 180:332, :3].mean(axis=(0, 1))
    print(f"[UI] Saved {out_path} ({size}x{size} RGBA, center well mean RGB={well_center.round(1).tolist()})")
    return out_path


# ---------------------------------------------------------------------------
# PBR Set 1: Weathered Carved Granite / Rock (1024x1024 Seamless)
# ---------------------------------------------------------------------------

def generate_pbr_stone() -> None:
    size = 1024
    rng = np.random.default_rng(1001)
    u, v = make_uv(size)

    # Multi-scale periodic domain warp for jagged, natural weathered rock fractures (not clean polygons!)
    warp_macro_x = (periodic_fbm(u, v, 4, 4, 4, rng, gain=0.58) - 0.5) * 0.095
    warp_macro_y = (periodic_fbm(u, v, 4, 4, 4, rng, gain=0.58) - 0.5) * 0.095
    warp_fine_x = (periodic_fbm(u, v, 24, 24, 3, rng, gain=0.55) - 0.5) * 0.018
    warp_fine_y = (periodic_fbm(u, v, 24, 24, 3, rng, gain=0.55) - 0.5) * 0.018
    uw = (u + warp_macro_x + warp_fine_x) % 1.0
    vw = (v + warp_macro_y + warp_fine_y) % 1.0

    # Organic weathered granite slabs + intermittent micro-fissures (modulated so cracks taper/fade naturally)
    f1_macro, _, edge_macro, cell_macro = periodic_voronoi(uw, vw, 5, 5, rng, jitter=0.90)
    f1_sub, _, edge_sub, cell_sub = periodic_voronoi(uw + 0.17, vw + 0.31, 11, 11, rng, jitter=0.92)

    crack_presence = smoothstep(0.28, 0.72, periodic_fbm(u + 0.23, v + 0.61, 5, 5, 3, rng))
    sub_presence = smoothstep(0.48, 0.82, periodic_fbm(u + 0.57, v + 0.14, 7, 7, 3, rng))

    # Variable-width chipped fracture crevices
    crack_w_var = 0.032 + 0.045 * periodic_fbm(u, v, 12, 12, 3, rng)
    crack_macro = (1.0 - smoothstep(0.0, crack_w_var, edge_macro)) * (0.35 + 0.65 * crack_presence)
    crack_sub = (1.0 - smoothstep(0.0, 0.032, edge_sub)) * 0.52 * sub_presence
    cracks = np.clip(crack_macro * 0.90 + crack_sub * 0.45, 0.0, 1.0)

    # Rich multi-scale carved granite & craggy rock face relief (so rock interiors are deeply detailed!)
    rock_macro = periodic_fbm(uw, vw, 5, 5, 5, rng, gain=0.58)
    rock_strata = periodic_ridged_fbm(uw, vw, 8, 12, 5, rng, gain=0.56)
    rock_chips = periodic_ridged_fbm(u + warp_fine_x, v + warp_fine_y, 18, 18, 4, rng, gain=0.55)
    rock_grit = periodic_fbm(u, v, 64, 64, 4, rng, gain=0.58)
    rock_pores = periodic_fbm(u, v, 192, 192, 3, rng, gain=0.55)

    # Fine crystal-scale granite quartz & biotite mica speckle (pixel-crisp, zero blocky blobs!)
    sparkle_a = rng.random((size, size), dtype=np.float32)
    sparkle_b = periodic_value_noise(u, v, 512, 512, rng)
    granite_mix = 0.55 * sparkle_b + 0.45 * sparkle_a
    mineral_light = smoothstep(0.76, 0.96, granite_mix)
    mineral_dark = smoothstep(0.74, 0.95, 1.0 - granite_mix)

    # Layered stone slab height + fractured rock faces + crisp pitted relief
    slab_plateau = smoothstep(0.015, 0.11, edge_macro) * (0.82 + 0.18 * cell_macro)
    height = (
        0.24 * slab_plateau
        + 0.28 * rock_macro
        + 0.24 * rock_strata
        + 0.14 * rock_chips
        + 0.10 * rock_grit
        + 0.05 * rock_pores
        - 0.26 * crack_macro
        - 0.09 * crack_sub
    )
    height = (height - height.min()) / (height.max() - height.min() + 1e-8)

    # Crisp tangent-space normal map with authentic fractured granite relief across the entire surface
    normal_u8 = height_to_normal_periodic(height, strength=9.5)

    # Albedo: natural weathered grey-taupe granite with mineral grain, lichen/moss hints, and crevice AO
    crevice_ao = 1.0 - 0.62 * cracks
    warm_stain = periodic_fbm(u + 0.41, v + 0.12, 4, 4, 4, rng)
    cool_vein = periodic_ridged_fbm(u + 0.11, v + 0.53, 6, 6, 4, rng)
    moss_hint = smoothstep(0.58, 0.86, periodic_fbm(u + 0.7, v + 0.3, 5, 5, 3, rng)) * np.clip(crack_macro * 1.1, 0.0, 1.0)

    slab_tint = (cell_macro - 0.5) * 0.065
    base_luma = (
        0.34
        + 0.17 * rock_macro
        + 0.09 * (rock_strata - 0.5)
        + 0.06 * (rock_chips - 0.5)
        + 0.05 * (rock_grit - 0.5)
        + slab_tint
    )

    r = base_luma * (0.97 + 0.10 * warm_stain - 0.04 * cool_vein)
    g = base_luma * (0.96 + 0.06 * warm_stain - 0.02 * cool_vein)
    b = base_luma * (0.94 - 0.03 * warm_stain + 0.04 * cool_vein)

    # Fine crystalline quartz (light) & mica (dark) granite grain
    r = r + 0.075 * mineral_light - 0.085 * mineral_dark
    g = g + 0.072 * mineral_light - 0.085 * mineral_dark
    b = b + 0.070 * mineral_light - 0.080 * mineral_dark

    # Crevice AO darkening + subtle natural dark-olive moss nestled in deep damp seams
    r = r * crevice_ao * (1.0 - 0.30 * moss_hint) + 0.12 * moss_hint
    g = g * crevice_ao * (1.0 - 0.14 * moss_hint) + 0.18 * moss_hint
    b = b * crevice_ao * (1.0 - 0.34 * moss_hint) + 0.09 * moss_hint

    # Subtle dusty edge wear along chipped rock ridges
    edge_wear = smoothstep(0.04, 0.09, edge_macro) * smoothstep(0.16, 0.08, edge_macro) * rock_chips
    r += edge_wear * 0.06
    g += edge_wear * 0.058
    b += edge_wear * 0.054

    albedo_u8 = to_u8(np.stack([r, g, b], axis=-1))

    # Roughness: 0.56 (worn granite crests) .. 0.94 (dusty crevices & pitted rock)
    rough = (
        0.72
        - 0.12 * smoothstep(0.55, 0.90, height)
        + 0.16 * cracks
        + 0.08 * (rock_grit - 0.5)
        - 0.05 * mineral_light
        + 0.06 * moss_hint
    )
    rough = np.clip(rough, 0.56, 0.94)
    rough_u8 = to_u8(np.stack([rough, rough, rough], axis=-1))

    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Stone_Albedo.png"), albedo_u8)
    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Stone_Normal.png"), normal_u8)
    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Stone_Roughness.png"), rough_u8)
    print(f"[PBR] Saved Stone set (1024x1024, rough={rough.min():.2f}..{rough.max():.2f})")


# ---------------------------------------------------------------------------
# PBR Set 2: Lush Meadow Grass Blades + Dark Loam Soil (1024x1024 Seamless)
# ---------------------------------------------------------------------------

def generate_pbr_grass() -> None:
    size = 1024
    rng = np.random.default_rng(2002)
    u, v = make_uv(size)

    # 1. Periodic rich dark loam soil bed underneath
    soil_macro = periodic_fbm(u, v, 8, 8, 5, rng, gain=0.58)
    soil_pebble = periodic_fbm(u, v, 48, 48, 4, rng, gain=0.55)
    soil_f1, _, _, _ = periodic_voronoi(u, v, 36, 36, rng, jitter=0.95)
    soil_h = 0.08 + 0.09 * soil_macro + 0.06 * soil_pebble + 0.04 * (1.0 - np.clip(soil_f1, 0.0, 1.0))

    # Soil albedo (warm dark moist loam)
    albedo = np.empty((size, size, 3), dtype=np.float32)
    albedo[..., 0] = 0.15 + 0.11 * soil_macro + 0.05 * (soil_pebble - 0.5)
    albedo[..., 1] = 0.12 + 0.08 * soil_macro + 0.04 * (soil_pebble - 0.5)
    albedo[..., 2] = 0.08 + 0.05 * soil_macro + 0.03 * (soil_pebble - 0.5)

    height = soil_h.copy()
    rough = np.full((size, size), 0.86, dtype=np.float32) + (soil_pebble - 0.5) * 0.08

    # Periodic wind flow & meadow patch color variation
    wind_ang_map = (periodic_fbm(u, v, 3, 3, 3, rng) - 0.5) * 1.95
    meadow_lush = periodic_fbm(u + 0.27, v + 0.61, 4, 4, 4, rng)
    meadow_warm = periodic_fbm(u + 0.71, v + 0.13, 5, 5, 3, rng)

    # 2. Layered periodic grass blades stamped with exact toroidal wrapping
    # Three depth strata: dark undergrowth, lush mid canopy, sunlit upper blades
    strata = [
        # (count, len_min, len_max, wid_min, wid_max, h_base, h_tip, lum_scale, rough_val)
        (9500, 18.0, 40.0, 2.2, 4.2, 0.22, 0.48, 0.52, 0.76),
        (11500, 22.0, 48.0, 2.0, 3.8, 0.42, 0.76, 0.82, 0.64),
        (9500, 20.0, 46.0, 1.6, 3.2, 0.66, 0.98, 1.12, 0.52),
    ]

    for layer_idx, (count, l_min, l_max, w_min, w_max, h0, h1, lum_s, r_val) in enumerate(strata):
        # Vectorized blade attributes
        bx = rng.uniform(0.0, size, count).astype(np.float32)
        by = rng.uniform(0.0, size, count).astype(np.float32)
        b_len = rng.uniform(l_min, l_max, count).astype(np.float32)
        b_wid = rng.uniform(w_min, w_max, count).astype(np.float32)
        b_curv = rng.uniform(-0.42, 0.42, count).astype(np.float32)
        b_h_jitter = rng.uniform(-0.035, 0.035, count).astype(np.float32)

        # Sample local wind flow + organic jitter
        ix0 = np.floor(bx).astype(np.int32) % size
        iy0 = np.floor(by).astype(np.int32) % size
        b_ang = wind_ang_map[iy0, ix0] + rng.uniform(-0.85, 0.85, count).astype(np.float32)

        # Blade base-to-tip colors (rich natural emerald/meadow/olive + rare dry straw)
        is_dry = rng.random(count) < (0.07 if layer_idx == 2 else 0.04)
        lush_v = meadow_lush[iy0, ix0]
        warm_v = meadow_warm[iy0, ix0]
        hue_j = rng.uniform(-0.04, 0.04, count).astype(np.float32)

        # Green blade base color & bright sunlit tip color
        r_base = np.where(is_dry, 0.34, 0.11 + 0.08 * warm_v + hue_j) * lum_s
        g_base = np.where(is_dry, 0.29, 0.24 + 0.13 * lush_v + hue_j * 0.5) * lum_s
        b_base = np.where(is_dry, 0.13, 0.07 + 0.04 * lush_v) * lum_s

        r_tip = np.where(is_dry, 0.56, 0.25 + 0.16 * warm_v + hue_j) * lum_s
        g_tip = np.where(is_dry, 0.46, 0.43 + 0.16 * lush_v + hue_j * 0.5) * lum_s
        b_tip = np.where(is_dry, 0.20, 0.11 + 0.05 * lush_v) * lum_s

        # Stamp each blade along 52 parametric steps from base (t=0) to pointed tip (t=1) for gapless strokes
        steps = 52
        cos_a = np.cos(b_ang)
        sin_a = np.sin(b_ang)
        perp_x = -sin_a
        perp_y = cos_a

        for s in range(steps):
            t = s / float(steps - 1)
            # Quadratic curve along blade
            along = t * b_len
            bend = (t * t) * b_len * b_curv
            cx = bx + cos_a * along + perp_x * bend
            cy = by + sin_a * along + perp_y * bend

            # Tapered width profile (full near base, sharp tip at t=1)
            half_w = b_wid * (1.0 - 0.88 * (t ** 1.35)) * 0.5
            # Height rises along blade and forms a crisp central ridge (per-blade jitter for natural interleaving)
            h_center = h0 + (h1 - h0) * (t ** 0.85) + b_h_jitter
            # Color gradient from shaded base to sunlit tip
            cr = r_base * (1.0 - t) + r_tip * t
            cg = g_base * (1.0 - t) + g_tip * t
            cb = b_base * (1.0 - t) + b_tip * t
            c_rough = r_val + (1.0 - t) * 0.14

            # Stamp cross-section across width for gapless blades & sharp blade rib normals
            for w_off in (-1.0, -0.66, -0.33, 0.0, 0.33, 0.66, 1.0):
                px_i = np.rint(cx + perp_x * (w_off * half_w)).astype(np.int32) % size
                py_i = np.rint(cy + perp_y * (w_off * half_w)).astype(np.int32) % size
                # Raised center vein (ridge) gives crisp directional normal map per blade!
                ridge_boost = (1.0 - abs(w_off)) * 0.055
                h_val = h_center + ridge_boost

                # Z-buffer style update: only write if blade is above current surface
                mask = h_val > height[py_i, px_i]
                if np.any(mask):
                    my = py_i[mask]
                    mx = px_i[mask]
                    height[my, mx] = h_val[mask]
                    # Subtle cross-blade shading so center rib pops slightly brighter
                    shade = 0.88 + 0.16 * (1.0 - abs(w_off))
                    albedo[my, mx, 0] = cr[mask] * shade
                    albedo[my, mx, 1] = cg[mask] * shade
                    albedo[my, mx, 2] = cb[mask] * shade
                    rough[my, mx] = c_rough

    # Subtle periodic micro-AO and high-frequency organic detail
    micro_var = periodic_fbm(u, v, 32, 32, 3, rng)
    albedo *= (0.92 + 0.16 * micro_var)[..., None]

    height_norm = (height - height.min()) / (height.max() - height.min() + 1e-8)
    normal_u8 = height_to_normal_periodic(height_norm, strength=6.8)
    albedo_u8 = to_u8(albedo)
    rough = np.clip(rough + (micro_var - 0.5) * 0.08, 0.45, 0.90)
    rough_u8 = to_u8(np.stack([rough, rough, rough], axis=-1))

    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Grass_Albedo.png"), albedo_u8)
    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Grass_Normal.png"), normal_u8)
    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Grass_Roughness.png"), rough_u8)
    print(f"[PBR] Saved Grass set (1024x1024, rough={rough.min():.2f}..{rough.max():.2f})")


# ---------------------------------------------------------------------------
# PBR Set 3: Forged Brushed Steel (1024x1024 Seamless)
# ---------------------------------------------------------------------------

def generate_pbr_metal() -> None:
    size = 1024
    rng = np.random.default_rng(3003)
    u, v = make_uv(size)

    # 1. Periodic forged micro-hammering dimples (layered soft Voronoi bowls)
    warp_x = (periodic_fbm(u, v, 4, 4, 3, rng) - 0.5) * 0.03
    warp_y = (periodic_fbm(u, v, 4, 4, 3, rng) - 0.5) * 0.03
    f1_a, _, edge_a, cell_a = periodic_voronoi(u + warp_x, v + warp_y, 12, 12, rng, jitter=0.88)
    f1_b, _, _, _ = periodic_voronoi(u + 0.21, v + 0.37, 26, 26, rng, jitter=0.90)

    # Hammered depressions: smooth concave bowls with subtle raised rims
    dimple_a = smoothstep(0.0, 0.85, f1_a) ** 1.4
    dimple_b = smoothstep(0.0, 0.80, f1_b) ** 1.5
    hammer_h = 0.62 * dimple_a + 0.38 * dimple_b

    # 2. Periodic directional brushed steel grain (anisotropic horizontal streaks)
    brush_coarse = periodic_fbm(u, v, 4, 128, 4, rng, gain=0.52)
    brush_fine = periodic_fbm(u, v, 8, 256, 3, rng, gain=0.50)
    brush_micro = periodic_value_noise(u, v, 16, 512, rng)
    brush = 0.45 * brush_coarse + 0.35 * brush_fine + 0.20 * brush_micro

    # 3. Periodic wrapped directional scratches (vectorized toroidal stamping)
    scratch_h = np.zeros((size, size), dtype=np.float32)
    scratch_bright = np.zeros((size, size), dtype=np.float32)

    n_scratches = 160
    sx = rng.uniform(0.0, size, n_scratches)
    sy = rng.uniform(0.0, size, n_scratches)
    s_len = rng.uniform(45.0, 260.0, n_scratches)
    s_ang = np.radians(rng.uniform(-14.0, 14.0, n_scratches))
    # Occasional cross-angle battle nick scratches
    cross_mask = rng.random(n_scratches) < 0.18
    s_ang = np.where(cross_mask, np.radians(rng.uniform(-55.0, 55.0, n_scratches)), s_ang)
    s_depth = rng.uniform(0.18, 0.55, n_scratches)

    for i in range(n_scratches):
        steps = int(s_len[i] * 1.4)
        t = np.linspace(0.0, 1.0, steps, dtype=np.float32)
        fade = np.maximum(np.sin(t * math.pi), 0.0) ** 0.7
        curve = np.sin(t * math.pi) * rng.uniform(-3.5, 3.5)
        ca, sa = math.cos(s_ang[i]), math.sin(s_ang[i])
        px_f = sx[i] + ca * (t * s_len[i]) - sa * curve
        py_f = sy[i] + sa * (t * s_len[i]) + ca * curve

        ix = np.rint(px_f).astype(np.int32) % size
        iy = np.rint(py_f).astype(np.int32) % size
        val = fade * s_depth[i]

        # Carve thin center groove + subtle raised metallic burr on neighbor pixel
        np.maximum.at(scratch_h, (iy, ix), val)
        np.maximum.at(scratch_bright, (iy, ix), val)
        ix_b = np.rint(px_f - sa).astype(np.int32) % size
        iy_b = np.rint(py_f + ca).astype(np.int32) % size
        np.maximum.at(scratch_bright, (iy_b, ix_b), val * 0.45)

    # 4. Subtle forged patina / oxidation mottling
    patina = periodic_fbm(u + 0.33, v + 0.57, 6, 6, 4, rng, gain=0.55)
    fine_grain = periodic_fbm(u, v, 48, 48, 3, rng)

    # Combine heightfield for Normal map
    height = (
        0.52 * hammer_h
        + 0.26 * brush
        + 0.12 * fine_grain
        - 0.32 * scratch_h
    )
    height = (height - height.min()) / (height.max() - height.min() + 1e-8)
    normal_u8 = height_to_normal_periodic(height, strength=4.2)

    # Albedo: forged brushed steel (realistic PBR metallic base RGB ~142..198)
    # Slightly darker oxidized dimple centers, brighter silver brushed streaks & fresh scratches
    base = (
        0.62
        + 0.07 * (hammer_h - 0.5)
        + 0.10 * (brush - 0.5)
        - 0.08 * smoothstep(0.50, 0.85, patina)
        + 0.14 * scratch_bright
    )
    # Cool gunmetal steel tint with subtle warm forged patina shift
    warm_patina = smoothstep(0.52, 0.86, patina)
    r = base * (0.96 + 0.05 * warm_patina)
    g = base * (0.98 + 0.02 * warm_patina)
    b = base * (1.03 - 0.05 * warm_patina)
    albedo_u8 = to_u8(np.stack([r, g, b], axis=-1))

    # Roughness: strictly 0.25..0.55 (realistic brushed & hammered forged steel)
    rough = (
        0.39
        + 0.09 * (patina - 0.5)
        + 0.07 * (0.5 - brush)
        + 0.06 * (0.5 - hammer_h)
        + 0.04 * (fine_grain - 0.5)
        - 0.12 * scratch_bright
    )
    rough = np.clip(rough, 0.25, 0.55)
    rough_u8 = to_u8(np.stack([rough, rough, rough], axis=-1))

    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Metal_Albedo.png"), albedo_u8)
    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Metal_Normal.png"), normal_u8)
    save_png(os.path.join(PBR_OUT_DIR, "T_PBR_Metal_Roughness.png"), rough_u8)
    print(f"[PBR] Saved Metal set (1024x1024, rough={rough.min():.2f}..{rough.max():.2f})")


# ---------------------------------------------------------------------------
# Entry Point
# ---------------------------------------------------------------------------

def main() -> None:
    print("[DuckTextures] Generating procedural UI & seamless PBR textures...")
    generate_ui_obsidian_panel_bg()
    generate_ui_slot_socket()
    generate_pbr_stone()
    generate_pbr_grass()
    generate_pbr_metal()
    print("[DuckTextures] Done! All 11 procedural textures generated.")


if __name__ == "__main__":
    main()
