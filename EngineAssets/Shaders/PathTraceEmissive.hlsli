// パストレースの発光の三角形の表（PT5。計画 plan_future/final_pt5.md）。作る側（PathTraceEmissiveTableCS.hlsl。標準の計算のルートシグネチャ）と、引く側
// （PathTraceCS.hlsl）が共有する。g_pt*（b13）を読まない（作る側のルートシグネチャに b13 は無い）。
// - 発光の幾何の一覧（C++ の PathTraceEmissiveGeometry の 64 バイト。RaytracingScene がリングに書く）: x 幾何の表の番号、y 三角形の数、z 表の中の最初の行、
//   w 材質の表の番号、続いてインスタンスの行列の 3 行（float4 × 3。D3D12_RAYTRACING_INSTANCE_DESC::Transform と同じ）。
// - 表（StructuredBuffer<PathTraceEmissiveTriangle>。48 バイト。C++ の kPathTraceEmissiveTriangleSize）: ワールドの頂点 3 つ、幾何の表の番号、三角形の番号、
//   累積和（重み = 面積 × 発光の見積もりの輝度。表の終わりを 1 にした値。重みの和が 0 なら、行の数で等分した値）。
// - グループの和（StructuredBuffer<float>。PATH_TRACE_EMISSIVE_GROUP_SUM_COUNT + 1 個）: 段 0 がグループごとの和を書き、段 1 がその累積和にする。最後の 1 つが全体の和。
// 引くときは累積和を二分探索して三角形を 1 つ選び（確率は累積和の差）、重心を一様に引く。光の点の放射輝度は、その点へ飛ばしたレイが当たった面の発光で読む
// （BSDF のレイが当たったときと同じ式。PathTraceCS.hlsl）。
#ifndef ENGINE_PATH_TRACE_EMISSIVE_HLSLI
#define ENGINE_PATH_TRACE_EMISSIVE_HLSLI

// 表を作る計算シェーダーの 1 つのグループの線の数（C++ の PathTracePass.cpp の kEmissiveTableGroupSize と同じ）と、グループの数の上限（表の行の上限
// 1024 × 1024 = C++ の kPathTraceMaxEmissiveTriangles）
static const uint PATH_TRACE_EMISSIVE_GROUP_SIZE = 1024;
static const uint PATH_TRACE_EMISSIVE_GROUP_SUM_COUNT = 1024;
// 一覧の 1 行のバイトの数（C++ の PathTraceEmissiveGeometry）
static const uint PATH_TRACE_EMISSIVE_GEOMETRY_SIZE = 64;
static const uint PATH_TRACE_EMISSIVE_GEOMETRY_TRANSFORM_OFFSET = 16;
// 幾何ごとの「表の中の最初の行」の並びの、表に無い印（C++ の kPathTraceNoEmissiveBase）
static const uint PATH_TRACE_NO_EMISSIVE_BASE = 0xFFFFFFFFu;

// 表の 1 行（C++ の kPathTraceEmissiveTriangleSize = 48 バイト）
struct PathTraceEmissiveTriangle
{
    float3 position0;   // ワールドの頂点（元の Mesh の頂点 × インスタンスの行列）
    uint entryIndex;    // 幾何の表の番号
    float3 position1;
    uint primitiveIndex; // サブメッシュの中の三角形の番号（RayQuery の PrimitiveIndex と同じ）
    float3 position2;
    float cdf;          // 累積和（表の終わりを 1）
};

// 三角形の面積
float ComputePathTraceTriangleArea(float3 position0, float3 position1, float3 position2)
{
    return 0.5f * length(cross(position1 - position0, position2 - position0));
}

// 表の index 行が選ばれる確率（累積和の差）
float GetPathTraceEmissiveTriangleProbability(StructuredBuffer<PathTraceEmissiveTriangle> table, uint index)
{
    const float previous = index > 0u ? table[index - 1u].cdf : 0.0f;
    return max(table[index].cdf - previous, 0.0f);
}

// 累積和の [0, count) から、値が u より大きい最初の行（u は 0 以上 1 未満。表の終わりは 1 なので、必ず見つかる）
uint SearchPathTraceEmissiveCdf(StructuredBuffer<PathTraceEmissiveTriangle> table, uint count, float u)
{
    uint low = 0u;
    uint high = count - 1u;
    [loop] while (low < high)
    {
        const uint middle = (low + high) / 2u;
        if (table[middle].cdf > u)
        {
            high = middle;
        }
        else
        {
            low = middle + 1u;
        }
    }
    return low;
}

// 三角形の上の点を一様に引く重心の重み（random は 0〜1 の 2 つ。√ の形）
float3 SamplePathTraceTriangleBarycentrics(float2 random)
{
    const float root = sqrt(random.x);
    const float weight1 = random.y * root;
    return float3(1.0f - root, weight1, root - weight1);
}

#endif // ENGINE_PATH_TRACE_EMISSIVE_HLSLI
