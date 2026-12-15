// パストレースの発光の三角形の表を作る計算シェーダー（PT5。計画 plan_future/final_pt5.md の 5a）。場面の指紋が変わったフレームに、PathTracePass が 3 回流す
// （標準の計算のルートシグネチャ。FW12-GPU-001）。表の並びは PathTraceEmissive.hlsli。
// - 段 0（三角形ごと。1024 本ずつのグループ）: 一覧（PathTraceEmissiveGeometry）から自分の三角形の幾何を引き、頂点を読んでワールドへ移し、重み
//   （面積 × 発光の見積もりの輝度）を出して、グループの中の累積和を表の cdf に、グループの和をグループの和の並びに書く。
// - 段 1（1 グループだけ）: グループの和の累積和と、全体の和を書く。
// - 段 2（三角形ごと）: 前のグループまでの和を足し、全体の和で割って、表の終わりを 1 にする（全体の和が 0 なら、行の数で等分した値にする）。
// 発光の見積もり（問 C2 の A）: 材質の発光 × 絵のいちばん小さいミップ（1 × 1 の平均）。三角形の中の模様は見ない（選ぶ確率にだけ効き、偏りは無い。
// 光る点の値は、引いた点で材質の式どおりに読む。PathTraceCS.hlsl）。
// 資源の番号（b12）: 0 はアップロードのリング全体の生の SRV、1 は幾何の表の生の SRV、2 は表の UAV、3 はグループの和の UAV。
// Debug と Development だけでビルドする（Directory.Build.targets の PathTrace*.hlsl）。
#include "ComputeCommon.hlsli"
#include "PathTraceEmissive.hlsli"

cbuffer PathTraceEmissiveTableBuffer : register(ENGINE_COMPUTE_CONSTANTS_REGISTER)
{
    uint g_pteStage;               // 0・1・2（C++ の PathTraceEmissiveTableCB）
    uint g_pteTriangleCount;       // 表の行の数（1 以上）
    uint g_pteGeometryCount;       // 一覧の行の数（1 以上）
    uint g_pteGeometryOffset;      // 一覧の、リングの頭からのバイトの位置
    uint g_pteMaterialTableOffset; // 材質の表の、リングの頭からのバイトの位置
    uint g_pteGroupCount;          // 段 0 と段 2 のグループの数（PATH_TRACE_EMISSIVE_GROUP_SUM_COUNT まで）
    uint2 g_ptePad;
};

static const uint PATH_TRACE_EMISSIVE_INDEX_RING = 0;
static const uint PATH_TRACE_EMISSIVE_INDEX_GEOMETRY_TABLE = 1;
static const uint PATH_TRACE_EMISSIVE_INDEX_TABLE = 2;
static const uint PATH_TRACE_EMISSIVE_INDEX_GROUP_SUMS = 3;
// 幾何の表（RaytracingGeometryEntry の 32 バイト）と頂点（32 バイト。位置 0、UV 24）と材質の表（128 バイト）の並び（PathTraceScene.hlsli と同じ値。
// PathTraceScene.hlsli は b13 の g_pt* を読むので、ここでは include しない）
static const uint PATH_TRACE_EMISSIVE_GEOMETRY_ENTRY_SIZE = 32;
static const uint PATH_TRACE_EMISSIVE_VERTEX_SIZE = 32;
static const uint PATH_TRACE_EMISSIVE_MATERIAL_SIZE = 128;
static const uint PATH_TRACE_EMISSIVE_MATERIAL_KIND_PBR = 0;
static const uint PATH_TRACE_EMISSIVE_MATERIAL_FLAG_UNLIT = 1u << 0;
static const uint PATH_TRACE_EMISSIVE_MATERIAL_FLAG_EMISSION_ALPHA_MASK = 1u << 6;

groupshared float g_pteScan[PATH_TRACE_EMISSIVE_GROUP_SIZE];

// グループの中の g_pteScan を、含む形の累積和にする（グループの全部の線が呼ぶ）
void ScanPathTraceEmissiveGroup(uint local)
{
    GroupMemoryBarrierWithGroupSync();
    [unroll] for (uint offset = 1u; offset < PATH_TRACE_EMISSIVE_GROUP_SIZE; offset *= 2u)
    {
        const float previous = local >= offset ? g_pteScan[local - offset] : 0.0f;
        GroupMemoryBarrierWithGroupSync();
        g_pteScan[local] += previous;
        GroupMemoryBarrierWithGroupSync();
    }
}

// 絵のいちばん小さいミップの色（1 × 1 なら絵の平均）
float4 LoadPathTraceEmissiveAverage(uint textureIndex)
{
    const Texture2D<float4> source = ResourceDescriptorHeap[NonUniformResourceIndex(textureIndex)];
    uint width;
    uint height;
    uint levels;
    source.GetDimensions(0u, width, height, levels);
    return source.Load(int3(0, 0, (int)max(levels, 1u) - 1));
}

// 材質の発光の見積もり（線形。PathTraceScene.hlsli の MakePathTraceSurface の発光の式の、絵を平均にした形）
float3 EstimatePathTraceEmission(ByteAddressBuffer ring, uint materialIndex)
{
    const uint base = g_pteMaterialTableOffset + materialIndex * PATH_TRACE_EMISSIVE_MATERIAL_SIZE;
    const uint4 header0 = ring.Load4(base);      // 種類、印、基本色の絵、法線の絵
    const uint4 header1 = ring.Load4(base + 16); // 金属と粗さの絵、発光の絵、苔の絵、切り抜きの境目
    const float4 baseColor = asfloat(ring.Load4(base + 32));
    const float3 emissive = asfloat(ring.Load3(base + 48));
    if ((header0.y & PATH_TRACE_EMISSIVE_MATERIAL_FLAG_UNLIT) != 0u)
    {
        return 0.0f;
    }
    if (header0.x == PATH_TRACE_EMISSIVE_MATERIAL_KIND_PBR)
    {
        return emissive * LoadPathTraceEmissiveAverage(header1.y).rgb;
    }
    const float4 texColor = LoadPathTraceEmissiveAverage(header0.z);
    const float mask = (header0.y & PATH_TRACE_EMISSIVE_MATERIAL_FLAG_EMISSION_ALPHA_MASK) != 0u ? texColor.a : 1.0f;
    return baseColor.rgb * texColor.rgb * (emissive.x * mask);
}

// 一覧の中の、三角形 triangleIndex を含む行（最初の行が triangleIndex 以下の、いちばん後ろの行）
uint FindPathTraceEmissiveGeometry(ByteAddressBuffer ring, uint triangleIndex)
{
    uint low = 0u;
    uint high = g_pteGeometryCount - 1u;
    [loop] while (low < high)
    {
        const uint middle = (low + high + 1u) / 2u;
        const uint first = ring.Load(g_pteGeometryOffset + middle * PATH_TRACE_EMISSIVE_GEOMETRY_SIZE + 8u);
        if (first <= triangleIndex)
        {
            low = middle;
        }
        else
        {
            high = middle - 1u;
        }
    }
    return low;
}

// 段 0: 三角形を読んで行を書き、重みを返す
float WritePathTraceEmissiveTriangle(uint triangleIndex)
{
    const ByteAddressBuffer ring = ResourceDescriptorHeap[GetComputeIndex(PATH_TRACE_EMISSIVE_INDEX_RING)];
    const ByteAddressBuffer geometryTable = ResourceDescriptorHeap[GetComputeIndex(PATH_TRACE_EMISSIVE_INDEX_GEOMETRY_TABLE)];
    RWStructuredBuffer<PathTraceEmissiveTriangle> table = ResourceDescriptorHeap[GetComputeIndex(PATH_TRACE_EMISSIVE_INDEX_TABLE)];
    const uint geometry = FindPathTraceEmissiveGeometry(ring, triangleIndex);
    const uint geometryBase = g_pteGeometryOffset + geometry * PATH_TRACE_EMISSIVE_GEOMETRY_SIZE;
    const uint4 header = ring.Load4(geometryBase); // 幾何の表の番号、三角形の数、最初の行、材質の表の番号
    const float4 row0 = asfloat(ring.Load4(geometryBase + PATH_TRACE_EMISSIVE_GEOMETRY_TRANSFORM_OFFSET));
    const float4 row1 = asfloat(ring.Load4(geometryBase + PATH_TRACE_EMISSIVE_GEOMETRY_TRANSFORM_OFFSET + 16u));
    const float4 row2 = asfloat(ring.Load4(geometryBase + PATH_TRACE_EMISSIVE_GEOMETRY_TRANSFORM_OFFSET + 32u));
    const uint primitive = triangleIndex - header.z;
    // 幾何の表の 1 つ（z 頂点の生の SRV、w インデックスの生の SRV。values.x 最初のインデックス）
    const uint4 entry = geometryTable.Load4(header.x * PATH_TRACE_EMISSIVE_GEOMETRY_ENTRY_SIZE);
    const uint4 values = geometryTable.Load4(header.x * PATH_TRACE_EMISSIVE_GEOMETRY_ENTRY_SIZE + 16u);
    const ByteAddressBuffer indices = ResourceDescriptorHeap[NonUniformResourceIndex(entry.w)];
    const ByteAddressBuffer vertices = ResourceDescriptorHeap[NonUniformResourceIndex(entry.z)];
    const uint3 corners = indices.Load3((values.x + primitive * 3u) * 4u);
    float3 positions[3];
    [unroll] for (uint corner = 0u; corner < 3u; ++corner)
    {
        const float4 position = float4(asfloat(vertices.Load3(corners[corner] * PATH_TRACE_EMISSIVE_VERTEX_SIZE)), 1.0f);
        positions[corner] = float3(dot(row0, position), dot(row1, position), dot(row2, position));
    }
    PathTraceEmissiveTriangle record;
    record.position0 = positions[0];
    record.entryIndex = header.x;
    record.position1 = positions[1];
    record.primitiveIndex = primitive;
    record.position2 = positions[2];
    record.cdf = 0.0f;
    table[triangleIndex] = record;
    const float3 emission = EstimatePathTraceEmission(ring, header.w);
    const float weight = ComputePathTraceTriangleArea(positions[0], positions[1], positions[2]) * dot(emission, float3(0.2126f, 0.7152f, 0.0722f));
    return weight > 0.0f ? min(weight, 1e30f) : 0.0f; // 負と NaN は 0、無限は大きな有限の値（累積和を有限に保つ）
}

[numthreads(PATH_TRACE_EMISSIVE_GROUP_SIZE, 1, 1)]
void main(uint3 dispatchId : SV_DispatchThreadID, uint3 groupId : SV_GroupID, uint3 localId : SV_GroupThreadID)
{
    const uint local = localId.x;
    const uint triangleIndex = dispatchId.x;
    RWStructuredBuffer<float> groupSums = ResourceDescriptorHeap[GetComputeIndex(PATH_TRACE_EMISSIVE_INDEX_GROUP_SUMS)];
    if (g_pteStage == 0u)
    {
        g_pteScan[local] = triangleIndex < g_pteTriangleCount ? WritePathTraceEmissiveTriangle(triangleIndex) : 0.0f;
        ScanPathTraceEmissiveGroup(local);
        if (triangleIndex < g_pteTriangleCount)
        {
            RWStructuredBuffer<PathTraceEmissiveTriangle> table = ResourceDescriptorHeap[GetComputeIndex(PATH_TRACE_EMISSIVE_INDEX_TABLE)];
            table[triangleIndex].cdf = g_pteScan[local];
        }
        if (local == PATH_TRACE_EMISSIVE_GROUP_SIZE - 1u)
        {
            groupSums[groupId.x] = g_pteScan[local];
        }
    }
    else if (g_pteStage == 1u)
    {
        g_pteScan[local] = local < g_pteGroupCount ? groupSums[local] : 0.0f;
        ScanPathTraceEmissiveGroup(local);
        if (local < g_pteGroupCount)
        {
            groupSums[local] = g_pteScan[local];
        }
        if (local == PATH_TRACE_EMISSIVE_GROUP_SIZE - 1u)
        {
            groupSums[PATH_TRACE_EMISSIVE_GROUP_SUM_COUNT] = g_pteScan[local]; // 全体の和
        }
    }
    else if (triangleIndex < g_pteTriangleCount)
    {
        RWStructuredBuffer<PathTraceEmissiveTriangle> table = ResourceDescriptorHeap[GetComputeIndex(PATH_TRACE_EMISSIVE_INDEX_TABLE)];
        const float total = groupSums[PATH_TRACE_EMISSIVE_GROUP_SUM_COUNT];
        float cdf = (float)(triangleIndex + 1u) / (float)g_pteTriangleCount;
        if (total > 0.0f)
        {
            const float offset = groupId.x > 0u ? groupSums[groupId.x - 1u] : 0.0f;
            cdf = min((table[triangleIndex].cdf + offset) / total, 1.0f);
        }
        table[triangleIndex].cdf = triangleIndex + 1u == g_pteTriangleCount ? 1.0f : cdf;
    }
}
