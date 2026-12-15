// モーションベクトル（MotionVectorPass）の 2 段目の頂点シェーダーのスキンの版（TAA の t2-5）: スキンの物を、今の骨の行（b4）と今の world、前のフレームの骨の行と
// 前の world でそれぞれスキンして写し、両方のクリップ空間の位置を PS（MotionVectorObjectPS）へ渡す。前の骨の行は、リング全体の生の SRV（前の world の列と同じ枡）の、
// スロット 6 の値の位置から読む（MotionVectorPass がリングに写し、場所をストライド 0 の頂点バッファで置く）。頂点モーフの差分は、今の物を両方に足す
// （モーフの動きは速度に入らない）。法線は読まない。

#include "MotionVector.hlsli"
#include "Skinning.hlsli"

struct VS_IN
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;
    float2 TexCoord : TEXCOORD0;
    uint4 BoneIndices : BLENDINDICES0;         // スロット 2 の骨の番号（R16G16B16A16_UINT）
    float4 BoneWeights : BLENDWEIGHT0;         // スロット 2 の重み（R32G32B32A32_FLOAT）
    float3 MorphOffset : MORPHOFFSET0;         // スロット 3 の頂点モーフの差分（R32G32B32_FLOAT。モデルの空間。差分の無い物は 0）
    uint PreviousSkinRows : PREVIOUSSKINROWS0; // スロット 6 の、前のフレームの骨の行の頭（リングの頭からのバイト。全部の頂点で同じ値）
};

struct VS_OUT
{
    float4 Position : SV_POSITION;
    float4 CurrentClip : TEXCOORD0;  // 今のクリップ空間の位置（SV_POSITION と同じ値。PS が w で割る）
    float4 PreviousClip : TEXCOORD1; // 前のフレームのクリップ空間の位置
};

VS_OUT main(VS_IN In)
{
    const float3 morphed = In.Position + In.MorphOffset;
    float3 position;
    float3 normal;
    SkinPositionNormal(morphed, In.Normal, In.BoneIndices, In.BoneWeights, position, normal);
    float3 previousPosition;
    float3 previousNormal; // 使わない
    SkinPreviousPositionNormal(morphed, In.Normal, In.BoneIndices, In.BoneWeights, In.PreviousSkinRows, previousPosition, previousNormal);
    VS_OUT Out;
    Out.CurrentClip = mul(mul(float4(position, 1.0f), LoadObjectWorld()), g_viewProjection);
    Out.PreviousClip = mul(mul(float4(previousPosition, 1.0f), LoadPreviousObjectWorld()), g_previousViewProjection);
    Out.Position = Out.CurrentClip;
    return Out;
}
