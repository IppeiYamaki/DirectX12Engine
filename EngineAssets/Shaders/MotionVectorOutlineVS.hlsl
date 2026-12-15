// モーションベクトル（MotionVectorPass）の輪郭線の段の頂点シェーダー（TAA の t2 の直し）: 動いた剛体の輪郭線の殻を、OutlineVS と同じ式で押し出し、
// 今の world と前の world（前の world の列）でそれぞれ写して、両方のクリップ空間の位置を PS（MotionVectorObjectPS）へ渡す。
// 押し出す太さは今の位置で決め、前の位置にも同じ太さを使う（太さの変わりを速度に入れない）。入力は OutlineVS と同じ（スロット 0・1・4）。

#include "ModelVertex.hlsli"
#include "MotionVector.hlsli"

struct VS_IN
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;               // 入力レイアウトの TEXCOORD0 は使わない
    float OutlineScale : OUTLINESCALE0;    // スロット 1 の、頂点ごとの輪郭線の倍率
    float4 OutlineNormal : OUTLINENORMAL0; // スロット 4 の、輪郭線用の法線（印が on のときだけ使う）
};

struct MV_OUT
{
    float4 Position : SV_POSITION;
    float4 CurrentClip : TEXCOORD0;  // 今のクリップ空間の位置（SV_POSITION と同じ値。PS が w で割る）
    float4 PreviousClip : TEXCOORD1; // 前のフレームのクリップ空間の位置
};

MV_OUT main(VS_IN In)
{
    float3 normal;
    float outlineScale;
    SelectOutlineNormal(In.Normal, In.OutlineNormal, In.OutlineScale, normal, outlineScale);
    const float4x4 world = LoadObjectWorld();
    const float3 worldPosition = mul(float4(In.Position, 1.0f), world).xyz;
    const float width = ComputeOutlineWidth(worldPosition, outlineScale);
    MV_OUT Out;
    Out.CurrentClip = mul(float4(worldPosition + normalize(mul(normal, (float3x3)world)) * width, 1.0f), g_viewProjection);
    const float4x4 previousWorld = LoadPreviousObjectWorld();
    const float3 previousWorldPosition = mul(float4(In.Position, 1.0f), previousWorld).xyz;
    Out.PreviousClip = mul(float4(previousWorldPosition + normalize(mul(normal, (float3x3)previousWorld)) * width, 1.0f), g_previousViewProjection);
    Out.Position = Out.CurrentClip;
    return Out;
}
