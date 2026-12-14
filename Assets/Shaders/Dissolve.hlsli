// Game のシェーダーの見本（8h）: 標準の Lit の光の式（EngineAssets/Shaders/LitPixel.hlsli）に、溶ける表現を足したピクセルシェーダーの本体。
// DissolvePS.hlsl（シャドウマップの影）と DissolveRtShadowPS.hlsl（レイの影の版）が include する（Engine の LitPS.hlsl と LitRtShadowPS.hlsl と同じ分け方）。
// 頂点シェーダーは Engine の LitVS（スキンの版は LitSkinnedVS）と組む（AssetManager::LoadShader の ShaderDesc。DemoScene の DissolveSample が付ける）。
// Engine の .hlsli は、ビルドの規則（Directory.Build.targets の -I）と Debug の読み直し（F5）のどちらでも、Assets/Shaders から名前だけで include できる。
// Game の値は MaterialBuffer の g_custom で受ける（Material::SetCustomParameter。意味はこのファイルで決める）:
//   g_custom[0] = (閾値 0〜1, 縁の幅, 模様の大きさ, 0)、g_custom[1] = 縁の色（RGB。1 を超えると、カメラのブルームでにじむ）
// register は書かない（Engine の 1 本のルートシグネチャの表に従う。FW12-GPU-001）。テクスチャを足す口は無いので、模様は UV から作る値ノイズ。
// 溶けた穴は影には出ない（ShadowPass は、切り抜きの Material のテクスチャのアルファだけで穴を開ける。見本の限界）。
#ifndef GAME_DISSOLVE_HLSLI
#define GAME_DISSOLVE_HLSLI

// LitPixel.hlsli の入口（main）は外し、光の式（ShadeLitPixelPS）と切り抜き（ApplyAlphaCutoutPS。AlphaCutout.hlsli）と PS_IN だけを使う（入口はこのファイルの main）
#define ENGINE_LIT_PIXEL_DEFINE_MAIN 0
#include "LitPixel.hlsli"

// 格子の点ごとの 0〜1 の値（整数の格子の座標から作る擬似乱数。同じ座標には同じ値。整数の演算なので、GPU によらず同じ値になる）
float DissolveHashPS(float2 cell)
{
    // 負の座標を避けるために大きな数を足してから、符号なしの整数で混ぜる（UV × 模様の大きさは小さい正の数なので、溢れない）
    const uint2 c = uint2(int2(cell) + int2(4096, 4096));
    uint h = c.x * 1664525u + c.y * 1013904223u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return float(h & 0xFFFFFFu) / 16777216.0f;
}

// 値ノイズ（格子の 4 点の値を、なめらかに補間する。0〜1）
float DissolveValueNoisePS(float2 p)
{
    const float2 cell = floor(p);
    const float2 t = frac(p);
    const float2 u = t * t * (3.0f - 2.0f * t);
    const float a = DissolveHashPS(cell);
    const float b = DissolveHashPS(cell + float2(1.0f, 0.0f));
    const float c = DissolveHashPS(cell + float2(0.0f, 1.0f));
    const float d = DissolveHashPS(cell + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float4 main(PS_IN In) : SV_TARGET
{
    const float threshold = g_custom[0].x;
    const float edgeWidth = g_custom[0].y;
    const float noiseScale = g_custom[0].z;
    // 大きさの違う 2 つのノイズを混ぜて、丸すぎない模様にする（0〜1）
    const float noise = DissolveValueNoisePS(In.TexCoord * noiseScale) * 0.7f + DissolveValueNoisePS(In.TexCoord * (noiseScale * 2.3f) + 17.0f) * 0.3f;
    // 閾値より小さい画素を捨てる（溶ける穴。clip は Lit の切り抜きと同じ命令）
    clip(noise - threshold);
    // ここから下は Lit と同じ（テクスチャの色に基本色を掛け、切り抜き、光・影・反射・リム・発光・点光源）
    const float4 texColor = GetBaseColorTexture().Sample(g_LinearWrapSampler, In.TexCoord);
    float4 albedo = texColor * g_baseColor;
    albedo.a = ApplyAlphaCutoutPS(albedo.a);
    float4 color = ShadeLitPixelPS(In, texColor, albedo);
    // 穴の縁（閾値に近い画素）に縁の色を足す（縁の幅で薄れる。閾値が 0（溶けていない）のときは縁も出ない）
    const float edge = 1.0f - saturate((noise - threshold) / max(edgeWidth, 0.0001f));
    color.rgb += g_custom[1].rgb * (edge * step(0.0001f, threshold));
    return color;
}

#endif // GAME_DISSOLVE_HLSLI
