// 標準の SpriteText シェーダーのピクセルシェーダー。画面の字の四角（UiText が積む SpriteItem）を、字のアトラス（t0。R8 の SDF）から描く。
// SDF の値は、字の縁が 0.5、中が大きく、外が小さい（Font のアトラス。縁から広がりの分で 0 と 1）。0.5 の所で字の中と外を分け、
// 縁取りの外の縁（TEXTPARAMS の x。0.5 未満）で縁取りの輪を作り、字を輪の上に重ねる。混ぜ方（乗算済みでないアルファ）と深度は、SpritePass が置く。
//
// 縁を滑らかにする幅は、画面の 1 画素で SDF の値が変わる量の半分。
#include "Common.hlsli"

struct PS_IN
{
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
    float4 Color : COLOR0;            // 字の色（乗算済みでないアルファ）
    float4 OutlineColor : COLOR1;     // 縁取りの色（A が 0 なら縁取りなし）
    float4 TextParams : TEXCOORD1;    // x: 縁取りの外の縁の SDF の値（0.5 なら縁取りなし）。y: 上に重ねる字の色の A（縁取りだけを先に描く回）
};

float4 main(PS_IN In) : SV_TARGET
{
    // 字のアトラスは基本色のテクスチャと同じ番号 0 に置く（SpritePass が、ページが同じ続きごとに置く）。R に SDF が入っている
    const float distance = GetBaseColorTexture().Sample(g_LinearClampSampler, In.TexCoord).r;
    // 画面の 1 画素で SDF の値が変わる量の半分。smoothstep が 0 から 1 まで変わる幅が、どの向きの縁でも画面の 1 画素になる
    const float halfWidth = 0.5f * length(float2(ddx(distance), ddy(distance)));
    const float fillCoverage = smoothstep(0.5f - halfWidth, 0.5f + halfWidth, distance);
    // 縁取りの外の縁を、滑らかにする幅より上に保つ（SDF が 0 の所、つまり字の四角の端では、縁取りの割合が必ず 0 になる）
    const float outlineEdge = max(In.TextParams.x, halfWidth);
    const float outlineCoverage = smoothstep(outlineEdge - halfWidth, outlineEdge + halfWidth, distance);
    // 縁取りは字の外の輪だけにする（半透明の字の中に、縁取りの色が透けない）。縁取りだけを先に描く回（UiText が、縁取りのある字を縁取り → 字の中の
    // 2 回に分けて積む）では、後で上に重ねる字の A（TextParams.y × 字の中の割合）で輪の A を割り、重ねた結果を 1 回で描く式
    // （字の A + 輪の A。字の縁の滑らかな所で後ろの色が透けない）と同じにする。o ≤ 1 と字の A ≤ 1 なので、割った値は 1 を超えない
    const float fillAlpha = In.Color.a * fillCoverage;
    const float overlayAlpha = In.TextParams.y * fillCoverage;
    const float ringAlpha = In.OutlineColor.a * saturate(saturate(outlineCoverage - fillCoverage) / max(1.0f - overlayAlpha, 1e-5f));
    const float alpha = fillAlpha + ringAlpha;
    if (alpha <= 0.0f)
    {
        return float4(0.0f, 0.0f, 0.0f, 0.0f);
    }
    // 色は、字と輪の A で重みを付けて混ぜる（乗算済みでないアルファで返す）
    const float3 color = (In.Color.rgb * fillAlpha + In.OutlineColor.rgb * ringAlpha) / alpha;
    return float4(color, alpha);
}
