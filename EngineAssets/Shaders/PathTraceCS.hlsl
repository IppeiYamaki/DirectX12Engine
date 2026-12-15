// パストレースの計算シェーダー（PathTracePass が、パストレースの視点の後の束で、1 フレームに 1 サンプルずつ流す。PT0〜）。
// 画素の中でジッターしたカメラのレイを場面の TLAS に飛ばし、いちばん近い当たりの表面の値（PathTraceScene.hlsli）から、帯の「出す物」の値を作って
// 蓄積に足す（平均は PathTraceResolvePS が書く）。
// - 絵（PT3。計画の問 T23〜T28）: 経路。当たるたびに発光と、太陽・点・スポットの次イベント推定（影のレイ。PathTraceLighting.hlsli）を足し、BSDF
//   （エネルギーの表の形）で次の向きを引く。反射の上限まで、3 回目からロシアンルーレット。照り返しのレイが外れたら環境（キューブ × 強さか、環境光の色）、
//   カメラのレイが外れたら空（その視点の空が on なら空の式と太陽の円。off なら消す色）。光を当てない材質は基本色を返して経路を終える。
// - 絵の PT4（計画の問 T29〜T32）: 点とスポットは別名の表から候補を引いて 1 つに絞る（PathTraceLighting.hlsli）。環境の光が on なら、当たるたびに環境の累積和
//   （PathTraceEnvironment.hlsli）で向きを 1 つ引いて影のレイを飛ばし（次イベント推定）、BSDF のレイが外れたときの環境と 2 乗の重みで混ぜる（MIS）。
//   帯の「光の引き方」で、次イベント推定だけ・BSDF だけにもできる（比べ用）。環境の光が off の一様な空は BSDF のレイだけ（問 T30）。
// - 絵の PT5（計画 final_pt5.md）: 発光の三角形の表（PathTraceEmissive.hlsli。PathTraceEmissiveTableCS が作る）があれば、当たるたびに三角形を 1 つと、その上の点を
//   1 つ引き、その点へレイを飛ばして（カメラと照り返しのレイと同じ当たり方）、光の点に当たった面の発光を足す（次イベント推定。問 C1 の A: 種類ごとに 1 本）。
//   BSDF のレイが発光面に当たったら、その三角形の選ばれる pdf と 2 乗の重みで混ぜる（MIS）。表に無い発光面（スキンの物など。問 C6）と、カメラのレイが当たった
//   発光面は重み 1。帯の「光の引き方」は環境と発光面の両方に効く（問 C3）。
// - 光だけ（影なし。PT2。計画の問 T20・T22）: 基本色を灰色 0.5 にし、発光を足さず、影のレイを飛ばさない直接光（ラスターの「光だけ」と同じ形。光を当てない
//   材質は灰色 0.5）。外れたレイは、絵のカメラのレイと同じ（その視点の空が on なら空の式と太陽の円、off なら消す色。ラスターの「光だけ」も空を描く）。
// - 値（基本色・法線・頂点の法線・発光・金属・粗さ）: ラスターの材質の表示（MaterialDebugView.hlsli の ShadeMaterialDebugViewPS）と同じ式（法線と灰色の値は
//   SrgbToLinear(値)、色は線形のまま）。ポストエフェクトは C++ が外す。外れたレイは 0。
#include "PathTraceEmissive.hlsli"
#include "PathTraceEnvironment.hlsli"
#include "PathTraceLighting.hlsli"
#define SKY_STAR_TIME 0.0f // 星のまたたきを止める（b0 が無い。蓄積の中で明るさを変えない。PT6 の 6d）
#include "Sky.hlsli"

// ロシアンルーレットを始める反射の番号（0 が 1 回目。3 回目から。計画の本文）と、残る確率の上限
static const uint PATH_TRACE_RUSSIAN_ROULETTE_START = 2;
static const float PATH_TRACE_RUSSIAN_ROULETTE_MAX = 0.95f;
// 乱数の次元（0・1 は画素の中の位置。反射ごとに 4 + 4 + 候補の数 + 1 + 3: 鏡面か拡散か、向きの 2 つ、ロシアンルーレット、環境の次イベント推定の 4 つ（PT4）、
// 点とスポットの候補と選び（PT4）、発光の三角形の選びと点の 2 つ（PT5））
static const uint PATH_TRACE_DIMENSION_ENVIRONMENT = 4;
static const uint PATH_TRACE_DIMENSION_LIGHTS = 8;
static const uint PATH_TRACE_DIMENSION_EMISSIVE = PATH_TRACE_DIMENSION_LIGHTS + PATH_TRACE_LIGHT_CANDIDATE_COUNT + 1u;
static const uint PATH_TRACE_DIMENSIONS_PER_BOUNCE = PATH_TRACE_DIMENSION_EMISSIVE + 3u;
// 発光面の次イベント推定のレイが、光の点で当たったとみなす長さの許し（光の点までの長さに掛ける割合。float の位置の誤差より十分大きく、光の点の前にある物を
// 見落とさない程度に小さい、自分で決めた値。PT5）
static const float PATH_TRACE_EMISSIVE_DISTANCE_TOLERANCE = 1e-3f;
static const uint PATH_TRACE_FIRST_BOUNCE_DIMENSION = 2;

// カメラのレイが外れたときの色（その視点の空が on なら空の式と太陽の円（星と月は PT6）。off なら消す色）
// pixelAngle は 1 画素の角の大きさ（星と月の縁の幅。ラスターの SkyPixel.hlsli の length(fwidth(ray)) にあたる。PT6 の 6d）
float3 EvaluatePathTraceCameraBackground(float3 direction, float pixelAngle)
{
    float3 color = g_ptBackground;
    if (g_ptSkyEnabled != 0u)
    {
        float3 mieScatter;
        float cloudAlpha;
        color = EvaluateSkyRadiance(direction, mieScatter, cloudAlpha);
        AddSkySunDisk(direction, mieScatter, color);
        // 星・月の円盤・暗い所の下限（ラスターと同じ関数と順番。照り返しの環境には足さない: キューブにも入っていない。計画の問 T40 の A）
        AddSkyCelestial(direction, pixelAngle, cloudAlpha, color);
        color = max(color, 0.0f);
    }
    return color;
}

// 照り返しのレイが外れたときの環境（ラスターと同じ入力。環境の光が on ならキューブのミップ 0 × 強さ（太陽の円は入っていないので、太陽は次イベント推定だけで
// 数える）、off なら環境光の色の一様な空。計画の問 T24）
float3 EvaluatePathTraceEnvironment(float3 direction)
{
    float3 color = g_ptAmbientColor;
    if (g_ptEnvironmentIntensity > 0.0f)
    {
        const TextureCube environment = ResourceDescriptorHeap[g_ptEnvironmentMapIndex];
        color = environment.SampleLevel(g_LinearClampSampler, direction, 0.0f).rgb * g_ptEnvironmentIntensity;
    }
    return color;
}

// 環境の累積和を使うか（環境の光が on で表があり、引き方が BSDF だけでない。PT4）
bool UsesPathTraceEnvironmentSampling()
{
    return g_ptEnvironmentTableEnabled != 0u && g_ptEnvironmentIntensity > 0.0f && g_ptEnvironmentSampling != PATH_TRACE_ENVIRONMENT_BSDF_ONLY;
}

// MIS の 2 乗の重み（自分の pdf と、もう一方の pdf）
float ComputePathTracePowerHeuristic(float pdf, float otherPdf)
{
    const float a = pdf * pdf;
    const float b = otherPdf * otherPdf;
    return a + b > 0.0f ? a / (a + b) : 0.0f;
}

// 当たりの点の、環境の次イベント推定（累積和で向きを 1 つ引き、影のレイ。MIS なら BSDF の pdf と 2 乗の重みで混ぜる。PT4）。isLastBounce は反射の上限の点
// （次の BSDF のレイを飛ばさないので、MIS でも重み 1。次イベント推定だけの形と平均がそろう）
float3 ShadePathTraceEnvironmentLight(PathTraceHit hit, float3 toEye, PathTraceBsdf bsdf, uint2 pixel, uint dimension, bool isLastBounce)
{
    const StructuredBuffer<float> table = ResourceDescriptorHeap[g_ptEnvironmentTableIndex];
    const float4 random = float4(PathTraceRandom(pixel, g_ptSampleIndex, dimension), PathTraceRandom(pixel, g_ptSampleIndex, dimension + 1u),
        PathTraceRandom(pixel, g_ptSampleIndex, dimension + 2u), PathTraceRandom(pixel, g_ptSampleIndex, dimension + 3u));
    float environmentPdf;
    const float3 toLight = SamplePathTraceEnvironmentDirection(table, random, environmentPdf);
    float3 result = 0.0f;
    if (environmentPdf > 0.0f)
    {
        const float3 bsdfValue = EvaluatePathTraceBsdf(bsdf, toEye, toLight);
        if (any(bsdfValue > 0.0f) &&
            !IsPathTraceOccluded(MakePathTraceShadowOrigin(hit.position, hit.faceNormal, toLight), toLight, PATH_TRACE_RAY_MAX_DISTANCE))
        {
            float weight = 1.0f;
            if (g_ptEnvironmentSampling == PATH_TRACE_ENVIRONMENT_MIS && !isLastBounce)
            {
                const float bsdfPdf = ComputePathTraceBsdfPdf(bsdf, toEye, toLight, ComputePathTraceSpecularProbability(bsdf, toEye));
                weight = ComputePathTracePowerHeuristic(environmentPdf, bsdfPdf);
            }
            result = bsdfValue * EvaluatePathTraceEnvironment(toLight) * (weight / environmentPdf);
        }
    }
    return result;
}

// 発光の三角形の表を使うか（表があり、引き方が BSDF だけでない。PT5）
bool UsesPathTraceEmissiveSampling()
{
    return g_ptEmissiveTriangleCount > 0u && g_ptEnvironmentSampling != PATH_TRACE_ENVIRONMENT_BSDF_ONLY;
}

// 発光の三角形の表で、選ぶ確率 probability の三角形（面積 area）の点を、距離の 2 乗 distanceSq、光の面の余弦 cosLight（絶対値）から見たときの、立体角あたりの pdf
float ComputePathTraceEmissivePdf(float probability, float area, float distanceSq, float cosLight)
{
    return probability > 0.0f && area > 0.0f && cosLight > 0.0f ? probability * distanceSq / (area * cosLight) : 0.0f;
}

// 当たりの点の、発光面の次イベント推定（表から三角形と点を 1 つ引き、その点へレイを飛ばして、光の点に当たった面の発光を数える。MIS なら BSDF の pdf と 2 乗の重みで
// 混ぜる。PT5）。isLastBounce は反射の上限の点（次の BSDF のレイを飛ばさないので、MIS でも重み 1）
float3 ShadePathTraceEmissiveLight(PathTraceHit hit, float3 toEye, PathTraceBsdf bsdf, uint2 pixel, uint dimension, bool isLastBounce)
{
    const StructuredBuffer<PathTraceEmissiveTriangle> table = ResourceDescriptorHeap[g_ptEmissiveTableIndex];
    const float select = PathTraceRandom(pixel, g_ptSampleIndex, dimension);
    const float2 random = float2(PathTraceRandom(pixel, g_ptSampleIndex, dimension + 1u), PathTraceRandom(pixel, g_ptSampleIndex, dimension + 2u));
    const uint index = SearchPathTraceEmissiveCdf(table, g_ptEmissiveTriangleCount, select);
    const PathTraceEmissiveTriangle light = table[index];
    const float3 weights = SamplePathTraceTriangleBarycentrics(random);
    const float3 lightPoint = light.position0 * weights.x + light.position1 * weights.y + light.position2 * weights.z;
    const float3 faceCross = cross(light.position1 - light.position0, light.position2 - light.position0);
    const float doubleArea = length(faceCross);
    // レイの始点は面から少しずらした点にし、向きと長さと pdf はその始点から光の点へ測る（レイが光の点を通り、照り返しのレイの側の pdf（ずらした始点からの長さ）とそろう）
    const float3 origin = MakePathTraceShadowOrigin(hit.position, hit.faceNormal, lightPoint - hit.position);
    const float3 toPoint = lightPoint - origin;
    const float distanceSq = dot(toPoint, toPoint);
    if (!(distanceSq > 0.0f) || !(doubleArea > 0.0f))
    {
        return 0.0f;
    }
    const float3 toLight = toPoint * rsqrt(distanceSq);
    const float cosLight = abs(dot(faceCross, toLight)) / doubleArea;
    const float lightPdf = ComputePathTraceEmissivePdf(GetPathTraceEmissiveTriangleProbability(table, index), 0.5f * doubleArea, distanceSq, cosLight);
    if (!(lightPdf > 0.0f))
    {
        return 0.0f;
    }
    const float3 bsdfValue = EvaluatePathTraceBsdf(bsdf, toEye, toLight);
    if (!any(bsdfValue > 0.0f))
    {
        return 0.0f;
    }
    // 光の点へ、カメラと照り返しのレイと同じ当たり方で飛ばす（影を落とさない印の物も遮る。BSDF のレイと同じ見え方にして、MIS の 2 つの数え方をそろえる）。
    // 当たった三角形が引いた三角形と同じときだけ、その面の発光を数える（手前の物に当たれば遮られた。長さの許しで見ると、許しより薄い物の裏の面（薄い板の
    // 上の蓋など）を表の面の当たりで数えてしまう。片面の材質の裏から見たときは、裏を通り抜けて先へ行くので数えない）
    const float pointDistance = sqrt(distanceSq);
    const PathTraceEmissionHit emission = TracePathTraceEmissionRay(origin, toLight, pointDistance * (1.0f + PATH_TRACE_EMISSIVE_DISTANCE_TOLERANCE));
    if (!emission.isHit || emission.entryIndex != light.entryIndex || emission.primitiveIndex != light.primitiveIndex)
    {
        return 0.0f;
    }
    float weight = 1.0f;
    if (g_ptEnvironmentSampling == PATH_TRACE_ENVIRONMENT_MIS && !isLastBounce)
    {
        const float bsdfPdf = ComputePathTraceBsdfPdf(bsdf, toEye, toLight, ComputePathTraceSpecularProbability(bsdf, toEye));
        weight = ComputePathTracePowerHeuristic(lightPdf, bsdfPdf);
    }
    return bsdfValue * emission.emissive * (weight / lightPdf);
}

// 照り返しのレイが発光面に当たったときの発光の重み（hit はその当たり、direction はレイの向き、distance は前の当たりからの長さ、bsdfPdf は前の当たりで向きを引いた pdf。
// 表に無い発光面は、どの引き方でも 1。表にあれば、MIS なら 2 乗の重み、次イベント推定だけなら 0。PT5）
float GetPathTraceEmissiveHitWeight(PathTraceHit hit, float3 direction, float distance, float bsdfPdf)
{
    if (!UsesPathTraceEmissiveSampling() || hit.entryIndex >= g_ptEmissiveBaseCount)
    {
        return 1.0f;
    }
    const ByteAddressBuffer ring = ResourceDescriptorHeap[g_ptUploadRingIndex];
    const uint base = ring.Load(g_ptEmissiveBaseOffset + hit.entryIndex * 4u);
    if (base == PATH_TRACE_NO_EMISSIVE_BASE || base + hit.primitiveIndex >= g_ptEmissiveTriangleCount)
    {
        return 1.0f;
    }
    const StructuredBuffer<PathTraceEmissiveTriangle> table = ResourceDescriptorHeap[g_ptEmissiveTableIndex];
    const uint index = base + hit.primitiveIndex;
    const PathTraceEmissiveTriangle light = table[index];
    const float3 faceCross = cross(light.position1 - light.position0, light.position2 - light.position0);
    const float doubleArea = length(faceCross);
    const float cosLight = doubleArea > 0.0f ? abs(dot(faceCross, direction)) / doubleArea : 0.0f;
    const float lightPdf = ComputePathTraceEmissivePdf(GetPathTraceEmissiveTriangleProbability(table, index), 0.5f * doubleArea, distance * distance, cosLight);
    if (!(lightPdf > 0.0f))
    {
        return 1.0f; // 選ばれない三角形（見積もりが 0）は、BSDF のレイだけが数える
    }
    return g_ptEnvironmentSampling == PATH_TRACE_ENVIRONMENT_NEXT_EVENT_ONLY ? 0.0f : ComputePathTracePowerHeuristic(bsdfPdf, lightPdf);
}

// 照り返しのレイが外れたときの環境の重み（BSDF の pdf bsdfPdf で引いた向き。MIS なら 2 乗の重み、次イベント推定だけなら 0、BSDF だけなら 1。PT4）
float GetPathTraceEnvironmentMissWeight(float3 direction, float bsdfPdf)
{
    float weight = 1.0f;
    if (UsesPathTraceEnvironmentSampling())
    {
        if (g_ptEnvironmentSampling == PATH_TRACE_ENVIRONMENT_NEXT_EVENT_ONLY)
        {
            weight = 0.0f;
        }
        else
        {
            const StructuredBuffer<float> table = ResourceDescriptorHeap[g_ptEnvironmentTableIndex];
            weight = ComputePathTracePowerHeuristic(bsdfPdf, GetPathTraceEnvironmentPdf(table, direction));
        }
    }
    return weight;
}

// レイの円錐の広がりの角の上限（PT6 の 6d。計画の 5）
static const float PATH_TRACE_CONE_MAX_ANGLE = 0.25f * PBR_PI;

// 明るさの上限（PT6 の 6c。問 T36 の A）: 2 回目以降（bounce が 1 以上）の 1 回の寄与の輝度が上限を超えたら、色の比を保って上限まで縮める。
// カメラのレイの当たり（直接見える物と、1 回目の点の直接光）は縮めない。上限が 0 なら何もしない（絵は 6b と同じ）。有限でない値は比べが偽になり、そのまま数える
float3 ClampPathTraceContribution(float3 contribution, uint bounce)
{
    if (bounce == 0u || !(g_ptLuminanceClamp > 0.0f))
    {
        return contribution;
    }
    const float luminance = dot(contribution, float3(0.2126f, 0.7152f, 0.0722f));
    return luminance > g_ptLuminanceClamp ? contribution * (g_ptLuminanceClamp / luminance) : contribution;
}

// 絵の経路（カメラのレイの origin と direction から、放射輝度を返す）
// pixelWidth と pixelAngle は、カメラのレイの円錐の出どころでの幅（正射影）と広がりの角（透視。どちらも 1 画素ぶん。PT6 の 6d）
float3 TracePathTraceImage(uint2 pixel, float3 origin, float3 direction, float pixelWidth, float pixelAngle)
{
    float3 radiance = 0.0f;
    float3 throughput = 1.0f;
    float bsdfPdf = 0.0f; // 前の当たりで今の向きを引いた pdf（カメラのレイは 0。PT4）
    const bool usesEnvironmentSampling = UsesPathTraceEnvironmentSampling();
    const bool usesEmissiveSampling = UsesPathTraceEmissiveSampling();
    float pathRoughness = 0.0f; // ここまでの粗さ（当たった面の粗さの最大。経路の正則化。PT6 の 6c）
    float coneWidth = pixelWidth; // レイの円錐の今の出どころでの幅（テクスチャのミップ。PT6 の 6d。計画の問 T39 の A）
    float coneAngle = pixelAngle; // レイの円錐の広がりの角
    [loop] for (uint bounce = 0u; ; ++bounce)
    {
        // カメラのレイの当たりはミップ 0（ジッターで画素の中の平均になる）。照り返しのレイの当たりは円錐の幅のミップ
        PathTraceHit hit = TracePathTraceRayCone(origin, direction, bounce == 0u ? 0.0f : coneWidth, bounce == 0u ? 0.0f : coneAngle);
        if (!hit.isHit)
        {
            radiance += ClampPathTraceContribution(throughput * (bounce == 0u ? EvaluatePathTraceCameraBackground(direction, pixelAngle)
                                                                              : EvaluatePathTraceEnvironment(direction) * GetPathTraceEnvironmentMissWeight(direction, bsdfPdf)),
                bounce);
            break;
        }
        // 経路の正則化（PT6 の 6c。問 T38 の A）: 2 回目以降の面の粗さを、強さ × ここまでの粗さ以上にしてから BSDF を作る。
        // 光の引きも BSDF の引きも同じ粗さで値と pdf を出すので、MIS の重みは崩れない。強さが 0 なら何もしない（絵は 6b と同じ）
        if (g_ptRegularization > 0.0f)
        {
            if (bounce > 0u)
            {
                hit.surface.roughness = max(hit.surface.roughness, g_ptRegularization * pathRoughness);
            }
            pathRoughness = max(pathRoughness, saturate(hit.surface.roughness));
        }
        const PathTraceSurface surface = hit.surface;
        if (surface.isUnlit)
        {
            radiance += ClampPathTraceContribution(throughput * surface.baseColor, bounce);
            break;
        }
        const float3 toEye = -direction;
        const PathTraceBsdf bsdf = MakePathTraceEnergyBsdf(surface, toEye);
        const uint dimension = PATH_TRACE_FIRST_BOUNCE_DIMENSION + bounce * PATH_TRACE_DIMENSIONS_PER_BOUNCE;
        // 発光（カメラのレイの当たりは重み 1。照り返しのレイの当たりは、発光の三角形の表があれば MIS の重み。PT5）
        const float emissiveWeight = bounce > 0u && usesEmissiveSampling && any(surface.emissive > 0.0f)
            ? GetPathTraceEmissiveHitWeight(hit, direction, length(hit.position - origin), bsdfPdf)
            : 1.0f;
        float3 lighting = surface.emissive * emissiveWeight + ShadePathTraceSampledDirectLighting(hit, toEye, bsdf, pixel, dimension + PATH_TRACE_DIMENSION_LIGHTS);
        if (usesEnvironmentSampling)
        {
            lighting += ShadePathTraceEnvironmentLight(hit, toEye, bsdf, pixel, dimension + PATH_TRACE_DIMENSION_ENVIRONMENT, bounce >= g_ptMaxBounceCount);
        }
        if (usesEmissiveSampling)
        {
            lighting += ShadePathTraceEmissiveLight(hit, toEye, bsdf, pixel, dimension + PATH_TRACE_DIMENSION_EMISSIVE, bounce >= g_ptMaxBounceCount);
        }
        radiance += ClampPathTraceContribution(throughput * lighting, bounce);
        if (bounce >= g_ptMaxBounceCount)
        {
            break;
        }
        const float3 random = float3(PathTraceRandom(pixel, g_ptSampleIndex, dimension), PathTraceRandom(pixel, g_ptSampleIndex, dimension + 1u),
            PathTraceRandom(pixel, g_ptSampleIndex, dimension + 2u));
        float3 nextDirection;
        const float3 weight = SamplePathTraceBsdf(bsdf, toEye, random, nextDirection, bsdfPdf);
        if (all(weight <= 0.0f))
        {
            break;
        }
        throughput *= weight;
        // ロシアンルーレット（残る確率は経路の重みの輝度。残ったら確率で割って、期待値を変えない）
        if (bounce >= PATH_TRACE_RUSSIAN_ROULETTE_START)
        {
            const float survival = min(dot(throughput, float3(0.2126f, 0.7152f, 0.0722f)), PATH_TRACE_RUSSIAN_ROULETTE_MAX);
            if (!(PathTraceRandom(pixel, g_ptSampleIndex, dimension + 3u) < survival))
            {
                break;
            }
            throughput /= survival;
        }
        // 円錐: 当たりまでの長さぶん幅を広げ、面の粗さで角を広げる（Pbr は 粗さ²、拡散だけの面は上限。上限は π/4。PT6 の 6d）
        coneWidth += coneAngle * length(hit.position - origin);
        coneAngle = min(coneAngle + (surface.isPbr ? saturate(surface.roughness) * saturate(surface.roughness) : PATH_TRACE_CONE_MAX_ANGLE), PATH_TRACE_CONE_MAX_ANGLE);
        origin = MakePathTraceShadowOrigin(hit.position, hit.faceNormal, nextDirection);
        direction = nextDirection;
    }
    return radiance;
}

// 光だけの出す物の基本色（ラスターの LIGHTING_ONLY_BASE_COLOR と同じ値。MaterialDebugView.hlsli）
static const float PATH_TRACE_LIGHTING_ONLY_BASE_COLOR = 0.5f;

// 当たった点から、絵でない出す物の値を作る（direction はレイの向き。絵は TracePathTraceImage）
float3 ShadePathTraceOutput(PathTraceHit hit, float3 direction, float pixelAngle)
{
    const bool isLightingOnly = g_ptOutput == PATH_TRACE_OUTPUT_LIGHTING_ONLY_NO_SHADOW;
    if (!hit.isHit)
    {
        return isLightingOnly ? EvaluatePathTraceCameraBackground(direction, pixelAngle) : float3(0.0f, 0.0f, 0.0f);
    }
    const PathTraceSurface surface = hit.surface;
    float3 result = 0.0f;
    if (isLightingOnly)
    {
        // ラスターと同じ形の BSDF（PT2。単位の確かめ用）
        result = surface.isUnlit ? PATH_TRACE_LIGHTING_ONLY_BASE_COLOR.xxx
                                 : ShadePathTraceDirectLighting(hit, -direction, MakePathTraceBsdf(surface, PATH_TRACE_LIGHTING_ONLY_BASE_COLOR.xxx), false);
    }
    else if (g_ptOutput == PATH_TRACE_OUTPUT_BASE_COLOR)
    {
        result = surface.baseColor;
    }
    else if (g_ptOutput == PATH_TRACE_OUTPUT_NORMAL)
    {
        result = SrgbToLinear(surface.normal * 0.5f + 0.5f);
    }
    else if (g_ptOutput == PATH_TRACE_OUTPUT_VERTEX_NORMAL)
    {
        result = SrgbToLinear(surface.geometricNormal * 0.5f + 0.5f);
    }
    else if (g_ptOutput == PATH_TRACE_OUTPUT_EMISSIVE)
    {
        result = surface.emissive;
    }
    else if (g_ptOutput == PATH_TRACE_OUTPUT_METALLIC)
    {
        result = SrgbToLinear(surface.metallic.xxx);
    }
    else if (g_ptOutput == PATH_TRACE_OUTPUT_ROUGHNESS)
    {
        result = SrgbToLinear(saturate(surface.roughness).xxx);
    }
    return result;
}

[numthreads(PATH_TRACE_GROUP_SIZE, PATH_TRACE_GROUP_SIZE, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID)
{
    const uint2 pixel = uint2(dispatchId.x, dispatchId.y + g_ptBandRowStart); // 行の帯の中の位置から画面の位置へ（PT6 の時間の枠）
    if (pixel.x >= g_ptWidth || pixel.y >= g_ptHeight)
    {
        return;
    }
    // 画素の中の位置（箱のフィルター。0 番目のサンプルも揺らす）
    const float2 jitter = float2(PathTraceRandom(pixel, g_ptSampleIndex, 0u), PathTraceRandom(pixel, g_ptSampleIndex, 1u));
    const float2 uv = (float2(pixel) + jitter) / float2(g_ptWidth, g_ptHeight);
    // NDC（左上が (-1, 1)）の近い面と遠い面の点をビューへ戻し、ワールドの原点と向きにする（Ray::TryFromScreenPoint と同じ形。正射影でも正しい）
    const float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);
    const float4 nearView = mul(float4(ndc, 0.0f, 1.0f), g_ptInverseProjection);
    const float4 farView = mul(float4(ndc, 1.0f, 1.0f), g_ptInverseProjection);
    const float3 nearPoint = nearView.xyz / nearView.w;
    const float3 origin = mul(float4(nearPoint, 1.0f), g_ptInverseView).xyz;
    const float3 direction = normalize(mul(float4(farView.xyz / farView.w - nearPoint, 0.0f), g_ptInverseView).xyz);
    // 1 画素右のレイとの差から、円錐の幅（正射影）と角（透視）を出す（PT6 の 6d。星と月の縁の幅と、照り返しのテクスチャのミップ）
    const float2 ndcRight = ndc + float2(2.0f / float(g_ptWidth), 0.0f);
    const float4 nearViewRight = mul(float4(ndcRight, 0.0f, 1.0f), g_ptInverseProjection);
    const float4 farViewRight = mul(float4(ndcRight, 1.0f, 1.0f), g_ptInverseProjection);
    const float3 nearPointRight = nearViewRight.xyz / nearViewRight.w;
    const float3 originRight = mul(float4(nearPointRight, 1.0f), g_ptInverseView).xyz;
    const float3 directionRight = normalize(mul(float4(farViewRight.xyz / farViewRight.w - nearPointRight, 0.0f), g_ptInverseView).xyz);
    const float pixelWidth = length(originRight - origin);
    const float pixelAngle = length(directionRight - direction);
    float3 value = g_ptOutput == PATH_TRACE_OUTPUT_IMAGE ? TracePathTraceImage(pixel, origin, direction, pixelWidth, pixelAngle)
                                                         : ShadePathTraceOutput(TracePathTraceRay(origin, direction), direction, pixelAngle);
    // 有限でない値は足さない（0 にする）。数える UAV があれば数える（帯の右に出す。PT6）
    if (any(!isfinite(value)))
    {
        value = 0.0f;
        if (g_ptNonFiniteCounterIndex != PATH_TRACE_NO_NON_FINITE_COUNTER)
        {
            RWStructuredBuffer<uint> nonFiniteCounter = ResourceDescriptorHeap[g_ptNonFiniteCounterIndex];
            InterlockedAdd(nonFiniteCounter[0], 1u);
        }
    }
    // 蓄積（0 番目のサンプルは前の中身を読まない = やり直し）
    RWStructuredBuffer<float4> accumulation = ResourceDescriptorHeap[g_ptAccumulationUavIndex];
    const uint index = pixel.y * g_ptWidth + pixel.x;
    const float4 previous = g_ptSampleIndex == 0u ? float4(0.0f, 0.0f, 0.0f, 0.0f) : accumulation[index];
    accumulation[index] = float4(previous.rgb + value, previous.w + 1.0f);
}
