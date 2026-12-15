// GPU の粒の土台（GpuParticlePass）: 水の粒（滴・しぶき・滝つぼのしぶきと霧・密なしぶき・泡の輪）ごとに、平行光源の光が当たる割合（影と雲の影。0〜1）を求め、
// 影の列（粒の枠ごとに float 1 つ）に書く。描く GpuParticleVS が光の項に掛ける（夜の滝つぼのしぶきが、影の中で暗い地面より明るく浮かないように）。
// 進める計算（GpuParticleUpdateCS）のすぐ後に、メインの視点で 1 フレームに 1 回。求め方は描く PS と同じ Shadow.hlsli の ComputeShadowPS で、粒には面が無いので、
// 法線の代わりに光の向きを渡す（にきびを抑えるずらしは光の側へ）。水でない粒（雨・雪・火の粉）と空きの枠は 1 を書く。
// - 影の絵の方式（この CS）: 段の影の絵を、比べるサンプラー（s2。計算のルートシグネチャに無い）の代わりに Load で比べて読む
// - レイの影の方式（GpuParticleShadowRtCS。ENGINE_RAY_TRACED_SHADOW を 1 にしてこの本体を include する）: 影線を RayQuery で場面の TLAS に問い合わせ、
//   草木の影の絵を重ねる。RayQuery の命令を含むので、C++ は DXR の段 1.1 以上の GPU でだけ PSO を作る
#include "ComputeCommon.hlsli"

static const uint GPU_PARTICLE_SHADOW_SLOT_PARTICLES = 0;  // 粒の列（UAV。読むだけ）
static const uint GPU_PARTICLE_SHADOW_SLOT_OUTPUT = 1;     // 影の列（UAV）
static const uint GPU_PARTICLE_SHADOW_SLOT_SHADOW_MAP = 2; // 影の絵（段の値は FrameCB。段が 0 個のフレームは読まない）
static const uint GPU_PARTICLE_SHADOW_SLOT_TLAS = 3;       // 場面の TLAS（レイの版だけが読む）
static const uint GPU_PARTICLE_SHADOW_SLOT_GEOMETRY = 4;   // 場面の幾何の表（レイの版だけが読む）

static const uint GPU_PARTICLE_SHADOW_GROUP_SIZE = 64; // 1 群の数（C++ の kGpuParticleGroupSize と同じ）

// 影の絵の、atlasUv の画素を、深度 depth と比べる（比べるサンプラーの LESS_EQUAL と同じ向き。補間はしない。PCF の 3 × 3 は Shadow.hlsli が回す）
float CompareGpuParticleShadowMap(float2 atlasUv, float depth)
{
    const Texture2D<float> shadowMap = ResourceDescriptorHeap[GetComputeIndex(GPU_PARTICLE_SHADOW_SLOT_SHADOW_MAP)];
    uint width;
    uint height;
    shadowMap.GetDimensions(width, height);
    const int2 texel = int2(saturate(atlasUv) * float2(width - 1, height - 1) + 0.5f);
    return depth <= shadowMap.Load(int3(texel, 0)) ? 1.0f : 0.0f;
}

#if defined(ENGINE_RAY_TRACED_SHADOW) && ENGINE_RAY_TRACED_SHADOW
RaytracingAccelerationStructure GetGpuParticleShadowTlas() { return ResourceDescriptorHeap[GetComputeIndex(GPU_PARTICLE_SHADOW_SLOT_TLAS)]; }
ByteAddressBuffer GetGpuParticleShadowGeometryTable() { return ResourceDescriptorHeap[GetComputeIndex(GPU_PARTICLE_SHADOW_SLOT_GEOMETRY)]; }
#define SHADOW_SCENE_TLAS GetGpuParticleShadowTlas()
#define SHADOW_GEOMETRY_TABLE GetGpuParticleShadowGeometryTable()
#endif
#define SHADOW_SAMPLE_COMPARE(uv, depth) CompareGpuParticleShadowMap(uv, depth)
#define SHADOW_RECEIVES 1.0f
#include "Shadow.hlsli"
#include "GpuParticles.hlsli"

[numthreads(GPU_PARTICLE_SHADOW_GROUP_SIZE, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    RWByteAddressBuffer particles = ResourceDescriptorHeap[GetComputeIndex(GPU_PARTICLE_SHADOW_SLOT_PARTICLES)];
    RWByteAddressBuffer output = ResourceDescriptorHeap[GetComputeIndex(GPU_PARTICLE_SHADOW_SLOT_OUTPUT)];
    const GpuParticle particle = LoadGpuParticle(particles, id.x);
    float lit = 1.0f;
    if (particle.life > 0.0f && IsGpuParticleShadowedKind(GetGpuParticleKind(particle.packed)))
    {
        lit = ComputeShadowPS(particle.position, -normalize(g_lightDirection));
    }
    output.Store(id.x * 4u, asuint(lit));
}
