// TAA の混ぜ（TAA の t2。TaaPass）: 全画面の三角形（頂点のシェーダーは FullScreenVS）で、今の場面の色と前のフレームの履歴を混ぜて、今の履歴の的に書く。
// 読む物（番号は ShaderConstants.h の kTaa*TextureSlot。どれも 1 サンプル）:
//   5 今の場面の色（ジッターの入った絵）、6 前の履歴（捨てたフレームは今の場面の色と同じ物）、0 速度の的（MotionVectorPass。UV の差。今 − 前）、1 場面の深度。
// 1. 速度は、3 × 3 の中で一番近い深度の画素の物を使う（物の縁で、奥の速度を拾って縁が残らないように）。
// 2. 前の履歴を「UV − 速度」で、5 点の Catmull-Rom で読む（双線形よりぼけにくい）。画面の外なら履歴なし（今の色だけ）。
// 3. 今の色の 3 × 3 を YCoCg にして最小・最大の箱を作り、履歴の色を箱の中心へ向けて箱の面まで切る（残像を消す）。
//    分散の箱でなく最小・最大の箱にするのは、画面で 1〜2 画素の細い物（3 × 3 の中に 1〜2 画素しかない色）の履歴を切らず、点線のように途切れさせないため。
// 4. 明るい点のちらつきを抑えるため、1 / (1 + 輝度) の重みで混ぜてから戻す。重みは FrameCB の g_taaHistoryWeight（履歴が無い画素は 0）。
#include "FullScreen.hlsli"

// 速度の大きい画素で、履歴の重みを下げ始める速さ（画素 / フレーム）と、下げ切る速さ
static const float TAA_MOTION_FADE_START = 2.0f;
static const float TAA_MOTION_FADE_END = 32.0f;
// 速度の大きい画素の、履歴の重みの下限の割合（g_taaHistoryWeight に掛ける）
static const float TAA_MOTION_FADE_MIN = 0.6f;

Texture2D<float4> GetTaaCurrentTexture() { return ResourceDescriptorHeap[g_postEffectSourceTextureIndex]; }
Texture2D<float4> GetTaaHistoryTexture() { return ResourceDescriptorHeap[g_bloomTextureIndex]; }
Texture2D<float2> GetTaaVelocityTexture() { return ResourceDescriptorHeap[g_baseColorTextureIndex]; }
Texture2D<float> GetTaaDepthTexture() { return ResourceDescriptorHeap[g_toonTextureIndex]; }

float3 RgbToYCoCg(float3 rgb)
{
    return float3(0.25f * rgb.r + 0.5f * rgb.g + 0.25f * rgb.b, 0.5f * rgb.r - 0.5f * rgb.b, -0.25f * rgb.r + 0.5f * rgb.g - 0.25f * rgb.b);
}

float3 YCoCgToRgb(float3 ycocg)
{
    return float3(ycocg.x + ycocg.y - ycocg.z, ycocg.x + ycocg.z, ycocg.x - ycocg.y - ycocg.z);
}

float TaaLuminance(float3 rgb) { return dot(rgb, float3(0.2126f, 0.7152f, 0.0722f)); }

// 色を、箱（中心 center、半分の幅 extent）の中心へ向かう線で、箱の面まで切る（YCoCg）
float3 ClipToBox(float3 color, float3 center, float3 extent)
{
    const float3 offset = color - center;
    const float3 units = abs(offset / max(extent, 1.0e-5f));
    const float largest = max(units.x, max(units.y, units.z));
    return largest > 1.0f ? center + offset / largest : color;
}

// 5 点の Catmull-Rom（線形の読みを 5 回。角の 4 点の重みは小さいので省く）
float3 SampleHistoryCatmullRom(Texture2D<float4> history, float2 uv, float2 size)
{
    const float2 position = uv * size;
    const float2 center = floor(position - 0.5f) + 0.5f;
    const float2 f = position - center;
    const float2 w0 = f * (-0.5f + f * (1.0f - 0.5f * f));
    const float2 w1 = 1.0f + f * f * (-2.5f + 1.5f * f);
    const float2 w2 = f * (0.5f + f * (2.0f - 1.5f * f));
    const float2 w3 = f * f * (-0.5f + 0.5f * f);
    const float2 w12 = w1 + w2;
    const float2 texel = 1.0f / size;
    const float2 uv0 = (center - 1.0f) * texel;
    const float2 uv3 = (center + 2.0f) * texel;
    const float2 uv12 = (center + w2 / w12) * texel;
    float3 sum = 0.0f;
    float weight = 0.0f;
    const float wTop = w12.x * w0.y;
    const float wLeft = w0.x * w12.y;
    const float wCenter = w12.x * w12.y;
    const float wRight = w3.x * w12.y;
    const float wBottom = w12.x * w3.y;
    sum += history.SampleLevel(g_LinearClampSampler, float2(uv12.x, uv0.y), 0.0f).rgb * wTop;
    sum += history.SampleLevel(g_LinearClampSampler, float2(uv0.x, uv12.y), 0.0f).rgb * wLeft;
    sum += history.SampleLevel(g_LinearClampSampler, float2(uv12.x, uv12.y), 0.0f).rgb * wCenter;
    sum += history.SampleLevel(g_LinearClampSampler, float2(uv3.x, uv12.y), 0.0f).rgb * wRight;
    sum += history.SampleLevel(g_LinearClampSampler, float2(uv12.x, uv3.y), 0.0f).rgb * wBottom;
    weight = wTop + wLeft + wCenter + wRight + wBottom;
    return max(sum / max(weight, 1.0e-5f), 0.0f);
}

float4 main(VS_FULL_SCREEN_OUT In) : SV_TARGET
{
    Texture2D<float4> current = GetTaaCurrentTexture();
    Texture2D<float4> history = GetTaaHistoryTexture();
    Texture2D<float2> velocityTexture = GetTaaVelocityTexture();
    Texture2D<float> depthTexture = GetTaaDepthTexture();
    float width;
    float height;
    current.GetDimensions(width, height);
    const float2 size = float2(width, height);
    const int2 pixel = int2(In.Position.xy);
    const int2 maxPixel = int2(size) - 1;

    // 今の色の 3 × 3（YCoCg の最小と最大）と、一番近い深度の画素
    float3 boxMin = 1.0e9f;
    float3 boxMax = -1.0e9f;
    float3 centerColor = 0.0f;
    float closestDepth = 2.0f;
    int2 closestPixel = pixel;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            const int2 neighbor = clamp(pixel + int2(x, y), int2(0, 0), maxPixel);
            const float3 color = max(current.Load(int3(neighbor, 0)).rgb, 0.0f);
            if (x == 0 && y == 0)
            {
                centerColor = color;
            }
            const float3 ycocg = RgbToYCoCg(color);
            boxMin = min(boxMin, ycocg);
            boxMax = max(boxMax, ycocg);
            const float depth = depthTexture.Load(int3(neighbor, 0));
            if (depth < closestDepth)
            {
                closestDepth = depth;
                closestPixel = neighbor;
            }
        }
    }
    const float3 boxCenter = 0.5f * (boxMin + boxMax);
    const float3 boxExtent = 0.5f * (boxMax - boxMin);

    // 前の履歴の位置（画面の外なら履歴なし）
    const float2 velocity = velocityTexture.Load(int3(closestPixel, 0));
    const float2 historyUv = In.TexCoord - velocity;
    const bool isInside = all(historyUv >= 0.0f) && all(historyUv <= 1.0f);
    const float3 historyColor = SampleHistoryCatmullRom(history, historyUv, size);
    const float3 clippedHistory = YCoCgToRgb(ClipToBox(RgbToYCoCg(historyColor), boxCenter, boxExtent));

    // 混ぜ（速度の大きい画素は重みを下げる。1 / (1 + 輝度) の重みで明るい点のちらつきを抑える）
    const float motionPixels = length(velocity * size);
    const float motionFade = lerp(1.0f, TAA_MOTION_FADE_MIN, saturate((motionPixels - TAA_MOTION_FADE_START) / (TAA_MOTION_FADE_END - TAA_MOTION_FADE_START)));
    const float historyWeight = isInside ? g_taaHistoryWeight * motionFade : 0.0f;
    const float currentWeight = (1.0f - historyWeight) / (1.0f + TaaLuminance(centerColor));
    const float previousWeight = historyWeight / (1.0f + TaaLuminance(clippedHistory));
    const float3 result = (centerColor * currentWeight + clippedHistory * previousWeight) / max(currentWeight + previousWeight, 1.0e-5f);
    return float4(result, 1.0f);
}
