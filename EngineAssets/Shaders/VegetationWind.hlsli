// 草木の風（9 の段の 9e2n の b③ の風。W1）。草木の頂点シェーダー（VegetationVS.hlsl と VegetationShadowVS.hlsl と、その木の版）が include する。
// 値は VegetationPass が MaterialCB の写しの自由欄に書く（g_custom[1].yzw = 吹いていく向きの x と z、強さ / [2] = 流れるノイズのずらしの x と z（m）、
// 木でない型の曲がりの倍率、曲がりの重みの高さ（形の空間の m）/ [3].x = 流れるノイズの絵の SRV の枡の番号（0 なら読まない）、[3].yz = 前のフレームの
// 流れるノイズのずらし（速度の段だけが読む。TAA の t2-6））。時刻は FrameCB の g_time（*At の関数は時刻を引数で受ける。速度の段が前の時刻 g_previousTime で呼ぶ）。
// 揺らすのは、1 本を置いた後の位置（草木を持つ GameObject のローカルの空間。向きと強さも、その空間の値として使う）。
// - 流れるノイズの風: 左右と上下がつながる 2D のノイズの絵を、風下へ流しながら根元の xz で読み、強さを揺らす（風の波が森と草原を渡る）。
// - 木（風の重みの流れを持つ Mesh）: 3 段（幹のしなり、枝の揺れ、葉のはためき）。枝と葉は、頂点の xz で読む突風のかたまり（細かい周期の流れるノイズ）で
//   そろって風下へ倒れ、枝ごと・葉ごとの揺れは小さく足すだけ（1 本の木の中を、かたまりが風下へ渡って見える）。
// - 木でない型（低木、草の株、シダ）: 型の曲がりの倍率で、根元を動かさず、高さの 2 乗の重みで風下へ曲げる。
#ifndef ENGINE_VEGETATION_WIND_HLSLI
#define ENGINE_VEGETATION_WIND_HLSLI

#include "Common.hlsli"
#include "Vegetation.hlsli"

// 流れるノイズの絵の 1 周期の長さ（m。根元の xz をこれで割って読む）
static const float VEGETATION_WIND_NOISE_PERIOD = 48.0f;
static const float VEGETATION_TWO_PI = 6.2831853f;

struct VegetationWind
{
    float2 Direction; // 吹いていく向き（xz。長さ 1）
    float Strength;   // 強さ（0 で止まる。試作の 0〜1 の値）
    float2 Flow;      // 流れるノイズのずらし（m。向き × 速さを積み重ねた値）
    float Bend;       // 木でない型の曲がりの倍率（0 なら曲げない）
    float BendHeight; // 曲がりの重みが 1 になる高さ（形の空間の m）
    uint NoiseIndex;  // 流れるノイズの絵の SRV の枡の番号（0 なら読まず、0.5 とする）
};

VegetationWind LoadVegetationWind()
{
    VegetationWind wind;
    wind.Direction = g_custom[1].yz;
    wind.Strength = g_custom[1].w;
    wind.Flow = g_custom[2].xy;
    wind.Bend = g_custom[2].z;
    wind.BendHeight = g_custom[2].w;
    wind.NoiseIndex = (uint)g_custom[3].x;
    return wind;
}

// 前のフレームの風（流れるノイズのずらしだけ前の値。向きと強さは今の値。速度の段の前の位置。TAA の t2-6）
VegetationWind LoadPreviousVegetationWind()
{
    VegetationWind wind = LoadVegetationWind();
    wind.Flow = g_custom[3].yz;
    return wind;
}

// 突風のかたまりの大きさ（m。木の枝の頂点の xz を、この周期で流れるノイズの絵に読む。森を渡る風の波（VEGETATION_WIND_NOISE_PERIOD）より細かく、
// 1 本の木の中を、かたまりが風下へ渡って見える大きさ）
static const float VEGETATION_WIND_GUST_PERIOD = 7.0f;

// xz の、流れるノイズの値（0〜1。x が R、y が G）。period は絵の 1 周期の長さ（m）
float2 SampleVegetationWindNoise2(VegetationWind wind, float2 xz, float period)
{
    if (wind.NoiseIndex == 0)
    {
        return float2(0.5f, 0.5f);
    }
    // 描く側のルートシグネチャの静的サンプラーは PS からしか見えないので、頂点シェーダーでは Load で 4 点を読み、自分で巻き戻して線形に補間する
    Texture2D<float4> noise = ResourceDescriptorHeap[wind.NoiseIndex];
    uint width;
    uint height;
    noise.GetDimensions(width, height);
    const float2 texel = (xz - wind.Flow) / period * float2(width, height) - 0.5f;
    const float2 base = floor(texel);
    const float2 t = texel - base;
    const int2 size = int2(width, height);
    const int2 p0 = ((int2)base % size + size) % size;
    const int2 p1 = (p0 + 1) % size;
    const float2 a = noise.Load(int3(p0.x, p0.y, 0)).rg;
    const float2 b = noise.Load(int3(p1.x, p0.y, 0)).rg;
    const float2 c = noise.Load(int3(p0.x, p1.y, 0)).rg;
    const float2 d = noise.Load(int3(p1.x, p1.y, 0)).rg;
    return lerp(lerp(a, b, t.x), lerp(c, d, t.x), t.y);
}

// 根元の xz の、流れるノイズの値（0〜1。森を渡る風の波）
float SampleVegetationWindNoise(VegetationWind wind, float2 rootXZ)
{
    return SampleVegetationWindNoise2(wind, rootXZ, VEGETATION_WIND_NOISE_PERIOD).x;
}

// 1 本の風の位相（ラジアン。VegetationInstance::m_packed の 16〜23 ビット）
float GetVegetationWindPhase(VegetationInstance instance)
{
    return (float)((instance.Packed >> 16) & 0xFF) / 255.0f * VEGETATION_TWO_PI;
}

// 試作の突風のゆらぎ（0.4〜1.0。time は時刻（秒））
float GetVegetationGustAt(float phase, float time)
{
    return 0.7f + 0.3f * sin(time * 0.63f + phase) * sin(time * 0.29f + phase * 1.7f);
}

// 木でない型の曲がりの係数（倍率 1・強さ 1 で、曲がりの重みの高さの 0.8 倍まで風下へ寄る。高さ 0.45 m の株は、既定の強さ 0.4 で上の端が平均 6 cm ほど動く）
static const float VEGETATION_WIND_BEND_SCALE = 0.8f;

// 木でない型: 根元を動かさず、高さ（形の空間の y ÷ 重みの高さ）の 2 乗の重みで風下へ曲げる。position は置いた後の位置、shapeHeight は形の空間の y
float3 ApplyVegetationBendWindAt(float3 position, float shapeHeight, VegetationInstance instance, VegetationWind wind, float time)
{
    if (wind.Bend <= 0.0f || wind.Strength <= 0.0f || wind.BendHeight <= 0.0f)
    {
        return position;
    }
    const float h = saturate(shapeHeight / wind.BendHeight);
    const float phase = GetVegetationWindPhase(instance);
    const float wave = 0.35f + 0.65f * SampleVegetationWindNoise(wind, instance.Position.xz);
    const float sway = 0.8f + 0.2f * sin(time * 1.9f + phase);
    const float amount = wind.Bend * wind.Strength * wave * GetVegetationGustAt(phase, time) * sway * VEGETATION_WIND_BEND_SCALE * wind.BendHeight * instance.Scale * h * h;
    position.xz += wind.Direction * amount;
    position.y -= amount * 0.3f * h; // 曲がった分だけ先を下げる（長さをおおよそ保つ）
    return position;
}

// 木（試作の 3 段）。position と normal は置いた後の値。weights は (枝の重み, 枝の位相, 葉の重み, 幹の重み)、extra は (葉ごとの乱数, 木の高さ)
float3 ApplyVegetationTreeWindAt(float3 position, float3 normal, float4 weights, float2 extra, VegetationInstance instance, VegetationWind wind, float time)
{
    if (wind.Strength <= 0.0f)
    {
        return position; // 無風なら止まる
    }
    const float ws = wind.Strength * (0.5f + SampleVegetationWindNoise(wind, instance.Position.xz)); // 流れるノイズで強弱（風の波）
    const float treePhase = GetVegetationWindPhase(instance);
    const float height = extra.y * instance.Scale;
    const float3 wd3 = float3(wind.Direction.x, 0.0f, wind.Direction.y);
    const float3 side = float3(-wind.Direction.y, 0.0f, wind.Direction.x);
    const float gust = GetVegetationGustAt(treePhase, time);
    // 幹のしなり（高いほど大きい）
    const float bend = ws * gust * 0.04f * height * weights.w;
    position += wd3 * bend;
    position.y -= bend * 0.2f * sqrt(weights.w);
    // 突風のかたまり（枝の頂点の xz で、細かい周期の流れるノイズを読む。かたまりは風の速さで風下へ流れ、近くの枝と葉はそろって倒れる）。
    // x は風下への倒れの強さ（濃淡を強めて 0〜1）、y は横の揺れ（-1〜1）
    const float2 cell = SampleVegetationWindNoise2(wind, position.xz, VEGETATION_WIND_GUST_PERIOD);
    const float push = saturate((cell.x - 0.3f) / 0.45f);
    const float sideSway = cell.y * 2.0f - 1.0f;
    // 枝の揺れ: そろった風下への倒れと横の揺れに、枝ごとの小さな揺れ（位相の散らしは 1/4。木の位相が主）を足す
    const float ph = weights.y * VEGETATION_TWO_PI * 0.25f + treePhase;
    const float branchAmplitude = ws * weights.x * 0.25f * min(1.0f, height / 6.0f + 0.3f);
    position += (wd3 * (0.2f + 0.8f * push) + side * 0.3f * sideSway) * branchAmplitude;
    position += (wd3 * 0.15f * sin(time * 1.9f + ph) + float3(0.0f, 0.1f * sin(time * 2.6f + ph * 1.3f), 0.0f)) * branchAmplitude;
    // 葉のはためき（かたまりの中ほど強い。葉ごとの位相の散らしは狭める）
    const float r = extra.x;
    const float leafAmplitude = ws * (0.3f + 0.7f * push) * weights.z * 0.03f;
    position += normal * sin(time * 7.0f + r * 12.0f) * leafAmplitude + float3(0.0f, cos(time * 5.5f + r * 8.0f) * leafAmplitude * 0.5f, 0.0f);
    return position;
}

// 今の時刻（g_time）の版（描く段と影の段が使う）
float3 ApplyVegetationBendWind(float3 position, float shapeHeight, VegetationInstance instance, VegetationWind wind)
{
    return ApplyVegetationBendWindAt(position, shapeHeight, instance, wind, g_time);
}

float3 ApplyVegetationTreeWind(float3 position, float3 normal, float4 weights, float2 extra, VegetationInstance instance, VegetationWind wind)
{
    return ApplyVegetationTreeWindAt(position, normal, weights, extra, instance, wind, g_time);
}

#endif // ENGINE_VEGETATION_WIND_HLSLI
