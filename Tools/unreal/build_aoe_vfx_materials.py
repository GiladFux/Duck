"""Build Duck's 11 GPU-animated procedural AoE & 3D VFX materials in /Game/Duck/VFX/, outside PIE.

Run via unreal-mcp PythonScriptingTools:
    import importlib, sys
    sys.path.insert(0, "/home/gilad/Projects/Duck/Tools/unreal")
    import build_aoe_vfx_materials
    importlib.reload(build_aoe_vfx_materials)
    build_aoe_vfx_materials.build_all()
"""
import unreal as ue


VFX_DIR = "/Game/Duck/VFX"

# ---------------------------------------------------------------------------
# 1. M_VfxGravityWell — Solaris Cosmic Black Hole / Gravity Space Vortex
# ---------------------------------------------------------------------------
HLSL_GRAVITY_WELL = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Event horizon radius gently breathes with FillProgress
float ehR = lerp(0.17, 0.225, fill) + 0.006 * sin(t * 4.2 + ang * 2.0);
float eventHorizon = 1.0 - smoothstep(ehR - aa * 1.5, ehR + aa * 1.5, r);

// Razor-bright Doppler-shifted photon ring clinging to the singularity edge
float photonDist = abs(r - (ehR + 0.022));
float doppler = 0.72 + 0.38 * sin(ang * 2.0 - t * 4.4);
float photonRing = exp(-photonDist / max(0.016, aa * 1.6)) * doppler;
float innerHalo = exp(-abs(r - (ehR + 0.065)) / 0.065) * (0.55 + 0.45 * fill);

// Twisted logarithmic spiral accretion arms pulling INWARD
float invR = 1.0 / (r + 0.18);
float spiralA = sin(ang * 4.0 + 9.0 * invR - t * 5.2);
float spiralB = sin(ang * 2.0 + 5.6 * invR - t * 3.4 + 1.1);
float radialIn = sin((r + t * 0.45) * 18.0 + spiralB * 1.6);
float arms = saturate(0.5 + 0.5 * spiralA) * (0.62 + 0.38 * saturate(0.5 + 0.5 * spiralB));
arms = pow(max(arms, 1e-4), 1.65) * (0.72 + 0.28 * radialIn);
float diskMask = smoothstep(ehR - 0.01, ehR + 0.09, r) * (1.0 - smoothstep(0.58, 0.94, r));

// Twinkling white-cyan star motes sucked radially inward along warped orbits
float starGlow = 0.0;
[unroll] for (int layer = 0; layer < 2; ++layer)
{
    float fl = (float)layer;
    float twistAng = ang + (2.6 + fl * 1.4) / (r + 0.28) - t * (0.85 + fl * 0.45);
    float normA = frac(twistAng / 6.2831853);
    float radFlow = r * (5.5 + fl * 3.0) + t * (2.2 + fl * 1.3);
    float2 cellId = floor(float2(normA * (18.0 + fl * 10.0), radFlow));
    float2 cellUV = frac(float2(normA * (18.0 + fl * 10.0), radFlow)) - 0.5;
    float3 h = frac(cellId.xyx * float3(0.1031, 0.1030, 0.0973) + fl * 0.37);
    h += dot(h, h.yzx + 33.33);
    float3 rnd = frac((h.xxy + h.yzz) * h.zyx);
    float2 dStar = cellUV - (rnd.xy - 0.5) * 0.52;
    dStar.y *= 0.42; // radially stretched toward the black hole
    float spark = 1.0 - smoothstep(0.03, 0.17, length(dStar));
    float twinkle = 0.45 + 0.55 * sin(t * (7.5 + rnd.z * 6.0) + rnd.x * 6.2831853);
    float present = step(0.48, rnd.z);
    starGlow += spark * twinkle * present * (1.0 - fl * 0.3);
}
starGlow *= smoothstep(ehR + 0.02, ehR + 0.14, r) * (1.0 - smoothstep(0.76, 0.96, r));

// Outer soft gravitational ripple rings contracting inward + pull boundary
float rippleWave = frac(r * 3.2 + t * 0.52);
float gravRipple = (1.0 - smoothstep(0.0, 0.12, abs(rippleWave - 0.5))) * smoothstep(0.38, 0.72, r) * (1.0 - smoothstep(0.84, 0.96, r));
float outerRim = (1.0 - smoothstep(0.0, 0.028 + aa * 2.0, abs(r - 0.905))) * (0.65 + 0.35 * sin(ang * 6.0 - t * 2.4));

// Composite: pitch-dark void center surrounded by vibrant cosmic accretion & blazing photon ring
float3 voidCore = float3(0.008, 0.005, 0.022);
float3 nebulaDark = RingColor.rgb * float3(0.24, 0.16, 0.45);
float3 nebulaBright = lerp(RingColor.rgb * 1.45, SecondaryColor.rgb * 1.25, saturate(arms * 0.75 + innerHalo * 0.4));
float3 photonCol = lerp(SecondaryColor.rgb * 3.4, float3(1.45, 1.35, 1.05) * 2.6, saturate(fill * 0.55 + photonRing * 0.45));
float3 starCol = lerp(SecondaryColor.rgb, float3(1.0, 0.98, 0.92), 0.55) * 3.6;

float3 col = nebulaDark * diskMask * 0.65;
col += nebulaBright * arms * diskMask * (0.95 + 0.75 * fill);
col += RingColor.rgb * innerHalo * 1.35;
col += lerp(RingColor.rgb, SecondaryColor.rgb, 0.55) * (gravRipple * 0.85 + outerRim * 1.45);
col += starCol * starGlow;
col = lerp(col, voidCore, eventHorizon);
col += photonCol * photonRing * (0.9 + 0.55 * fill);

float quadMask = 1.0 - smoothstep(0.945, 0.992, r);
float alpha = saturate(
    eventHorizon * 0.97 +
    photonRing * 0.95 +
    arms * diskMask * (0.58 + 0.28 * fill) +
    diskMask * 0.28 +
    starGlow * 0.85 +
    gravRipple * 0.32 +
    outerRim * 0.68
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 2b. M_VfxAcidPool — Rift Borer acid: no healing signs, a burnt edge, big popping bubbles
# ---------------------------------------------------------------------------
HLSL_ACID_POOL = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.3;

// A splash: long uneven tongues instead of a circle
float tongues = 0.085 * pow(0.5 + 0.5 * sin(ang * 5.0 + 0.7), 3.0) + 0.07 * pow(0.5 + 0.5 * sin(ang * 8.0 + 2.1), 4.0)
              + 0.018 * sin(ang * 17.0 + t * 1.1);
float edge = 0.80 + tongues;
float inside = 1.0 - smoothstep(edge - aa * 2.0, edge + aa, r);
float rim = 1.0 - smoothstep(0.0, 0.035 + aa * 2.0, abs(r - edge + 0.02));
// The ground around it turns black
float burnt = (1.0 - smoothstep(edge, edge + 0.085, r)) * (1.0 - inside);
// The same circle in every state shows how far it reaches
float reach = 1.0 - smoothstep(0.0, 0.012 + aa * 2.0, abs(r - 0.955));

// Two layers of bubbles that swell and burst
float bubbles = 0.0;
float foam = 0.0;
[unroll] for (int layer = 0; layer < 2; ++layer)
{
    float2 field = p * (layer == 0 ? 3.1 : 6.3) + float2(9.1, 4.7) * (layer + 1) + 0.10 * sin(p.yx * 5.0 + t);
    float2 cell = floor(field);
    float2 spot = field - cell - 0.5;
    float3 rnd = frac(sin(float3(dot(cell, float2(127.1, 311.7)), dot(cell, float2(269.5, 183.3)), dot(cell, float2(419.2, 371.9)))) * 43758.5453);
    spot -= (rnd.xy - 0.5) * 0.36;
    float phase = frac(t * (0.45 + 0.5 * rnd.z) + rnd.x);
    float size = lerp(0.05, 0.30, smoothstep(0.0, 0.8, phase));
    float alive = smoothstep(0.0, 0.1, phase) * (1.0 - smoothstep(0.84, 0.92, phase));
    float d = length(spot);
    bubbles += (1.0 - smoothstep(0.02, 0.05 + aa * 5.0, abs(d - size))) * alive;
    bubbles += (1.0 - smoothstep(0.0, 0.06, length(spot - float2(-0.35, 0.35) * size))) * alive;
    foam += (1.0 - smoothstep(0.1, 0.5, d)) * 0.5;
}
float swirl = 0.5 + 0.5 * sin(r * 9.0 - t * 1.6 + 2.0 * sin(ang * 3.0 + t * 0.6));

float3 deep = RingColor.rgb * float3(0.20, 0.30, 0.25);
float3 col = lerp(deep, RingColor.rgb * 0.95, saturate(0.25 + 0.35 * swirl + 0.25 * foam) * (0.45 + 0.55 * fill));
col += SecondaryColor.rgb * (saturate(bubbles) * 1.1 + rim * 1.5);
col = lerp(col, float3(0.012, 0.016, 0.004), saturate(burnt * 1.2));
col = lerp(col, RingColor.rgb * 2.0, reach * (1.0 - inside));
// Before it lands the pool creeps outwards
float spread = 1.0 - smoothstep(fill * 1.02 - 0.03, fill * 1.02 + 0.01, r * 0.93);
float body = inside * (0.28 + 0.62 * spread) + burnt * 0.75 * spread;
float alpha = saturate(max(body, max(rim * inside, reach * 0.9)));
return float4(col, alpha * (1.0 - smoothstep(0.975, 0.995, r)) * fade);
"""

# ---------------------------------------------------------------------------
# 2. M_VfxSporePool — Bramble Mushroom Caustic Poison + Sanctuary Heal Pool
# ---------------------------------------------------------------------------
HLSL_SPORE_POOL = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Organic wobbly liquid puddle silhouette (multi-frequency ripples, not a mechanical circle)
float lobe = 0.064 * sin(ang * 3.0 + t * 0.85)
           + 0.042 * sin(ang * 5.0 - t * 1.3 + 1.1)
           + 0.022 * sin(ang * 8.0 + t * 1.95 + 2.4)
           + 0.012 * sin(ang * 13.0 - t * 2.6);
float edgeR = r + lobe;
float puddle = 1.0 - smoothstep(0.75, 0.845 + aa * 2.5, edgeR);
float shoreline = (1.0 - smoothstep(0.0, 0.045 + aa * 2.0, abs(edgeR - 0.79))) * (0.7 + 0.3 * sin(ang * 7.0 + t * 2.2));

// Animated 3x3 Voronoi bubbling toxic caustic cells
float2 warp = 0.13 * sin(p.yx * 4.6 + t * 1.15) + 0.045 * sin(p.xy * 11.0 - t * 1.8);
float2 field = p * 3.6 + warp + float2(17.3, 23.7);
float2 fCell = floor(field);
float2 fLocal = field - fCell;
float d1 = 9.0;
float d2 = 9.0;
float3 bestRnd = float3(0.5, 0.5, 0.5);
[unroll] for (int i = 0; i < 9; ++i)
{
    float2 off = float2(i % 3, i / 3) - 1.0;
    float2 cellP = fCell + off;
    float3 rnd = frac(sin(float3(
        dot(cellP, float2(127.1, 311.7)),
        dot(cellP, float2(269.5, 183.3)),
        dot(cellP, float2(419.2, 371.9))
    )) * 43758.5453);
    float2 jitter = 0.24 + 0.52 * (0.5 + 0.5 * sin(t * (0.9 + rnd.z * 0.65) + rnd.xy * 6.2831853));
    float2 delta = off + jitter - fLocal;
    float d = dot(delta, delta);
    if (d < d1)
    {
        d2 = d1;
        d1 = d;
        bestRnd = rnd;
    }
    else if (d < d2)
    {
        d2 = d;
    }
}
float dist1 = sqrt(max(d1, 1e-5));
float dist2 = sqrt(max(d2, 1e-5));
float cellGap = dist2 - dist1;
float causticWeb = 1.0 - smoothstep(0.015, 0.11 + aa * 2.5, cellGap);

// Rising & popping toxic spore bubbles strictly nested inside each Voronoi cell
float bPhase = frac(t * (0.38 + 0.30 * bestRnd.x) + bestRnd.y);
float bRad = lerp(0.04, 0.23, smoothstep(0.0, 0.80, bPhase));
float bLife = smoothstep(0.0, 0.14, bPhase) * (1.0 - smoothstep(0.76, 0.94, bPhase)) * smoothstep(0.03, 0.13, cellGap);
float bubbleRing = (1.0 - smoothstep(0.012, 0.048 + aa * 2.0, abs(dist1 - bRad))) * bLife;
float bubbleDome = (1.0 - smoothstep(bRad * 0.2, bRad, dist1)) * bLife * 0.42;

// Concentric rising sanctuary healing pulse rings (crisp, non-obscuring)
float healPhase = frac(r * 2.1 - t * 0.55);
float healWave = (1.0 - smoothstep(0.0, 0.055 + aa * 1.5, abs(healPhase - 0.5))) * (1.0 - smoothstep(0.55, 0.80, edgeR));

// Crisp soft glowing '+' plus-cross sanctuary healing glyphs drifting inside the puddle
float2 crossTile = p * 2.85 + float2(0.06 * sin(t * 1.4), -t * 0.24) + float2(11.3, 19.7);
float2 cId = floor(crossTile);
float2 cUV = crossTile - cId - 0.5;
float3 crnd = frac(sin(float3(
    dot(cId, float2(127.1, 311.7)),
    dot(cId, float2(269.5, 183.3)),
    dot(cId, float2(113.5, 271.9))
)) * 43758.5453);
float2 cPos = cUV - (crnd.xy - 0.5) * 0.22;
cPos.x += 0.04 * sin(t * 2.2 + crnd.z * 6.2831853);
float2 ac = abs(cPos);
float armLen = 0.135 + 0.035 * crnd.z;
float armThk = 0.036;
float barH = max(ac.x - armLen, ac.y - armThk);
float barV = max(ac.x - armThk, ac.y - armLen);
float plusSDF = min(barH, barV);
float cellClip = smoothstep(0.49, 0.32, max(abs(cUV.x), abs(cUV.y)));
float cPulse = (0.50 + 0.50 * sin(t * 3.0 + crnd.x * 6.2831853)) * cellClip;
float plusCore = (1.0 - smoothstep(-0.012, 0.016 + aa * 2.5, plusSDF)) * cPulse;
float plusHalo = exp(-max(plusSDF, 0.0) / 0.036) * 0.45 * cPulse;
// Central sanctuary '+' emblem
float2 ap0 = abs(p);
float centerPlusSDF = min(max(ap0.x - 0.135, ap0.y - 0.034), max(ap0.x - 0.034, ap0.y - 0.135));
float centerPlus = (1.0 - smoothstep(-0.008, 0.014 + aa * 2.0, centerPlusSDF)) * (0.72 + 0.28 * sin(t * 3.4));
float centerPlusHalo = exp(-max(centerPlusSDF, 0.0) / 0.042) * 0.45;
float healGlyph = saturate((plusCore * 0.95 + plusHalo * 0.5) * step(0.35, crnd.z) * smoothstep(0.22, 0.36, r) + centerPlus * 0.95 + centerPlusHalo * 0.5) * (1.0 - smoothstep(0.62, 0.78, edgeR));

// Deep bog-emerald viscous base + vivid acid-lime caustics + warm mint-gold sanctuary glyphs
float3 bogDeep = RingColor.rgb * float3(0.14, 0.34, 0.18);
float3 acidLime = RingColor.rgb * (1.35 + 0.55 * fill);
float3 healMintGold = lerp(SecondaryColor.rgb, float3(1.0, 0.95, 0.58), 0.42) * 2.25;

float3 col = lerp(bogDeep, acidLime, saturate(causticWeb * 0.72 + bubbleDome * 0.6 + 0.18 * (1.0 - dist1)));
col += RingColor.rgb * (bubbleRing * 1.9 + shoreline * 1.65);
col += healMintGold * (healWave * 0.42 + healGlyph * 1.15);

float quadMask = 1.0 - smoothstep(0.94, 0.99, r);
float alpha = saturate(
    puddle * (0.48 + 0.24 * causticWeb + 0.28 * bubbleRing + 0.18 * fill) +
    shoreline * 0.72 +
    puddle * (healWave * 0.28 + healGlyph * 0.65)
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 3. M_VfxSkyTarget — Solaris Starfall / Meteor Celestial Astrolabe Lock-On
# ---------------------------------------------------------------------------
HLSL_SKY_TARGET = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Outer notched celestial compass ring (CW rotation)
float aOut = ang + t * 0.55;
float outRingBase = 1.0 - smoothstep(0.0, 0.017 + aa * 1.8, abs(r - 0.88));
float outRingThin = 1.0 - smoothstep(0.0, 0.009 + aa * 1.4, abs(r - 0.835));
float notch12 = smoothstep(0.76, 0.93, cos(aOut * 12.0));
float tick36 = smoothstep(0.84, 0.96, cos(aOut * 36.0));
float outNotches = notch12 * smoothstep(0.81, 0.83, r) * (1.0 - smoothstep(0.91, 0.935, r));
float outTicks = tick36 * smoothstep(0.84, 0.855, r) * (1.0 - smoothstep(0.895, 0.91, r));
// 4 cardinal diamond pointers on outer compass
float a4 = frac((aOut / 6.2831853) * 4.0 + 0.5) - 0.5;
float2 cardP = float2(r - 0.88, a4 * 1.5707963 * r);
float cardinalDiamond = 1.0 - smoothstep(0.042, 0.056 + aa * 2.0, abs(cardP.x) + abs(cardP.y));

// Inner counter-rotating arcane astrolabe ring (CCW rotation)
float aIn = ang - t * 0.95;
float inArcMask = smoothstep(-0.15, 0.12, sin(aIn * 4.0));
float inRingA = (1.0 - smoothstep(0.0, 0.015 + aa * 1.6, abs(r - 0.56))) * (0.45 + 0.55 * inArcMask);
float inRingB = (1.0 - smoothstep(0.0, 0.008 + aa * 1.4, abs(r - 0.515))) * inArcMask;
float inNotch8 = smoothstep(0.84, 0.96, cos(aIn * 8.0)) * smoothstep(0.50, 0.52, r) * (1.0 - smoothstep(0.59, 0.615, r));

// 8 converging radiant beams pointing toward center
float a8 = abs(frac(((ang + t * 0.22) / 6.2831853) * 8.0) - 0.5) * 2.0; // 0 along each of 8 rays
float beamWidth = lerp(0.022, 0.075, r);
float beams = (1.0 - smoothstep(0.0, beamWidth + aa * 2.5, a8 * max(r, 0.12)))
            * smoothstep(0.10, 0.22, r) * (1.0 - smoothstep(0.84, 0.90, r));
float beamPulse = 0.55 + 0.55 * sin(r * 16.0 + t * 7.5);
beams *= beamPulse * (0.55 + 0.65 * fill);

// Imploding lock-on 8-point star ring shrinking from r=0.92 down to r=0.15 as FillProgress 0->1
float lockBaseR = lerp(0.92, 0.15, pow(max(fill, 1e-4), 1.1));
float starTip = pow(abs(cos(ang * 4.0 - t * 1.6)) + 1e-4, 1.7);
float lockStarR = lockBaseR + 0.058 * (starTip - 0.42);
float lockDist = abs(r - lockStarR);
float lockRing = exp(-lockDist / max(0.014, aa * 1.5)) * (1.05 + 0.65 * fill);
float lockFill = (1.0 - smoothstep(lockStarR - 0.04, lockStarR + 0.02, r)) * (0.14 + 0.26 * fill);

// Scorching white-gold solar flare igniting at center near FillProgress > 0.75
float flareAmt = smoothstep(0.62, 1.0, fill);
float coreOrb = exp(-r / lerp(0.075, 0.18, flareAmt)) * (0.45 + 1.65 * flareAmt);
float2 rotP = float2(p.x * cos(t * 1.6) - p.y * sin(t * 1.6), p.x * sin(t * 1.6) + p.y * cos(t * 1.6));
float cross4 = exp(-abs(rotP.x) / 0.018) * exp(-abs(rotP.y) / lerp(0.16, 0.58, flareAmt))
             + exp(-abs(rotP.y) / 0.018) * exp(-abs(rotP.x) / lerp(0.16, 0.58, flareAmt));
float solarFlare = (coreOrb + cross4 * (0.35 + 1.35 * flareAmt)) * (0.35 + 1.25 * flareAmt);

float astrolabe = saturate(outRingBase + outRingThin * 0.65 + outNotches * 0.95 + outTicks * 0.5 + cardinalDiamond + inRingA + inRingB * 0.7 + inNotch8 * 0.85);

float3 col = RingColor.rgb * (lockFill * 1.25 + beams * 1.95 + astrolabe * (1.45 + 0.55 * fill));
col += lerp(RingColor.rgb, SecondaryColor.rgb, 0.72) * lockRing * 2.35;
col += SecondaryColor.rgb * (cardinalDiamond * 1.6 + solarFlare * 3.4);

float quadMask = 1.0 - smoothstep(0.945, 0.992, r);
float alpha = saturate(
    astrolabe * 0.86 +
    beams * 0.58 +
    lockRing * 0.92 +
    lockFill +
    solarFlare * 0.95
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 4. M_VfxLightningSigil — Crackling Forked Plasma Sky-Lightning Ground Sigil
# ---------------------------------------------------------------------------
HLSL_LIGHTNING_SIGIL = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Rapid 18 Hz electric flicker seed
float stepT = floor(t * 18.0);
float subFlicker = 0.78 + 0.22 * sin(t * 53.0);

// 6 jagged branching electric plasma arcs radiating from center to rim
float boltCore = 0.0;
float boltCorona = 0.0;
float boltReach = lerp(0.50, 0.91, fill);
[unroll] for (int i = 0; i < 6; ++i)
{
    float fi = (float)i;
    float seed = fi * 13.7 + stepT * 7.31;
    float aJitter = (frac(sin(seed * 12.9898) * 43758.5453) - 0.5) * 0.34;
    float a0 = fi * 1.04719755 + aJitter + t * 0.18;
    float cs = cos(a0);
    float sn = sin(a0);
    float2 q = float2(p.x * cs + p.y * sn, -p.x * sn + p.y * cs);

    // Stepped jagged lightning spine along +X
    float seg = floor(q.x * 11.0);
    float segF = frac(q.x * 11.0);
    float j0 = frac(sin((seg + seed) * 91.7) * 43758.5453) - 0.5;
    float j1 = frac(sin((seg + 1.0 + seed) * 91.7) * 43758.5453) - 0.5;
    float env = smoothstep(0.02, 0.18, q.x) * (1.0 - smoothstep(boltReach - 0.14, boltReach + 0.02, q.x));
    float spineY = lerp(j0, j1, segF) * 0.21 * env;

    float inSpan = smoothstep(0.02, 0.08, q.x) * (1.0 - smoothstep(boltReach - 0.04, boltReach + 0.04, q.x));
    float dMain = abs(q.y - spineY);
    float mainC = exp(-dMain / max(0.011, aa * 1.1)) * inSpan;
    float mainG = exp(-dMain / 0.052) * inSpan;

    // Forked secondary plasma branch splitting off mid-bolt
    float forkSign = (i % 2 == 0) ? 1.0 : -1.0;
    float fx = q.x - 0.38;
    float fSeg = floor(fx * 13.0);
    float fSegF = frac(fx * 13.0);
    float fj0 = frac(sin((fSeg + seed + 31.1) * 73.1) * 29341.123) - 0.5;
    float fj1 = frac(sin((fSeg + 1.0 + seed + 31.1) * 73.1) * 29341.123) - 0.5;
    float forkY = spineY + forkSign * fx * 0.58 + lerp(fj0, fj1, fSegF) * 0.12;
    float inFork = smoothstep(0.0, 0.05, fx) * (1.0 - smoothstep(0.28, 0.42, fx)) * step(0.45, boltReach);
    float dFork = abs(q.y - forkY);
    float forkC = exp(-dFork / max(0.009, aa * 1.0)) * inFork * 0.78;
    float forkG = exp(-dFork / 0.038) * inFork * 0.65;

    boltCore = max(boltCore, max(mainC, forkC));
    boltCorona += (mainG + forkG) * 0.55;
}

// Outer segmented high-voltage arc ring with crackling sparks (seamless 360 wrap)
float ringSeg = floor(((ang + 3.14159265) / 6.2831853) * 32.0);
float ringSegNext = (ringSeg >= 31.0) ? 0.0 : (ringSeg + 1.0);
float ringSegF = frac(((ang + 3.14159265) / 6.2831853) * 32.0);
float rj0 = frac(sin((ringSeg + stepT * 5.3) * 63.1) * 31923.4) - 0.5;
float rj1 = frac(sin((ringSegNext + stepT * 5.3) * 63.1) * 31923.4) - 0.5;
float arcR = 0.875 + lerp(rj0, rj1, ringSegF) * 0.062;
float segGap = smoothstep(-0.32, 0.15, sin(ang * 6.0 - stepT * 1.7));
float outerArcCore = exp(-abs(r - arcR) / max(0.011, aa * 1.2)) * (0.45 + 0.55 * segGap);
float outerArcGlow = exp(-abs(r - arcR) / 0.055) * (0.4 + 0.6 * segGap);

// Crackling outer pinpoint sparks
float sparkCell = floor(((ang + 3.14159265) / 6.2831853) * 18.0);
float sparkLocalA = (frac(((ang + 3.14159265) / 6.2831853) * 18.0) - 0.5) * 0.34;
float spRnd = frac(sin((sparkCell + stepT * 11.7) * 47.3) * 19371.7);
float spR = 0.78 + spRnd * 0.16;
float sparks = exp(-length(float2(r - spR, sparkLocalA)) / 0.022) * step(0.55, spRnd);

// Bright white-blue ionized plasma core buildup as FillProgress -> 1
float corePulse = 0.8 + 0.25 * sin(t * 28.0);
float coreOrb = exp(-r / lerp(0.10, 0.24, fill)) * (0.45 + 1.25 * fill) * corePulse;
float coreHot = exp(-r / lerp(0.04, 0.11, fill)) * (0.5 + 1.3 * fill);
float fieldHaze = (1.0 - smoothstep(0.25, 0.90, r)) * (0.12 + 0.18 * fill);

float3 col = RingColor.rgb * (fieldHaze * 1.1 + (boltCorona + outerArcGlow) * 1.75 + coreOrb * 1.6);
col += SecondaryColor.rgb * ((boltCore + outerArcCore) * 3.8 + sparks * 4.2 + coreHot * 4.6) * subFlicker;

float quadMask = 1.0 - smoothstep(0.945, 0.992, r);
float alpha = saturate(
    fieldHaze +
    saturate(boltCorona) * 0.72 +
    boltCore * 0.96 +
    outerArcGlow * 0.68 +
    outerArcCore * 0.92 +
    sparks * 0.9 +
    coreOrb * 0.85
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 5. M_VfxSeismicFissure — Branching Molten Tectonic Ground Cracks & Rubble Rim
# ---------------------------------------------------------------------------
HLSL_SEISMIC_FISSURE = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Jagged shattered rocky/rubble-edge silhouette (angular chipped rock, not a smooth circle)
float chip5 = abs(frac((ang / 6.2831853) * 5.0 + 0.18) - 0.5) * 2.0;
float chip11 = abs(frac((ang / 6.2831853) * 11.0 + 0.63) - 0.5) * 2.0;
float rockJagged = (chip5 - 0.5) * 0.085 + (chip11 - 0.5) * 0.048 + 0.02 * sin(ang * 19.0 + 1.2);
float rockR = r + rockJagged;
float groundMask = 1.0 - smoothstep(0.81, 0.885 + aa * 2.0, rockR);
float rubbleRim = (1.0 - smoothstep(0.0, 0.055 + aa * 2.0, abs(rockR - 0.845))) * smoothstep(0.18, 0.65, chip11);

// Tectonic Voronoi fault network with angular zig-zag domain warp
float2 jaggedWarp = 0.14 * sin(p.yx * 6.8 + 0.6 * sin(p.xy * 13.0))
                  + 0.042 * sin(p.xy * 19.0 - p.yx * 15.0);
float2 field = p * 3.55 + jaggedWarp;
float2 fCell = floor(field);
float2 fLocal = frac(field);
float d1 = 9.0;
float d2 = 9.0;
[unroll] for (int i = 0; i < 9; ++i)
{
    float2 off = float2(i % 3, i / 3) - 1.0;
    float3 h = frac((fCell + off).xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    float2 jitter = frac((h.xx + h.yz) * h.zy);
    float2 delta = off + 0.14 + 0.72 * jitter - fLocal;
    float d = dot(delta, delta);
    d2 = min(d2, max(d1, d));
    d1 = min(d1, d);
}
float voroGap = sqrt(max(d2, 1e-5)) - sqrt(max(d1, 1e-5));

// 5 primary radial stress fractures radiating out from epicenter
float radAng = ang + 0.19 * sin(r * 12.0 + ang * 2.0) + 0.06 * sin(r * 27.0);
float radFold = abs(frac((radAng / 6.2831853) * 5.0) - 0.5) * 2.0;
float radCrackDist = radFold * max(r, 0.06);

// Cracks spread outward from center as FillProgress advances 0 -> 1
float spreadR = lerp(0.30, 0.94, smoothstep(0.0, 0.92, fill));
float spreadMask = 1.0 - smoothstep(spreadR - 0.16, spreadR + 0.02, rockR);
float stressFront = exp(-abs(rockR - spreadR) / 0.06) * groundMask * (0.45 + 0.55 * fill);

float crackWidth = lerp(0.055, 0.115, fill) * (1.15 - 0.45 * r);
float voroCrack = 1.0 - smoothstep(0.008, crackWidth + aa * 2.5, voroGap);
float voroCore = 1.0 - smoothstep(0.0, crackWidth * 0.38 + aa * 1.5, voroGap);
float radCrack = (1.0 - smoothstep(0.006, 0.048 + aa * 2.0, radCrackDist)) * (1.0 - smoothstep(0.72, 0.89, rockR));
float radCore = (1.0 - smoothstep(0.0, 0.018 + aa * 1.2, radCrackDist)) * (1.0 - smoothstep(0.70, 0.87, rockR));

float crackGlow = saturate(max(voroCrack, radCrack)) * spreadMask * groundMask;
float crackHot = saturate(max(voroCore, radCore)) * spreadMask * groundMask;
float epicenter = exp(-r / lerp(0.06, 0.11, fill)) * (0.65 + 0.45 * fill);

// Subterranean magma pulse surging beneath dark scorched tectonic plates
float magmaPulse = 0.78 + 0.28 * sin(t * 4.6 - r * 6.5);
float3 scorchedEarth = float3(0.055, 0.038, 0.032) + float3(0.04, 0.025, 0.015) * (1.0 - saturate(voroGap * 2.2));
float3 moltenVein = RingColor.rgb * (2.2 + 0.8 * fill) * magmaPulse;
float3 whiteHot = SecondaryColor.rgb * (3.9 + 1.1 * fill) * magmaPulse;

float3 col = scorchedEarth * groundMask;
col = lerp(col, moltenVein, saturate(crackGlow * 0.95 + epicenter * 0.85));
col += whiteHot * saturate(crackHot + epicenter * 0.75);
col += RingColor.rgb * (stressFront * 1.65 + rubbleRim * 0.95 * (0.45 + 0.55 * fill));

float quadMask = 1.0 - smoothstep(0.945, 0.992, r);
float alpha = saturate(
    groundMask * (0.58 + 0.22 * (1.0 - r)) +
    crackGlow * 0.95 +
    rubbleRim * 0.78 +
    stressFront * 0.65
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 6. M_VfxFrostShatter — Crystalline 6-Fold Glacial Ice Fractures & Snowflake Rim
# ---------------------------------------------------------------------------
HLSL_FROST_SHATTER = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Slow crystalline shimmer rotation
float rotA = t * 0.14;
float cs = cos(rotA);
float sn = sin(rotA);
float2 rp = float2(p.x * cs - p.y * sn, p.x * sn + p.y * cs);

// 6-fold sector folding into 30-degree crystalline wedge
float2 q = abs(rp);
float2 foldAxis = float2(-0.5, 0.8660254);
q -= 2.0 * max(0.0, dot(q, foldAxis)) * foldAxis;
q.y = abs(q.y);

// Faceted 6-point & 12-point crystal ice rim spikes (NOT a smooth circle!)
float sectorAng = atan2(q.y, q.x + 1e-5); // [0, pi/6]
float spike12 = abs(frac(sectorAng / 0.2617994) - 0.5) * 2.0;
float facetEdgeR = lerp(0.75, 0.915, 1.0 - sectorAng / 0.5235988) - 0.042 * spike12;
float iceBody = 1.0 - smoothstep(facetEdgeR - 0.03, facetEdgeR + aa * 2.0, r);
float crystalRim = (1.0 - smoothstep(0.0, 0.024 + aa * 2.0, abs(r - facetEdgeR))) * (0.75 + 0.25 * (1.0 - spike12));

// 6-fold crystalline snowflake star & barbed frost-crystal veins racing outward with FillProgress
float crystalReach = lerp(0.46, 0.90, fill);
float2 forkDir = float2(0.58, 0.8146);
// Primary crystal spire stem
float stemD = length(q - float2(clamp(q.x, 0.0, crystalReach), 0.0)) - 0.020;
// Three barbed frost chevron pairs along each spire
float2 b1 = q - float2(crystalReach * 0.34, 0.0);
float d1 = length(b1 - forkDir * clamp(dot(b1, forkDir), 0.0, crystalReach * 0.22)) - 0.015;
float2 b2 = q - float2(crystalReach * 0.60, 0.0);
float d2 = length(b2 - forkDir * clamp(dot(b2, forkDir), 0.0, crystalReach * 0.27)) - 0.015;
float2 b3 = q - float2(crystalReach * 0.80, 0.0);
float d3 = length(b3 - forkDir * clamp(dot(b3, forkDir), 0.0, crystalReach * 0.16)) - 0.012;
// Inner hexagonal crystal collar
float hexDist = max(q.x * 0.8660254 + q.y * 0.5, q.x) - lerp(0.24, 0.34, fill);
float hexRing = abs(hexDist) - 0.014;
float snowflakeSDF = min(min(stemD, min(d1, d2)), min(d3, hexRing));
float snowflakeInk = 1.0 - smoothstep(-aa * 0.8, aa * 1.4, snowflakeSDF);
float snowflakeGlow = exp(-max(snowflakeSDF, 0.0) / 0.048) * (0.55 + 0.45 * fill);

// Internal glacial shard fracture planes (3x3 Voronoi)
float2 vField = rp * 4.4;
float2 vCell = floor(vField);
float2 vLocal = frac(vField);
float vd1 = 9.0;
float vd2 = 9.0;
[unroll] for (int i = 0; i < 9; ++i)
{
    float2 off = float2(i % 3, i / 3) - 1.0;
    float3 h = frac((vCell + off).xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    float2 jitter = frac((h.xx + h.yz) * h.zy);
    float2 delta = off + 0.18 + 0.64 * jitter - vLocal;
    float d = dot(delta, delta);
    vd2 = min(vd2, max(vd1, d));
    vd1 = min(vd1, d);
}
float fracVeins = (1.0 - smoothstep(0.010, 0.055 + aa * 2.5, vd2 - vd1)) * iceBody * (1.0 - smoothstep(crystalReach - 0.05, crystalReach + 0.08, r));

// Gleaming diamond-white crystal glints sweeping across facets
float glintWave = sin(ang * 6.0 + r * 14.0 - t * 3.8) * sin(q.x * 24.0 - q.y * 18.0 + t * 2.5);
float glints = pow(saturate(glintWave) + 1e-4, 5.0) * iceBody;

float3 glacialDeep = RingColor.rgb * float3(0.18, 0.48, 0.82);
float3 glacialBright = lerp(RingColor.rgb * 1.35, SecondaryColor.rgb, 0.35);
float3 diamondWhite = SecondaryColor.rgb * (2.6 + 0.9 * fill);

float3 col = lerp(glacialDeep, glacialBright, saturate(0.32 + 0.48 * vd1 + 0.35 * snowflakeGlow)) * iceBody;
col += lerp(RingColor.rgb, SecondaryColor.rgb, 0.65) * (fracVeins * 1.65 + crystalRim * 2.25);
col += diamondWhite * (snowflakeInk * 1.45 + glints * 2.4);

float quadMask = 1.0 - smoothstep(0.945, 0.992, r);
float alpha = saturate(
    iceBody * (0.34 + 0.24 * vd1 + 0.18 * fill) +
    fracVeins * 0.55 +
    crystalRim * 0.88 +
    snowflakeGlow * 0.45 +
    snowflakeInk * 0.95 +
    glints * 0.65
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 7. M_VfxVoidSeal — Counter-Rotating Occult 6-Point Star & Moon-Crescent Seal
# ---------------------------------------------------------------------------
HLSL_VOID_SEAL = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Two counter-rotating equilateral triangles forming a rotating occult Hexagram
const float sq3 = 1.7320508;
float triR = 0.575; // circumradius = 2*triR/sqrt(3) = 0.664

// Triangle A (rotates CW)
float aA = t * 0.45;
float cA = cos(aA);
float sA = sin(aA);
float2 qA = float2(p.x * cA - p.y * sA, p.x * sA + p.y * cA);
qA.x = abs(qA.x) - triR;
qA.y = qA.y + triR / sq3;
if (qA.x + sq3 * qA.y > 0.0) qA = float2(qA.x - sq3 * qA.y, -sq3 * qA.x - qA.y) * 0.5;
qA.x -= clamp(qA.x, -2.0 * triR, 0.0);
float triDistA = -length(qA) * (qA.y < 0.0 ? -1.0 : 1.0);

// Triangle B (counter-rotates CCW, offset by pi to form crisp 6-point star)
float aB = -t * 0.45 + 3.14159265;
float cB = cos(aB);
float sB = sin(aB);
float2 qB = float2(p.x * cB - p.y * sB, p.x * sB + p.y * cB);
qB.x = abs(qB.x) - triR;
qB.y = qB.y + triR / sq3;
if (qB.x + sq3 * qB.y > 0.0) qB = float2(qB.x - sq3 * qB.y, -sq3 * qB.x - qB.y) * 0.5;
qB.x -= clamp(qB.x, -2.0 * triR, 0.0);
float triDistB = -length(qB) * (qB.y < 0.0 ? -1.0 : 1.0);

float hexLineDist = min(abs(triDistA), abs(triDistB));
float hexLine = 1.0 - smoothstep(0.008, 0.022 + aa * 1.8, hexLineDist);
float hexGlow = exp(-hexLineDist / 0.055) * (0.65 + 0.55 * fill);
float hexInside = 1.0 - smoothstep(-0.02, 0.02, min(triDistA, triDistB));

// 6 orbiting open crescent moon arcs around the outer perimeter
float mAng = ang + t * 0.24;
float sectorStep = 1.04719755; // pi / 3
float localA = mAng - sectorStep * floor(mAng / sectorStep + 0.5);
float2 mp = float2(r * cos(localA) - 0.805, r * sin(localA));
float moonOuter = length(mp) - 0.078;
float moonCut = length(mp - float2(-0.048, 0.0)) - 0.070;
float crescentSDF = max(moonOuter, -moonCut);
float crescents = 1.0 - smoothstep(-0.004, 0.010 + aa * 1.6, crescentSDF);
float crescentGlow = exp(-max(crescentSDF, 0.0) / 0.020) * 0.62;

// Outer ritual circle + inscribed inner void sigil ring
float outerCircle = 1.0 - smoothstep(0.0, 0.015 + aa * 1.5, abs(r - 0.915));
float midCircle = (1.0 - smoothstep(0.0, 0.010 + aa * 1.4, abs(r - 0.675))) * (0.65 + 0.35 * sin(ang * 12.0 - t * 2.2));
float innerCircle = 1.0 - smoothstep(0.0, 0.013 + aa * 1.5, abs(r - 0.315));
float rings = saturate(outerCircle + midCircle * 0.72 + innerCircle * 0.85);

// Swirling dark-violet nebula mist inside the seal (pinch-free near center)
float swirlA = sin(ang * 3.0 + r * 7.5 - t * 2.3) * smoothstep(0.04, 0.32, r);
float swirlB = sin(p.x * 5.2 + sin(p.y * 5.8 - t * 1.6) * 1.4) * cos(p.y * 4.8 + t * 1.1);
float mist = saturate(0.45 + 0.32 * swirlA + 0.34 * swirlB) * (1.0 - smoothstep(0.58, 0.92, r));

// Sharp glowing arcane flash surging as FillProgress -> 1
float surge = smoothstep(0.68, 1.0, fill);
float coreFlash = exp(-r / lerp(0.11, 0.34, surge)) * (0.20 + 1.45 * surge);

float3 abyssDark = float3(0.042, 0.008, 0.098);
float3 occultViolet = RingColor.rgb * (1.25 + 0.85 * fill);
float3 moonFlash = SecondaryColor.rgb * (1.95 + 2.25 * surge);

float3 col = lerp(abyssDark, RingColor.rgb * 0.52, mist * 0.75) * (1.0 - smoothstep(0.84, 0.94, r));
col += occultViolet * (hexGlow * 0.65 + rings * 0.95 + crescentGlow * 0.75 + hexInside * 0.16 * fill);
col += lerp(occultViolet, moonFlash, 0.45 + 0.55 * surge) * (hexLine * 1.15 + crescents * 1.35);
col += moonFlash * coreFlash;

float quadMask = 1.0 - smoothstep(0.945, 0.992, r);
float alpha = saturate(
    (1.0 - smoothstep(0.84, 0.93, r)) * (0.42 + 0.28 * mist + 0.16 * hexInside) +
    hexGlow * 0.55 +
    hexLine * 0.95 +
    crescents * 0.95 +
    crescentGlow * 0.45 +
    rings * 0.82 +
    coreFlash * 0.85
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 8. M_VfxMagmaPool — Flowing Incandescent Lava with Floating Obsidian Crust
# ---------------------------------------------------------------------------
HLSL_MAGMA_POOL = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Organic ragged molten lava puddle silhouette
float ragged = 0.062 * sin(ang * 4.0 + 0.5)
             + 0.042 * sin(ang * 7.0 - t * 0.35 + 1.4)
             + 0.025 * sin(ang * 11.0 + 2.1)
             + 0.014 * sin(ang * 17.0 - t * 0.7);
float edgeR = r + ragged;
float poolMask = 1.0 - smoothstep(0.75, 0.855 + aa * 2.5, edgeR);
float hotRim = (1.0 - smoothstep(0.0, 0.055 + aa * 2.0, abs(edgeR - 0.80))) * (0.72 + 0.28 * sin(ang * 9.0 + t * 2.1));

// Slowly drifting Voronoi basalt/obsidian crust plates separated by molten magma rivers
float2 flowWarp = 0.16 * sin(p.yx * 3.4 + t * 0.52) + 0.050 * sin(p.xy * 8.5 - t * 0.9);
float2 field = p * 3.05 + float2(t * 0.11, t * 0.08) + flowWarp + float2(19.3, 27.1);
float2 fCell = floor(field);
float2 fLocal = field - fCell;
float d1 = 9.0;
float d2 = 9.0;
float plateSeed = 0.0;
[unroll] for (int i = 0; i < 9; ++i)
{
    float2 off = float2(i % 3, i / 3) - 1.0;
    float2 cellP = fCell + off;
    float3 rnd = frac(sin(float3(
        dot(cellP, float2(127.1, 311.7)),
        dot(cellP, float2(269.5, 183.3)),
        dot(cellP, float2(419.2, 371.9))
    )) * 43758.5453);
    float2 drift = 0.24 + 0.52 * (0.5 + 0.5 * sin(t * (0.35 + 0.25 * rnd.z) + rnd.xy * 6.2831853));
    float2 delta = off + drift - fLocal;
    float d = dot(delta, delta);
    plateSeed = (d < d1) ? rnd.z : plateSeed;
    d2 = min(d2, max(d1, d));
    d1 = min(d1, d);
}
float riverGap = sqrt(max(d2, 1e-5)) - sqrt(max(d1, 1e-5));

// Crust islands vs blazing incandescent lava rivers
float riverWidth = lerp(0.17, 0.27, fill);
float lavaRiver = 1.0 - smoothstep(riverWidth * 0.22, riverWidth + aa * 2.5, riverGap);
float whiteHotSeam = 1.0 - smoothstep(0.0, riverWidth * 0.34 + aa * 1.5, riverGap);
float crustMask = smoothstep(riverWidth * 0.52, riverWidth * 1.15, riverGap);

// Shimmering convective heat waves inside the molten channels
float heatWave = 0.72 + 0.28 * sin(dot(p, float2(10.0, 7.5)) - t * 3.4 + flowWarp.x * 5.0);

// Rising pinpoint ember sparks drifting across the lava surface
float2 emberGrid = p * 5.5 + float2(0.18 * sin(t * 1.3), -t * 0.65);
float2 eId = floor(emberGrid);
float2 eUV = frac(emberGrid) - 0.5;
float3 eh = frac(eId.xyx * float3(0.137, 0.193, 0.119));
eh += dot(eh, eh.yzx + 19.7);
float3 ernd = frac((eh.xxy + eh.yzz) * eh.zyx);
float2 ePos = eUV - (ernd.xy - 0.5) * 0.52;
float eBlink = pow(saturate(0.5 + 0.5 * sin(t * (4.5 + ernd.z * 4.0) + ernd.x * 6.2831853)) + 1e-4, 2.4);
float embers = (1.0 - smoothstep(0.02, 0.11, length(ePos))) * step(0.58, ernd.z) * eBlink * poolMask;

// Composite dark cooling obsidian plates floating over blazing orange-gold magma
float3 obsidian = float3(0.036, 0.020, 0.022) + float3(0.028, 0.012, 0.008) * plateSeed;
float3 magmaMid = RingColor.rgb * (2.15 + 0.65 * fill) * heatWave;
float3 magmaHot = SecondaryColor.rgb * (3.7 + 0.9 * fill) * heatWave;

float3 col = lerp(magmaMid, obsidian, crustMask * 0.94);
col += magmaMid * lavaRiver * 0.35 + magmaHot * whiteHotSeam;
col += lerp(RingColor.rgb, SecondaryColor.rgb, 0.45) * hotRim * 1.85;
col += SecondaryColor.rgb * embers * 4.2;

float quadMask = 1.0 - smoothstep(0.94, 0.99, r);
float alpha = saturate(
    poolMask * (0.84 + 0.12 * crustMask) +
    hotRim * 0.78 +
    embers * 0.9
);
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 9. M_VfxShockwaveRing — Stylized Eroded Noise Shockwave Ring w/ Hot Crest
# ---------------------------------------------------------------------------
HLSL_SHOCKWAVE_RING = r"""
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = atan2(p.y, p.x + 1e-5);
float aa = clamp(max(length(ddx(p)), length(ddy(p))), 0.002, 0.04);
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float t = TimeSec + ZoneAge * 0.25;

// Procedural polar noise streaks & energy flares tearing radially off the trailing edge
float n1 = 0.5 + 0.5 * sin(ang * 11.0 + sin(ang * 5.0 + t * 2.2) * 1.45);
float n2 = 0.5 + 0.5 * sin(ang * 23.0 - r * 10.0 - t * 6.2 + n1 * 2.3);
float n3 = 0.5 + 0.5 * sin(ang * 39.0 + r * 15.0 - t * 9.5);
float polarStreak = saturate(n1 * 0.45 + n2 * 0.37 + n3 * 0.18);
float sharpFlares = pow(max(polarStreak, 1e-4), 1.65);

// Stylized jagged leading shock-crest (NOT a uniform smooth donut!)
float crestJitter = (n1 - 0.5) * 0.052 + (n2 - 0.5) * 0.030;
float frontR = lerp(0.83, 0.90, fill) + crestJitter;
float behindFront = frontR - r; // >0 inside trailing wake, <0 ahead of shock

// Serrated radial flame/energy wake tearing backward with carved erosion pockets
float wakeLen = lerp(0.42, 0.26, fill) * (0.35 + 1.05 * sharpFlares);
float aheadCut = 1.0 - smoothstep(-0.006, 0.016 + aa * 1.6, -behindFront);
float tailFade = 1.0 - smoothstep(wakeLen * 0.18, wakeLen, behindFront);
float wakeBand = aheadCut * tailFade * step(-0.02, behindFront);

// Cellular erosion holes opening inside the trailing shockwave as FillProgress advances 0 -> 1
float pocketNoise = 0.5 + 0.5 * sin(ang * 17.0 + r * 22.0 - t * 5.0) * cos(ang * 9.0 - r * 16.0 + t * 3.4);
float erodeMetric = polarStreak * 0.62 + pocketNoise * 0.38 - smoothstep(0.0, wakeLen, max(behindFront, 0.0)) * 0.32;
float erodeCut = lerp(0.18, 0.72, pow(max(fill, 1e-4), 1.25));
float erodedWake = wakeBand * smoothstep(erodeCut - 0.14, erodeCut + 0.08, erodeMetric);

// Secondary broken inner kinetic echo arc
float echoR = frontR - lerp(0.17, 0.13, fill);
float echoArc = exp(-abs(r - echoR) / 0.016) * smoothstep(0.35, 0.75, polarStreak) * (1.0 - smoothstep(0.65, 0.95, fill));

// Razor-bright incandescent leading shock-crest (crisp, never washes out the colored wake!)
float crestBreak = smoothstep(lerp(-0.10, 0.48, fill), lerp(0.18, 0.80, fill), polarStreak);
float leadingCrest = exp(-abs(behindFront) / max(0.012, aa * 1.3)) * (0.52 + 0.48 * crestBreak);
float leadingHalo = exp(-abs(behindFront - 0.025) / 0.048) * aheadCut * (0.42 + 0.58 * sharpFlares);

// Overall clean end-of-burst dissipation (vivid at default FillProgress=0.65, vanishes cleanly at 1.0)
float lifeFade = 1.0 - smoothstep(0.80, 1.0, fill);

float3 flameDeep = RingColor.rgb * float3(0.95, 0.48, 0.18);
float3 col = lerp(flameDeep, RingColor.rgb * 1.95, saturate(sharpFlares * 0.8 + leadingHalo * 0.5)) * (erodedWake * 1.55 + leadingHalo * 1.25 + echoArc * 1.35);
col += SecondaryColor.rgb * (leadingCrest * 2.75 + erodedWake * pow(max(sharpFlares, 1e-4), 2.5) * 0.55);

float quadMask = 1.0 - smoothstep(0.945, 0.992, r);
float alpha = saturate(erodedWake * 0.88 + leadingHalo * 0.58 + echoArc * 0.65 + leadingCrest * 0.96) * lifeFade;
return float4(col, alpha * quadMask * fade);
"""

# ---------------------------------------------------------------------------
# 10. M_VfxPropEmissive — Stylized Fresnel Translucent Emissive for 3D Meshes
# ---------------------------------------------------------------------------
HLSL_PROP_EMISSIVE = r"""
float3 N = normalize(NormalWS + float3(0.0, 0.0, 1e-5));
float3 V = normalize(CamVecWS + float3(0.0, 0.0, 1e-5));
float ndotv = abs(dot(N, V));
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float boost = max(EmissiveBoost, 0.0);

// Fresnel core + luminous stylized rim silhouette
float rim = pow(saturate(1.0 - ndotv) + 1e-4, 2.15);
float hotRim = pow(saturate(1.0 - ndotv) + 1e-4, 4.5);
float upShade = saturate(N.z * 0.5 + 0.5);

// Flowing energy veins along UV + subtle pulse
float wave = 0.5 + 0.5 * sin(UV.y * 14.0 - TimeSec * 4.8 + sin(UV.x * 12.566 + TimeSec * 2.2) * 1.25);
float veins = pow(saturate(wave) + 1e-4, 2.8);
float pulse = 0.88 + 0.16 * sin(TimeSec * 5.2 + UV.y * 6.2831853);

float3 bodyCol = lerp(RingColor.rgb, SecondaryColor.rgb, saturate(rim * 0.72 + veins * 0.32 + fill * 0.42));
float3 col = bodyCol * boost * (0.38 + 0.85 * rim + 0.36 * veins + 0.22 * upShade) * pulse;
col += SecondaryColor.rgb * hotRim * boost * (0.95 + 0.55 * fill);

float alpha = saturate(0.32 + 0.58 * rim + 0.22 * veins + 0.18 * fill) * fade;
return float4(col, alpha);
"""

# ---------------------------------------------------------------------------
# 11. M_VfxPropDarkCore — Event Horizon / Void Obsidian Core (Opaque Fresnel)
# ---------------------------------------------------------------------------
HLSL_PROP_DARK_CORE = r"""
float3 N = normalize(NormalWS + float3(0.0, 0.0, 1e-5));
float3 V = normalize(CamVecWS + float3(0.0, 0.0, 1e-5));
float ndotv = saturate(dot(N, V));
float fill = saturate(FillProgress);
float fade = saturate(FadeAlpha);
float boost = max(EmissiveBoost, 0.0);

// Pitch-black light-absorbing interior (~0.015) with intense glowing cosmic Fresnel rim
float rimWide = pow(saturate(1.0 - ndotv) + 1e-4, 3.1);
float rimRazor = pow(saturate(1.0 - ndotv) + 1e-4, 6.4);
float horizonShimmer = 0.80 + 0.28 * sin(UV.x * 18.8495 - TimeSec * 4.4 + sin(UV.y * 12.566 + TimeSec * 2.4) * 1.35);

float3 darkCore = float3(0.014, 0.010, 0.018);
float3 rimGlow = (RingColor.rgb * rimWide * 1.35 + SecondaryColor.rgb * rimRazor * 2.55)
               * horizonShimmer * boost * (0.72 + 0.68 * fill) * fade;
return darkCore + rimGlow;
"""


GROUND_SPECS = [
    {
        "name": "M_VfxGravityWell",
        "desc": "Solaris cosmic black hole gravity vortex",
        "code": HLSL_GRAVITY_WELL,
        "ring_color": (0.42, 0.16, 1.00, 1.0),
        "secondary_color": (0.24, 0.94, 1.00, 1.0),
    },
    {
        "name": "M_VfxSporePool",
        "desc": "Bramble mushroom caustic poison and sanctuary heal pool",
        "code": HLSL_SPORE_POOL,
        "ring_color": (0.36, 0.96, 0.14, 1.0),
        "secondary_color": (0.76, 1.00, 0.56, 1.0),
    },
    {
        "name": "M_VfxAcidPool",
        "desc": "Splash of bubbling acid with a burnt edge",
        "code": HLSL_ACID_POOL,
        "ring_color": (0.62, 1.00, 0.05, 1.0),
        "secondary_color": (0.95, 1.00, 0.45, 1.0),
    },
    {
        "name": "M_VfxSkyTarget",
        "desc": "Solaris starfall meteor celestial astrolabe lock-on",
        "code": HLSL_SKY_TARGET,
        "ring_color": (1.00, 0.66, 0.14, 1.0),
        "secondary_color": (1.00, 0.96, 0.72, 1.0),
    },
    {
        "name": "M_VfxLightningSigil",
        "desc": "Crackling forked plasma sky-lightning ground sigil",
        "code": HLSL_LIGHTNING_SIGIL,
        "ring_color": (0.24, 0.78, 1.00, 1.0),
        "secondary_color": (0.88, 0.97, 1.00, 1.0),
    },
    {
        "name": "M_VfxSeismicFissure",
        "desc": "Branching molten tectonic ground cracks and rubble rim",
        "code": HLSL_SEISMIC_FISSURE,
        "ring_color": (1.00, 0.34, 0.05, 1.0),
        "secondary_color": (1.00, 0.88, 0.36, 1.0),
    },
    {
        "name": "M_VfxFrostShatter",
        "desc": "Crystalline 6-fold glacial ice fractures and snowflake rim",
        "code": HLSL_FROST_SHATTER,
        "ring_color": (0.34, 0.86, 1.00, 1.0),
        "secondary_color": (0.88, 0.98, 1.00, 1.0),
    },
    {
        "name": "M_VfxVoidSeal",
        "desc": "Counter-rotating occult 6-point star and moon-crescent void seal",
        "code": HLSL_VOID_SEAL,
        "ring_color": (0.68, 0.14, 1.00, 1.0),
        "secondary_color": (0.96, 0.72, 1.00, 1.0),
    },
    {
        "name": "M_VfxMagmaPool",
        "desc": "Flowing incandescent lava with floating dark obsidian crust plates",
        "code": HLSL_MAGMA_POOL,
        "ring_color": (1.00, 0.28, 0.02, 1.0),
        "secondary_color": (1.00, 0.90, 0.34, 1.0),
    },
    {
        "name": "M_VfxShockwaveRing",
        "desc": "Stylized eroded polar noise shockwave ring with hot leading edge",
        "code": HLSL_SHOCKWAVE_RING,
        "ring_color": (1.00, 0.56, 0.14, 1.0),
        "secondary_color": (1.00, 0.96, 0.82, 1.0),
    },
]

PROP_SPECS = [
    {
        "name": "M_VfxPropEmissive",
        "desc": "Stylized Fresnel translucent emissive shader for 3D VFX meshes",
        "code": HLSL_PROP_EMISSIVE,
        "blend_mode": ue.BlendMode.BLEND_TRANSLUCENT,
        "two_sided": True,
        "out_dim": 4,
        "ring_color": (0.35, 0.85, 1.00, 1.0),
        "secondary_color": (0.95, 0.98, 1.00, 1.0),
    },
    {
        "name": "M_VfxPropDarkCore",
        "desc": "Event horizon and void obsidian opaque core with glowing Fresnel rim",
        "code": HLSL_PROP_DARK_CORE,
        "blend_mode": ue.BlendMode.BLEND_OPAQUE,
        "two_sided": False,
        "out_dim": 3,
        "ring_color": (0.58, 0.22, 1.00, 1.0),
        "secondary_color": (0.35, 0.95, 1.00, 1.0),
    },
]


def _get_or_create_material(path):
    assets = ue.EditorAssetLibrary
    mel = ue.MaterialEditingLibrary
    folder, name = path.rsplit("/", 1)
    if not assets.does_directory_exist(folder):
        assets.make_directory(folder)
    if assets.does_asset_exist(path):
        mat = assets.load_asset(path)
        if not isinstance(mat, ue.Material):
            raise RuntimeError(f"Expected Material at {path}, got {type(mat)}")
        mat.modify()
        mel.delete_all_material_expressions(mat)
        return mat
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, ue.Material, ue.MaterialFactoryNew()
    )
    if not mat:
        raise RuntimeError(f"Failed to create Material {path}")
    return mat


def _node(mat, kind, x, y, **props):
    mel = ue.MaterialEditingLibrary
    expr = mel.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
    if not expr:
        raise RuntimeError(f"Failed to create MaterialExpression{kind} on {mat.get_name()}")
    for key, value in props.items():
        expr.set_editor_property(key, value)
    return expr


def _connect(src, dst, dst_pin=""):
    if not ue.MaterialEditingLibrary.connect_material_expressions(src, "", dst, dst_pin):
        raise RuntimeError(f"Failed to connect {src.get_name()} -> {dst.get_name()}.{dst_pin}")


def _connect_output(src, prop):
    if not ue.MaterialEditingLibrary.connect_material_property(src, "", prop):
        raise RuntimeError(f"Failed to connect material output {prop}")


def _make_custom(mat, desc, code, out_dim, x, y, sources):
    pins = []
    for key in sources:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    out_type = getattr(ue.CustomMaterialOutputType, f"CMOT_FLOAT{out_dim}")
    shader = _node(
        mat,
        "Custom",
        x,
        y,
        inputs=pins,
        description=desc,
        code=code.strip(),
        output_type=out_type,
    )
    for key, src in sources.items():
        _connect(src, shader, key)
    return shader


def _compile_save_verify(mat, path):
    mel = ue.MaterialEditingLibrary
    assets = ue.EditorAssetLibrary
    mel.recompile_material(mat)
    if not assets.save_loaded_asset(mat, False):
        raise RuntimeError(f"Failed to save {path}")
    stats = mel.get_statistics(mat)
    err_exprs = mel.get_material_error_expressions(mat)
    if err_exprs:
        raise RuntimeError(f"Material {path} has {len(err_exprs)} error expressions!")
    scalars = sorted(str(n) for n in mel.get_scalar_parameter_names(mat))
    vectors = sorted(str(n) for n in mel.get_vector_parameter_names(mat))
    return {
        "path": path,
        "blend_mode": str(mat.get_editor_property("blend_mode")),
        "shading_model": str(mat.get_editor_property("shading_model")),
        "two_sided": bool(mat.get_editor_property("two_sided")),
        "scalars": scalars,
        "vectors": vectors,
        "error_expr_count": len(err_exprs),
        "ps_instructions": int(stats.num_pixel_shader_instructions),
        "vs_instructions": int(stats.num_vertex_shader_instructions),
    }


def _build_ground_material(spec):
    path = f"{VFX_DIR}/{spec['name']}"
    mat = _get_or_create_material(path)
    mat.set_editor_property("blend_mode", ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    sources = {
        "UV": _node(mat, "TextureCoordinate", -1250, -360),
        "TimeSec": _node(mat, "Time", -1250, -220),
        "RingColor": _node(
            mat,
            "VectorParameter",
            -1250,
            -60,
            parameter_name="RingColor",
            default_value=ue.LinearColor(*spec["ring_color"]),
        ),
        "SecondaryColor": _node(
            mat,
            "VectorParameter",
            -1250,
            140,
            parameter_name="SecondaryColor",
            default_value=ue.LinearColor(*spec["secondary_color"]),
        ),
        "FillProgress": _node(
            mat, "ScalarParameter", -1250, 340, parameter_name="FillProgress", default_value=0.65
        ),
        "ZoneAge": _node(
            mat, "ScalarParameter", -1250, 460, parameter_name="ZoneAge", default_value=0.0
        ),
        "FadeAlpha": _node(
            mat, "ScalarParameter", -1250, 580, parameter_name="FadeAlpha", default_value=1.0
        ),
    }

    shader = _make_custom(mat, spec["desc"], spec["code"], 4, -760, 80, sources)

    mask_rgb = _node(mat, "ComponentMask", -360, -40, r=True, g=True, b=True, a=False)
    _connect(shader, mask_rgb, "")
    _connect_output(mask_rgb, ue.MaterialProperty.MP_EMISSIVE_COLOR)

    mask_a = _node(mat, "ComponentMask", -360, 180, r=False, g=False, b=False, a=True)
    _connect(shader, mask_a, "")
    _connect_output(mask_a, ue.MaterialProperty.MP_OPACITY)

    return _compile_save_verify(mat, path)


def _build_prop_material(spec):
    path = f"{VFX_DIR}/{spec['name']}"
    mat = _get_or_create_material(path)
    mat.set_editor_property("blend_mode", spec["blend_mode"])
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", spec["two_sided"])

    sources = {
        "UV": _node(mat, "TextureCoordinate", -1280, -420),
        "TimeSec": _node(mat, "Time", -1280, -290),
        "NormalWS": _node(mat, "VertexNormalWS", -1280, -160),
        "CamVecWS": _node(mat, "CameraVectorWS", -1280, -30),
        "RingColor": _node(
            mat,
            "VectorParameter",
            -1280,
            110,
            parameter_name="RingColor",
            default_value=ue.LinearColor(*spec["ring_color"]),
        ),
        "SecondaryColor": _node(
            mat,
            "VectorParameter",
            -1280,
            310,
            parameter_name="SecondaryColor",
            default_value=ue.LinearColor(*spec["secondary_color"]),
        ),
        "FillProgress": _node(
            mat, "ScalarParameter", -1280, 500, parameter_name="FillProgress", default_value=0.5
        ),
        "FadeAlpha": _node(
            mat, "ScalarParameter", -1280, 620, parameter_name="FadeAlpha", default_value=1.0
        ),
        "EmissiveBoost": _node(
            mat, "ScalarParameter", -1280, 740, parameter_name="EmissiveBoost", default_value=3.2
        ),
    }

    shader = _make_custom(mat, spec["desc"], spec["code"], spec["out_dim"], -760, 120, sources)

    if spec["out_dim"] == 4:
        mask_rgb = _node(mat, "ComponentMask", -360, -20, r=True, g=True, b=True, a=False)
        _connect(shader, mask_rgb, "")
        _connect_output(mask_rgb, ue.MaterialProperty.MP_EMISSIVE_COLOR)

        mask_a = _node(mat, "ComponentMask", -360, 200, r=False, g=False, b=False, a=True)
        _connect(shader, mask_a, "")
        _connect_output(mask_a, ue.MaterialProperty.MP_OPACITY)
    else:
        _connect_output(shader, ue.MaterialProperty.MP_EMISSIVE_COLOR)

    return _compile_save_verify(mat, path)


def build_all(only=()):
    """only: names of the materials to build, all of them when empty"""
    les = ue.get_editor_subsystem(ue.LevelEditorSubsystem)
    if les and les.is_in_play_in_editor():
        raise RuntimeError("Refusing to build VFX materials while in Play-In-Editor (PIE).")

    results = []
    ground = [spec for spec in GROUND_SPECS if not only or spec["name"] in only]
    for spec in ground:
        results.append(_build_ground_material(spec))
    for spec in PROP_SPECS:
        if only and spec["name"] not in only:
            continue
        results.append(_build_prop_material(spec))

    expected_ground_scalars = ["FadeAlpha", "FillProgress", "ZoneAge"]
    expected_ground_vectors = ["RingColor", "SecondaryColor"]
    expected_prop_scalars = ["EmissiveBoost", "FadeAlpha", "FillProgress"]
    expected_prop_vectors = ["RingColor", "SecondaryColor"]

    contract_failures = []
    for i, item in enumerate(results):
        exp_s = expected_ground_scalars if i < len(ground) else expected_prop_scalars
        exp_v = expected_ground_vectors if i < len(ground) else expected_prop_vectors
        if item["scalars"] != exp_s or item["vectors"] != exp_v:
            contract_failures.append(
                f"{item['path']}: scalars={item['scalars']} (exp {exp_s}), "
                f"vectors={item['vectors']} (exp {exp_v})"
            )

    if contract_failures:
        raise RuntimeError("Parameter contract mismatch:\n" + "\n".join(contract_failures))

    return {
        "in_pie": False,
        "built_count": len(results),
        "materials": results,
    }


if __name__ == "__main__":
    build_all()
