// モーションベクトル（MotionVectorPass）の輪郭線の段のスキンの版の頂点シェーダー（TAA の t2 の直し）: スキンの物の輪郭線の殻を、今の骨の行（b4）と今の world、
// 前のフレームの骨の行（スロット 6 の場所から読む）と前の world でそれぞれスキンして、OutlineSkinnedVS と同じ式で押し出し、両方のクリップ空間の位置を
// PS（MotionVectorObjectPS）へ渡す。押し出す太さは今の位置で決め、前の位置にも同じ太さを使う。頂点モーフの差分は、今の物を両方に足す。
// 入力は OutlineSkinnedVS の入力に、スロット 6 の前の骨の行の場所を足した物。

#include "ModelVertex.hlsli"
#include "MotionVector.hlsli"
#include "Skinning.hlsli"

struct VS_IN
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;                   // 入力レイアウトの TEXCOORD0 は使わない
    float OutlineScale : OUTLINESCALE0;        // スロット 1 の、頂点ごとの輪郭線の倍率
    uint4 BoneIndices : BLENDINDICES0;         // スロット 2 の骨の番号
    float4 BoneWeights : BLENDWEIGHT0;         // スロット 2 の重み
    float3 MorphOffset : MORPHOFFSET0;         // スロット 3 の頂点モーフの差分（モデルの空間。差分の無い物は 0）
    float4 OutlineNormal : OUTLINENORMAL0;     // スロット 4 の、輪郭線用の法線（印が on のときだけ使う）
    uint PreviousSkinRows : PREVIOUSSKINROWS0; // スロット 6 の、前のフレームの骨の行の頭（リングの頭からのバイト。全部の頂点で同じ値）
};

struct MV_OUT
{
    float4 Position : SV_POSITION;
    float4 CurrentClip : TEXCOORD0;  // 今のクリップ空間の位置（SV_POSITION と同じ値。PS が w で割る）
    float4 PreviousClip : TEXCOORD1; // 前のフレームのクリップ空間の位置
};

MV_OUT main(VS_IN In)
{
    float3 selectedNormal;
    float outlineScale;
    SelectOutlineNormal(In.Normal, In.OutlineNormal, In.OutlineScale, selectedNormal, outlineScale);
    const float3 morphed = In.Position + In.MorphOffset;
    float3 position;
    float3 normal;
    SkinPositionNormal(morphed, selectedNormal, In.BoneIndices, In.BoneWeights, position, normal);
    float3 previousPosition;
    float3 previousNormal;
    SkinPreviousPositionNormal(morphed, selectedNormal, In.BoneIndices, In.BoneWeights, In.PreviousSkinRows, previousPosition, previousNormal);

    const float4x4 world = LoadObjectWorld();
    const float3 worldPosition = mul(float4(position, 1.0f), world).xyz;
    const float width = ComputeOutlineWidth(worldPosition, outlineScale);
    MV_OUT Out;
    Out.CurrentClip = mul(float4(worldPosition + normalize(mul(normal, (float3x3)world)) * width, 1.0f), g_viewProjection);
    const float4x4 previousWorld = LoadPreviousObjectWorld();
    const float3 previousWorldPosition = mul(float4(previousPosition, 1.0f), previousWorld).xyz;
    Out.PreviousClip = mul(float4(previousWorldPosition + normalize(mul(previousNormal, (float3x3)previousWorld)) * width, 1.0f), g_previousViewProjection);
    Out.Position = Out.CurrentClip;
    return Out;
}
