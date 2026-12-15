// 草木の速度（MotionVectorPass が VegetationPass::DrawVelocity を呼んで描く。TAA の t2-6）の頂点シェーダー。VegetationVS と同じ見える列とインスタンスの
// バッファから 1 本の置き方を読み、風の位置を今の時刻（g_time）と前の時刻（g_previousTime。流れるノイズのずらしも前の値）で 2 回求めて、両方のクリップ空間の
// 位置と UV を PS（MotionVectorVegetationPS）へ渡す。物の行列は今と前で同じ（草木を持つ GameObject は動かない物として扱う）。
// 値の並びは VegetationVS.hlsl と同じ（MaterialCB の g_custom[0]・[1]・[2]・[3]。前の流れのずらしは [3].yz）。

#include "MotionVector.hlsli"
#include "Vegetation.hlsli"
#include "VegetationWind.hlsli"

// 1 なら木の版（MotionVectorVegetationTree。スロット 5 の風の重みを読み、試作の 3 段の風で揺らす）。0 なら Mesh の型の版（型の曲がりで揺らす）
#ifndef VEGETATION_TREE_WIND
#define VEGETATION_TREE_WIND 0
#endif

struct VS_IN
{
    float3 Position : POSITION0;
    float3 Normal : NORMAL0;
    float2 TexCoord : TEXCOORD0;
#if VEGETATION_TREE_WIND
    float4 WindWeights : WINDWEIGHTS0; // 枝の重み、枝の位相、葉の重み、幹の重み（スロット 5）
    float2 WindExtra : WINDEXTRA0;     // 葉ごとの乱数、木の高さ
#endif
    uint InstanceId : SV_InstanceID; // ExecuteIndirect の引数の「描く数」までの番号（見える列の区画の中の番号）
};

struct VS_OUT
{
    float4 Position : SV_POSITION;
    float4 CurrentClip : TEXCOORD0;  // 今のクリップ空間の位置（SV_POSITION と同じ値。PS が w で割る）
    float4 PreviousClip : TEXCOORD1; // 前のフレームのクリップ空間の位置
    float2 TexCoord : TEXCOORD2;     // 切り抜きの穴を捨てる UV
};

VS_OUT main(VS_IN In)
{
    const uint instanceBufferIndex = (uint)g_custom[0].x;
    const uint visibleBufferIndex = (uint)g_custom[0].y;
    const uint visibleStart = (uint)g_custom[0].z * (uint)g_custom[0].w;
    StructuredBuffer<uint> visibleInstances = ResourceDescriptorHeap[visibleBufferIndex];
    StructuredBuffer<VegetationInstance> instances = ResourceDescriptorHeap[instanceBufferIndex];
    const VegetationInstance instance = LoadVegetationVisibleInstance(instances, visibleInstances[visibleStart + In.InstanceId]);
    float yawSin;
    float yawCos;
    sincos(instance.Yaw, yawSin, yawCos);
    const float3 up = GetVegetationUp(instance);
    const float3 placed = RotateVegetationVector(In.Position * instance.Scale, yawSin, yawCos, up) + instance.Position;
    const VegetationWind wind = LoadVegetationWind();
    const VegetationWind previousWind = LoadPreviousVegetationWind();
#if VEGETATION_TREE_WIND
    const float3 normal = RotateVegetationVector(In.Normal, yawSin, yawCos, up);
    const float3 position = ApplyVegetationTreeWindAt(placed, normal, In.WindWeights, In.WindExtra, instance, wind, g_time);
    const float3 previousPosition = ApplyVegetationTreeWindAt(placed, normal, In.WindWeights, In.WindExtra, instance, previousWind, g_previousTime);
#else
    const float3 position = ApplyVegetationBendWindAt(placed, In.Position.y, instance, wind, g_time);
    const float3 previousPosition = ApplyVegetationBendWindAt(placed, In.Position.y, instance, previousWind, g_previousTime);
#endif
    const float4x4 world = LoadObjectWorld();
    VS_OUT Out;
    Out.CurrentClip = mul(mul(float4(position, 1.0f), world), g_viewProjection);
    Out.PreviousClip = mul(mul(float4(previousPosition, 1.0f), world), g_previousViewProjection);
    Out.Position = Out.CurrentClip;
    Out.TexCoord = In.TexCoord;
    return Out;
}
