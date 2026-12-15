// 固定の出力（Game02 の D-017。RenderSystem の「固定の出力」）を窓へ引き伸ばす全画面の三角形のピクセルシェーダー（頂点のシェーダーは FullScreenVS）。
// 番号 5（ポストエフェクトの入力）に固定の出力の的の色の SRV を置き、値は MaterialBuffer（b2）の g_custom で受ける（標準のシェーダーは g_custom を読まないので、
// RenderSystem が自分の値に使う。DebugTargetViewPS と同じ形）:
//   g_custom[0] = (絵の矩形の左, 上, 幅, 高さ)（窓の画素。C++ の MakeFixedOutputRect）、g_custom[1] = (出力の幅, 高さ, 整数倍 k, 0)（C++ の MakeFixedOutputIntegerScale）
// 矩形の外は黒い帯。矩形の中は「出力を k 倍に最も近い画素で引き伸ばしてから、矩形へ線形で縮める」のと同じ絵を、1 回の双線形の読みで出す: k 倍の絵の画素の中心を
// 線形で読むと、混ざるのは出力の画素の境をまたぐ 1 画素だけなので、境からの距離に k を掛けて混ぜる割合を作り、その割合の位置を双線形で読む（矩形がちょうど k 倍なら、
// 割合は 0 か 1 になり、ただの整数倍）。点の境のぼけは窓の 1 画素まで。

#include "FullScreen.hlsli"

float4 main(VS_FULL_SCREEN_OUT In) : SV_TARGET
{
    const float4 rect = g_custom[0];
    const float2 outputSize = g_custom[1].xy;
    const float integerScale = g_custom[1].z;
    // 窓の画素の中心（SV_Position は画素の中心 +0.5）から、矩形の中の位置
    const float2 local = In.Position.xy - rect.xy;
    if (any(local < 0.0f) || any(local >= rect.zw))
    {
        return float4(0.0f, 0.0f, 0.0f, 1.0f);
    }
    // 出力の画素の座標（画素の中心が i + 0.5）
    const float2 texel = local * outputSize / rect.zw - 0.5f;
    const float2 index = floor(texel);
    // 画素の中心からの割合を k 倍に広げ、境の 1 画素だけを混ぜる
    const float2 blend = saturate((texel - index - 0.5f) * integerScale + 0.5f);
    const float2 uv = (index + 0.5f + blend) / outputSize;
    return GetPostEffectSourceTexture().SampleLevel(g_LinearClampSampler, uv, 0.0f);
}
