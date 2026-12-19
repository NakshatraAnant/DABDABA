"""HLSL for the master materials (docs/07_Look_bible.md, wear rules). Plain text, so it can be tested outside the editor.

One surface function covers every master. The layers of each master in data/tables/look.json decide which blocks go in, so
glass never pays for rust. The full version runs on High and Ultra; the simple one only darkens wet surfaces (Standard).
"""

# World position is in centimetres. Up is the world normal's Z. Low is 1 at the foot of a wall and 0 at grime height.
NOISE = """
struct FDab
{
  float Hash(float2 P) { return frac(sin(dot(P, float2(127.1, 311.7))) * 43758.5453); }
  float Noise(float2 P)
  {
    float2 I = floor(P); float2 F = frac(P); F = F * F * (3.0 - 2.0 * F);
    return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + float2(1, 1)), F.x), F.y);
  }
  float2 Ring(float2 P, float T)
  {
    float2 Cell = floor(P); float2 D = frac(P) - 0.5; float Age = frac(T + Hash(Cell));
    float R = length(D); return D / max(R, 0.01) * sin(40.0 * (R - Age * 0.5)) * saturate(1.0 - abs(R - Age * 0.5) * 12.0) * (1.0 - Age);
  }
};
FDab Dab;
"""

START = """
float3 Colour = BaseMap * Tint;
float Rough = Orm.g * RoughnessScale;
float Metal = Orm.b;
float2 Bump = float2(0, 0);
float2 Ground = WorldPos.xy * 0.01;
float2 Wall = float2(WorldPos.x + WorldPos.y, WorldPos.z) * 0.01;
float Up = saturate(WorldNormal.z);
float Low = saturate(1.0 - (WorldPos.z - FootZ) / max(GrimeHeight, 1.0));
float Wet = Wetness * saturate(0.35 + 0.65 * Up + Rain);
"""

# Order matters: old wear first, then water on top of it.
BLOCKS = {
    "sun_fade": """
float Sunned = SunFade * saturate(0.5 * Up + 0.5 * saturate(WorldNormal.y));
Colour = lerp(Colour, dot(Colour, float3(0.3, 0.59, 0.11)).xxx * 1.15, Sunned * 0.6);
""",
    "peel": """
float Flake = smoothstep(0.62, 0.7, Dab.Noise(Wall * 3.0) * 0.6 + Dab.Noise(Wall * 11.0) * 0.4 + (Low - 0.5) * 0.1) * Peel;
Colour = lerp(Colour, UnderColour, Flake); Rough = lerp(Rough, 0.92, Flake);
""",
    "grime": """
float Dirty = Grime * saturate(Low * 1.2 + (1.0 - Orm.r) * 0.8) * (0.5 + 0.5 * Dab.Noise(Wall * 2.0));
Colour = lerp(Colour, Colour * float3(0.42, 0.36, 0.29), Dirty); Rough = lerp(Rough, 0.9, Dirty);
""",
    "rust": """
float Rusty = saturate(SeaAir * smoothstep(0.45, 0.75, Dab.Noise(Wall * 2.5) * 0.55 + Dab.Noise(Wall * 9.0) * 0.3 + (1.0 - Orm.r) * 0.3));
Colour = lerp(Colour, lerp(float3(0.21, 0.075, 0.025), float3(0.38, 0.16, 0.06), Dab.Noise(Wall * 20.0)), Rusty);
Rough = lerp(Rough, 0.9, Rusty); Metal = Rusty > 0.5 ? 0.0 : Metal;
""",
    "dirt": """
float Dust = Wear.x * (0.6 + 0.4 * Dab.Noise(LocalPos.xy * 0.03));
Colour = lerp(Colour, float3(0.36, 0.29, 0.2), Dust * 0.7); Rough = lerp(Rough, 0.85, Dust);
float Muddy = Wear.y * saturate(1.0 - LocalPos.z / 70.0) * smoothstep(0.3, 0.6, Dab.Noise(LocalPos.xz * 0.08));
Colour = lerp(Colour, float3(0.12, 0.085, 0.055), Muddy); Rough = lerp(Rough, 0.8, Muddy);
Colour = lerp(Colour, dot(Colour, float3(0.3, 0.59, 0.11)).xxx * 1.1, Wear.w * Up * 0.6);
""",
    "dents": """
float Dent = VehicleDents * Wear.z * smoothstep(0.55, 0.8, Dab.Noise(LocalPos.xy * 0.02 + LocalPos.z * 0.03));
Bump += (float2(Dab.Noise(LocalPos.xy * 0.05), Dab.Noise(LocalPos.yz * 0.05)) - 0.5) * Dent * 1.4;
float Scratch = VehicleDents * Wear.z * step(0.93, Dab.Noise(float2(LocalPos.x * 0.02, LocalPos.z * 1.5)));
Colour = lerp(Colour, float3(0.32, 0.31, 0.3), Scratch); Rough = lerp(Rough, 0.6, Scratch);
""",
    "streaks": """
float Stain = Grime * (1.0 - Up) * smoothstep(0.55, 0.85, Dab.Noise(float2(Wall.x * 6.0, Wall.y * 0.4)));
Colour *= 1.0 - 0.45 * Stain;
float Run = RainStreaks * Rain * (1.0 - Up) * smoothstep(0.6, 0.8, Dab.Noise(float2(Wall.x * 14.0, Wall.y * 1.5 + Time * 0.8)));
Wet = saturate(Wet + Run); Bump += float2(Run * 0.15, 0.0);
""",
}

WATER = """
Colour *= lerp(1.0, 0.45, Wet * Porosity * (1.0 - Metal));
Rough = lerp(Rough, min(Rough, 0.18), Wet * 0.85);
"""

PUDDLES = """
float Hollow = Dab.Noise(Ground * 0.45) * 0.7 + Dab.Noise(Ground * 1.7) * 0.3;
float Puddle = smoothstep(1.02 - 0.75 * Puddles, 1.1 - 0.75 * Puddles, Hollow + 0.12) * step(0.9, Up) * step(0.01, Puddles);
Colour = lerp(Colour, Colour * float3(0.35, 0.33, 0.3), Puddle); Rough = lerp(Rough, 0.04, Puddle);
Bump *= 1.0 - Puddle;
Bump += PuddleRipples * Rain * Puddle * (Dab.Ring(Ground * 4.0, Time * 1.3) + Dab.Ring(Ground * 5.3 + 7.0, Time * 1.1)) * 0.35;
"""

SKIN = """
Rough = SkinRoughness * Orm.g * 2.0;
Colour *= 1.0 - SkinTan * BodyMask;
float Beads = BodySweat * smoothstep(0.7, 0.85, Dab.Noise(LocalPos.xz * 3.0 + LocalPos.y)) * SkinShading * 0.5;
Rough = saturate(Rough - SweatGloss * saturate(BodySweat + BodyWet)) ;
Bump += (float2(Dab.Noise(LocalPos.xz * 3.1), Dab.Noise(LocalPos.yz * 3.1)) - 0.5) * Beads;
"""

END = """
OutRoughness = clamp(Rough, 0.03, 1.0);
OutMetallic = Metal;
OutBump = float3(Bump, 0.0);
return saturate(Colour);
"""

SIMPLE = """
float3 Colour = BaseMap * Tint;
float Wet = Wetness * saturate(0.35 + 0.65 * saturate(WorldNormal.z));
OutRoughness = clamp(lerp(Orm.g * RoughnessScale, 0.25, Wet * 0.7), 0.03, 1.0);
OutMetallic = Orm.b;
OutBump = float3(0, 0, 0);
return Colour * lerp(1.0, 0.5, Wet * Porosity * (1.0 - Orm.b));
"""

# Sway of cloth and leaves: stronger towards the free end (vertex colour red), never all in step.
WIND = """
float Phase = dot(WorldPos.xy, float2(0.004, 0.007));
float Gust = 0.6 + 0.4 * sin(Time * 0.7 + Phase * 0.3);
float Flap = sin(Time * (2.0 + Wind.w * 0.35) + Phase * 6.0);
return float3(Wind.xy * (Wind.w * 1.2 * Gust + Flap * Wind.w * 0.5), Flap * Wind.w * 0.3) * Free;
"""

# One cell of an atlas with 4 columns and 4 rows; cell 0 draws nothing.
STICKER = """
if (Cell < 0.5) { return float2(-1.0, -1.0); }
float Index = Cell - 1.0;
return (saturate(UV) + float2(fmod(Index, 4.0), floor(Index / 4.0))) / 4.0;
"""


def surface(layers):
    """Full surface code for a master with these layers."""
    code = NOISE + START
    for name, block in BLOCKS.items():
        if name in layers:
            code += block
    if "sweat" in layers:
        code += SKIN
    code += "Wet = max(Wet, BodyWet);\n" if "wet" in layers else ""
    code += WATER
    if "puddles" in layers:
        code += PUDDLES
    return code + END
