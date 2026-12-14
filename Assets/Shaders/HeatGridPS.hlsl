// Game の計算シェーダーの見本（9e4 の a④）の格子を、板に色で描くピクセルシェーダー。熱の広がり（HeatDiffusionCS.hlsl）が書いた構造化バッファを、
// 枡の番号で直に読む（Bindless。描画の前の束で計算が書き、計算の段の終わりに COMMON へ戻してあるので、ここでは読む状態へ暗黙に昇格する）。
// 頂点シェーダーは Engine の LitVS と組む（AssetManager::LoadShader の ShaderDesc。DemoScene の CreateComputeSamples）。光の式は Lit と同じ（LitPixel.hlsli）。
// Game の値は MaterialBuffer の g_custom で受ける（HeatGridSample が MaterialRuntimeWriter で毎フレーム書く、描く間だけの値。編集の値と違い、保存しない）:
//   g_custom[0] = (格子の SRV の枡の番号（float に入れた整数）, 幅, 高さ, 色に直すときに値へ掛ける数)
#define ENGINE_LIT_PIXEL_DEFINE_MAIN 0
#include "LitPixel.hlsli"

// 0〜1 の熱を色にする（冷たい紺 → 赤 → 黄 → 白に近い黄。線形の値）
float3 HeatColorPS(float heat)
{
    const float3 cold = float3(0.01f, 0.02f, 0.10f);
    const float3 warm = float3(0.80f, 0.10f, 0.02f);
    const float3 hot = float3(1.00f, 0.75f, 0.10f);
    const float3 white = float3(1.00f, 0.95f, 0.70f);
    if (heat < 0.4f)
    {
        return lerp(cold, warm, heat / 0.4f);
    }
    if (heat < 0.8f)
    {
        return lerp(warm, hot, (heat - 0.4f) / 0.4f);
    }
    return lerp(hot, white, (heat - 0.8f) / 0.2f);
}

float4 main(PS_IN In) : SV_TARGET
{
    const uint width = (uint)g_custom[0].y;
    const uint height = (uint)g_custom[0].z;
    float heat = 0.0f;
    // 格子をまだ渡していない（g_custom の既定の 0。HeatGridSample がバッファを作れなかったときなど）は、枡を読まずに冷たい色で描く
    if (width > 0 && height > 0)
    {
        StructuredBuffer<float> cells = ResourceDescriptorHeap[(uint)g_custom[0].x];
        const uint2 cell = min(uint2(saturate(In.TexCoord) * float2(width, height)), uint2(width - 1, height - 1));
        heat = saturate(cells[cell.y * width + cell.x] * g_custom[0].w);
    }
    const float3 color = HeatColorPS(heat);
    // 光の式は Lit と同じ（白いテクスチャの代わりに 1 を渡す）。熱い所は少し光らせる（カメラのブルームでにじむ）
    float4 shaded = ShadeLitPixelPS(In, float4(1.0f, 1.0f, 1.0f, 1.0f), float4(color, 1.0f));
    shaded.rgb += color * heat * 0.6f;
    return shaded;
}
