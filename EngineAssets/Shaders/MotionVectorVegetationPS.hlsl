// 草木の速度（TAA の t2-6）のピクセルシェーダー: Material の基本色のアルファで切り抜きの穴を捨て（切り抜きでない Material は g_alphaCutoff が 0 で捨てない）、
// MotionVectorObjectPS と同じく、場面の 1 サンプルの深度（番号 5）より奥の画素を捨ててから、今と前の位置の差を速度の的に書く。

#include "MotionVector.hlsli"

struct PS_IN
{
    float4 Position : SV_POSITION;
    float4 CurrentClip : TEXCOORD0;
    float4 PreviousClip : TEXCOORD1;
    float2 TexCoord : TEXCOORD2;
};

float2 main(PS_IN In) : SV_TARGET
{
    const float alpha = GetBaseColorTexture().Sample(g_LinearWrapSampler, In.TexCoord).a * g_baseColor.a;
    clip(alpha - g_alphaCutoff);
    const float sceneDepth = GetMotionVectorSceneDepth().Load(int3(int2(In.Position.xy), 0));
    const float depth = In.Position.z;
    if (depth - fwidth(depth) * 2.0f - MOTION_VECTOR_DEPTH_BIAS > sceneDepth)
    {
        discard;
    }
    return ComputeMotionVector(In.CurrentClip, In.PreviousClip);
}
