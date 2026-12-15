#include "Engine/Render/GpuParticlePass.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <optional>
#include <span>
#include <vector>

#include "Engine/Graphics/ComputeShader.h"
#include "Engine/Graphics/GpuBuffer.h"
#include "Engine/Graphics/GpuMarkerScope.h"
#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/PipelineStateCache.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/UploadRing.h"
#include "Engine/Platform/Time.h"
#include "Engine/Render/RenderContext.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Render/SceneTargetPass.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// @brief 進める計算の資源の欄（GpuParticleUpdateCS の GPU_PARTICLE_SLOT_* と同じ並び）。
        enum UpdateSlot : std::uint32_t {
            kSlotParticles,
            kSlotFreeList,
            kSlotHits,
            kSlotDepth,
            kSlotCount,
        };
        static_assert(kSlotCount <= kComputeIndexCount, "the GPU particle shaders use more resource indices than the compute root signature has.");

        /// @brief 影の計算の資源の欄（GpuParticleShadowCS の GPU_PARTICLE_SHADOW_SLOT_* と同じ並び）。
        enum ShadowSlot : std::uint32_t {
            kShadowSlotParticles,
            kShadowSlotOutput,
            kShadowSlotShadowMap,
            kShadowSlotTlas,
            kShadowSlotGeometry,
            kShadowSlotCount,
        };
        static_assert(kShadowSlotCount <= kComputeIndexCount, "the GPU particle shadow shader uses more resource indices than the compute root signature has.");

        /// @brief 1 群の数（GpuParticleUpdateCS の GPU_PARTICLE_GROUP_SIZE と同じ）。
        constexpr std::uint32_t kGpuParticleGroupSize = 64;

        /// @brief 1 回に進める秒の上限（止まっていたフレームの後に、粒が飛ばないように）。
        constexpr float kGpuParticleMaxDeltaTime = 0.1f;

        /// @brief 当たりの列の頭のバイト数（当たりの数、生めなかった数、空きの数、決まった順の頭の枠 + 1。GpuParticles.hlsli の GPU_PARTICLE_HITS_FIRST と同じ）。
        constexpr std::uint32_t kHitsHeaderBytes = 16;

        /// @brief 当たりの列の頭の、決まった順の頭の枠 + 1 の位置（バイト。GpuParticles.hlsli の GPU_PARTICLE_HITS_RING_BASE と同じ。0 は off）。
        constexpr std::uint64_t kHitsRingBaseOffset = 12;

        /// @brief 進める計算の定数（GpuParticleUpdateCS の GpuParticleUpdateBuffer と同じ並び。DX11-CB-001・002）。
        struct alignas(16) GpuParticleUpdateCB {
            Matrix g_gpViewProjection;
            Matrix g_gpInverseViewProjection;
            Vector3 g_gpCameraPosition;
            float g_gpDeltaTime = 0.0f;
            std::uint32_t g_gpDepthSize[2] = { 0, 0 };
            std::uint32_t g_gpHasDepth = 0;
            std::uint32_t g_gpPad = 0;
        };
        static_assert(sizeof(GpuParticleUpdateCB) == 160 && offsetof(GpuParticleUpdateCB, g_gpCameraPosition) == 128 && offsetof(GpuParticleUpdateCB, g_gpDepthSize) == 144);

        /// @brief 描く定数（b7。GpuParticleVS の GpuParticleDrawBuffer と同じ並び）。
        struct GpuParticleDrawCB final {
            std::uint32_t g_gpParticlesIndex = 0;
            std::uint32_t g_gpSoftPass = 0;   ///< 1 なら柔らかい縁の種類だけを描く 2 回目
            std::uint32_t g_gpDepthIndex = 0; ///< 2 回目に読む 1 サンプルの場面の深度の SRV の枡の番号
            float g_gpMistScale = 1.0f;       ///< 霧の板の半径の倍率（内蔵の GPU は kIntegratedMistScale。W の問 c5-5 の A）
            std::uint32_t g_gpDepthSize[2] = { 0, 0 };
            float g_gpSoftRange = 0.0f;            ///< 柔らかい縁の幅（m）
            std::uint32_t g_gpSoftInFirstPass = 0; ///< 1 なら、柔らかい縁の種類も 1 回目に深度で比べて描く（内蔵の GPU）
            Matrix g_gpInverseViewProjection;      ///< この視点のビュー × 射影の逆
            std::uint32_t g_gpShadowIndex = 0;     ///< 影の列の SRV の枡の番号
            std::uint32_t g_gpHasShadow = 0;       ///< 1 なら影の列を読む
            std::uint32_t g_gpPad[2] = { 0, 0 };
        };
        static_assert(sizeof(GpuParticleDrawCB) == 112 && offsetof(GpuParticleDrawCB, g_gpInverseViewProjection) == 32 && offsetof(GpuParticleDrawCB, g_gpShadowIndex) == 96);

        /// @brief 内蔵の GPU で、霧の板の半径に掛ける倍率（2 m → 1.4 m。Iris Xe で約 −0.24 ms。W の問 c5-5 の A）。
        constexpr float kIntegratedMistScale = 0.7f;

        /// @brief 柔らかい縁の幅（m。面からこの距離で濃さ 1）。
        constexpr float kSoftParticleRange = 0.6f;

        /// @brief 生のバッファを作る（計算シェーダーで書く。中身を渡せば、その中身で始める）。
        [[nodiscard]] std::unique_ptr<GpuBuffer> CreateParticleBuffer(GraphicsDevice& device, std::uint32_t byteSize, const wchar_t* name, std::span<const std::byte> initialData) {
            GpuBufferDesc desc;
            desc.m_kind = GpuBufferKind::Raw;
            desc.m_elementSize = 4;
            desc.m_elementCount = byteSize / 4;
            desc.m_isUnorderedAccess = true;
            desc.m_name = name;
            return GpuBuffer::Create(device, desc, initialData);
        }
    } // namespace

    GpuParticlePass::GpuParticlePass(SceneTargetPass& sceneTargetPass) : m_sceneTargetPass(&sceneTargetPass) {}

    GpuParticlePass::~GpuParticlePass() { Finalize(); }

    bool GpuParticlePass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (m_device != nullptr) {
            return true;
        }
        m_device = &device;
        m_pipelineStates = &renderSystem.GetPipelineStateCache();
        m_updateShader = renderSystem.LoadEngineComputeShader("GpuParticleUpdateCS");
        m_drawShader = renderSystem.GetStandardShader(StandardShader::GpuParticle);
        m_shadowShader = renderSystem.LoadEngineComputeShader("GpuParticleShadowCS");
        if (m_updateShader == nullptr || m_drawShader == nullptr || m_shadowShader == nullptr) {
            Finalize(); // Error は LoadEngineComputeShader が出す
            return false;
        }
        // 影線の版は、RayQuery を使える GPU でだけ読む（使えない GPU では PSO を作れない。読めなければ、レイの影のフレームも雲の影だけを掛ける）
        if (device.IsRayQuerySupported()) {
            m_shadowRtShader = renderSystem.LoadEngineComputeShader("GpuParticleShadowRtCS");
        }
        m_hitReadback.Initialize(device);
        // 粒の列は全部空き（残りの秒 0）、空きの列は 0〜枠の数 − 1、空きの数は枠の数で始める
        const std::vector<std::byte> particleZeros(static_cast<std::size_t>(kGpuParticleStride) * kGpuParticleCapacity);
        std::vector<std::uint32_t> freeList(kGpuParticleCapacity);
        for (std::uint32_t i = 0; i < kGpuParticleCapacity; ++i) {
            freeList[i] = kGpuParticleCapacity - 1 - i; // 番号の小さい枠から使う
        }
        std::vector<std::uint32_t> hitsInitial((kHitsHeaderBytes + 16 * kGpuParticleMaxHits) / 4, 0u);
        hitsInitial[2] = kGpuParticleCapacity; // 空きの数
        m_particles = CreateParticleBuffer(device, kGpuParticleStride * kGpuParticleCapacity, L"GpuParticles.Particles", particleZeros);
        m_freeList = CreateParticleBuffer(device, 4 * kGpuParticleCapacity, L"GpuParticles.FreeList", std::as_bytes(std::span(freeList)));
        m_hits = CreateParticleBuffer(device, static_cast<std::uint32_t>(hitsInitial.size() * 4), L"GpuParticles.Hits", std::as_bytes(std::span(hitsInitial)));
        const std::vector<float> shadowsInitial(kGpuParticleCapacity, 1.0f);
        m_shadows = CreateParticleBuffer(device, 4 * kGpuParticleCapacity, L"GpuParticles.Shadows", std::as_bytes(std::span(shadowsInitial)));
        if (m_particles == nullptr || m_freeList == nullptr || m_hits == nullptr || m_shadows == nullptr) {
            // 粒の無いまま動く（生む側は IsReady を見て生まない）。Error は GpuBuffer が出す
            m_particles.reset();
            m_freeList.reset();
            m_hits.reset();
            m_shadows.reset();
        }
        return true;
    }

    void GpuParticlePass::Finalize() {
        if (m_hitTicket.IsValid()) {
            m_hitReadback.Discard(m_hitTicket);
            m_hitTicket = {};
        }
        m_hitReadback.Finalize();
        m_particles.reset();
        m_freeList.reset();
        m_hits.reset();
        m_shadows.reset();
        m_updateShader.reset();
        m_drawShader.reset();
        m_shadowShader.reset();
        m_shadowRtShader.reset();
        m_hasShadows = false;
        m_pipelineStates = nullptr;
        m_device = nullptr;
    }

    bool GpuParticlePass::IsSoftParticleEnabled(const GraphicsDevice& device) { return !device.IsUnifiedMemoryArchitecture(); }

    void GpuParticlePass::PrepareFrame(const RenderFrame& frame) {
        ++m_frameSerial;
        m_isDeterministicOrderRequested = frame.m_weatherParticles.m_isDeterministicOrder;
        // 柔らかい縁の種類が生まれている間は、多重サンプルの場面の深度の解決の的を、AO が無い GPU（内蔵の GPU など）でも作ってもらう
        // （2 回目の描画が深度を読むため。体積の火と同じ口。一度頼んだら作り続ける）
        if (m_device != nullptr && IsSoftParticleEnabled(*m_device) && m_lastSoftEmitFrame != 0 && m_frameSerial <= m_lastSoftEmitFrame + kSoftIdleFrames &&
            m_sceneTargetPass != nullptr) {
            m_sceneTargetPass->RequireDepthResolveTarget();
        }
    }

    void GpuParticlePass::Draw(RenderContext& context) {
        if (!IsReady()) {
            return;
        }
        ApplyDeterministicOrderChange(context);
        if (m_lastEmitFrame == 0 || m_frameSerial > m_lastEmitFrame + kIdleFrames) {
            PollHits(); // 生まなくなった後に残った札も受ける
            return;
        }
        if (context.m_viewFrame.m_id == RenderViewId::Main && m_lastUpdateFrame != m_frameSerial) {
            m_lastUpdateFrame = m_frameSerial;
            Update(context);
        }
        DrawParticles(context);
    }

    void GpuParticlePass::ReserveDeterministicSlots(RenderContext& context, std::uint32_t count) {
        ApplyDeterministicOrderChange(context);
        if (!m_isDeterministicOrder || count == 0) {
            return;
        }
        // 頭の枠 + 1 を書く（0 は off の印）。次の頭は、生む番号の数だけ進めて枠の数で割った余り
        const std::uint32_t ringBase = m_nextDeterministicSlot + 1;
        m_nextDeterministicSlot = static_cast<std::uint32_t>((static_cast<std::uint64_t>(m_nextDeterministicSlot) + count) % kGpuParticleCapacity);
        static_cast<void>(m_hits->RecordWrite(context.m_device, context.m_commandList, context.m_stateTracker, std::as_bytes(std::span(&ringBase, 1)), kHitsRingBaseOffset));
    }

    void GpuParticlePass::ApplyDeterministicOrderChange(RenderContext& context) {
        if (m_isDeterministicOrder == m_isDeterministicOrderRequested) {
            return;
        }
        m_isDeterministicOrder = m_isDeterministicOrderRequested;
        m_nextDeterministicSlot = 0;
        // 粒を全部空きにし（残りの秒 0）、空きの列と空きの数を Initialize と同じ値に戻す。当たりの数と生めなかった数も 0 にする。頭の枠 + 1 は、on なら 1（枠 0 から。
        // ReserveDeterministicSlots より前の束の濡れの仕組みも、次のフレームから on と分かる）、off なら 0
        const std::vector<std::byte> particleZeros(static_cast<std::size_t>(kGpuParticleStride) * kGpuParticleCapacity);
        std::vector<std::uint32_t> freeList(kGpuParticleCapacity);
        for (std::uint32_t i = 0; i < kGpuParticleCapacity; ++i) {
            freeList[i] = kGpuParticleCapacity - 1 - i; // 番号の小さい枠から使う
        }
        const std::array<std::uint32_t, kHitsHeaderBytes / 4> header = { 0, 0, kGpuParticleCapacity, m_isDeterministicOrder ? 1u : 0u };
        ResourceStateTracker& tracker = context.m_stateTracker;
        static_cast<void>(m_particles->RecordWrite(context.m_device, context.m_commandList, tracker, particleZeros));
        static_cast<void>(m_freeList->RecordWrite(context.m_device, context.m_commandList, tracker, std::as_bytes(std::span(freeList))));
        static_cast<void>(m_hits->RecordWrite(context.m_device, context.m_commandList, tracker, std::as_bytes(std::span(header))));
    }

    void GpuParticlePass::PollHits() {
        if (!m_hitTicket.IsValid()) {
            return;
        }
        std::vector<std::byte> bytes(m_hits->GetByteSize());
        const GpuReadbackStatus status = m_hitReadback.Poll(m_hitTicket, bytes);
        if (status == GpuReadbackStatus::Pending) {
            return;
        }
        if (status == GpuReadbackStatus::Ready) {
            std::uint32_t header[3] = { 0, 0, 0 };
            std::memcpy(header, bytes.data(), sizeof(header));
            if (header[1] > 0 && !m_hasWarnedFull) {
                ENGINE_LOG_WARN(std::format("the GPU particle pool ({} particles) is full; some particles are not emitted.", kGpuParticleCapacity));
                m_hasWarnedFull = true;
            }
            if (const std::shared_ptr<GpuParticleHitFeedback> target = m_pendingHitTarget.lock()) {
                const std::uint32_t count = std::min(header[0], kGpuParticleMaxHits);
                for (std::uint32_t i = 0; i < count; ++i) {
                    Vector4 hit;
                    std::memcpy(&hit, bytes.data() + kHitsHeaderBytes + static_cast<std::size_t>(i) * 16, sizeof(hit));
                    target->m_hits.push_back(hit);
                }
                target->m_emitFailureCount += header[1];
                target->m_totalHitCount += count;
                target->m_liveCount = kGpuParticleCapacity - std::min(header[2], kGpuParticleCapacity);
            }
        }
        m_hitTicket = {};
        m_pendingHitTarget.reset();
    }

    void GpuParticlePass::Update(RenderContext& context) {
        PollHits();
        ID3D12PipelineState* const pipelineState = m_pipelineStates->FindOrCreateCompute(*m_updateShader);
        if (pipelineState == nullptr) {
            return; // Error は PipelineStateCache が出す
        }
        // 深度（場面の的に描くフレームで、深度を 1 サンプルで読めるときだけ。読めなければ当てずに進める）
        GpuParticleUpdateCB constants;
        constants.g_gpDeltaTime = std::clamp(Time::GetDeltaTime(), 0.0f, kGpuParticleMaxDeltaTime);
        // カメラの位置は、深度が読めないフレームも書く（雨と雪を、カメラから離れたら消すのに使う。天気の見た目の w2）
        constants.g_gpCameraPosition = context.GetView().m_position;
        RenderTarget* const sceneTarget = m_sceneTargetPass->FindActiveTarget(context);
        RenderTarget* depthSource = nullptr;
        if (sceneTarget != nullptr && m_sceneTargetPass->CanResolveDepth(context, *sceneTarget)) {
            const RenderView& view = context.GetView();
            bool isInvertible = false;
            const Matrix viewProjection = view.m_view * view.m_projection;
            const Matrix inverse = viewProjection.Inverse(&isInvertible);
            if (isInvertible) {
                depthSource = &m_sceneTargetPass->ResolveDepth(context, *sceneTarget);
                constants.g_gpViewProjection = viewProjection;
                constants.g_gpInverseViewProjection = inverse;
                constants.g_gpCameraPosition = view.m_position;
                constants.g_gpDepthSize[0] = sceneTarget->GetDesc().m_width;
                constants.g_gpDepthSize[1] = sceneTarget->GetDesc().m_height;
                constants.g_gpHasDepth = 1;
            }
        }
        ResourceStateTracker& tracker = context.m_stateTracker;
        {
            const GpuMarkerScope marker(context.m_device, context.m_commandList, L"GpuParticleUpdate");
            if (context.BindComputePipeline(pipelineState) && context.SetComputeConstants(std::as_bytes(std::span<const GpuParticleUpdateCB>(&constants, 1)))) {
                std::array<std::uint32_t, kSlotCount> indices{};
                indices[kSlotParticles] = m_particles->GetUavIndex();
                indices[kSlotFreeList] = m_freeList->GetUavIndex();
                indices[kSlotHits] = m_hits->GetUavIndex();
                if (depthSource != nullptr) {
                    tracker.Transition(depthSource->GetDepth(), D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                    indices[kSlotDepth] = depthSource->GetDepthSrvIndex();
                }
                for (GpuBuffer* buffer : { m_particles.get(), m_freeList.get(), m_hits.get() }) {
                    tracker.Transition(buffer->GetTrackedResource(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                }
                tracker.Flush(context.m_commandList);
                context.SetComputeIndices(indices);
                context.DispatchCompute((kGpuParticleCapacity + kGpuParticleGroupSize - 1) / kGpuParticleGroupSize, 1, 1);
                ++m_updateCount;
                // 当たりの読み戻し（間隔ごと。待っている札が無いときだけ）。写した後に、頭（当たりの数と生めなかった数）を 0 に戻す
                if (!m_hitTicket.IsValid() && (m_updateCount % kHitReadbackInterval) == 0) {
                    tracker.UnorderedAccessBarrier(m_hits->GetTrackedResource());
                    tracker.Flush(context.m_commandList);
                    m_hitTicket = m_hitReadback.RecordCopy(context.m_commandList, tracker, *m_hits);
                    if (m_hitTicket.IsValid()) {
                        m_pendingHitTarget = m_hitTarget;
                        const std::array<std::uint32_t, 2> zeros = { 0, 0 };
                        static_cast<void>(m_hits->RecordWrite(context.m_device, context.m_commandList, tracker, std::as_bytes(std::span(zeros))));
                    }
                }
            }
            // 区切りの終わりにバッファを COMMON へ戻す（GpuBuffer の決まり。描く VS は COMMON のまま読む）
            for (GpuBuffer* buffer : { m_particles.get(), m_freeList.get(), m_hits.get() }) {
                tracker.Transition(buffer->GetTrackedResource(), D3D12_RESOURCE_STATE_COMMON);
            }
            tracker.Flush(context.m_commandList);
        }
        UpdateShadows(context);
        // 深度を解決したときは、描く先が深度の的に替わったので、場面の的を置き直す（深度を DEPTH_WRITE へ戻す）
        if (depthSource != nullptr) {
            context.BindTarget(*sceneTarget);
        }
    }

    void GpuParticlePass::UpdateShadows(RenderContext& context) {
        m_hasShadows = false;
        // 影線の版は、影の方式が RayTraced のフレームで、TLAS と幾何の表があるときだけ（無ければ影の絵の版。そのフレームの段は 0 個なので、雲の影だけを掛ける）
        const bool isRayTraced = context.m_frame.m_isRayTracedShadowActive && m_shadowRtShader != nullptr && context.m_sceneAccelerationStructureSrvIndex &&
            context.m_raytracingGeometryTableSrvIndex;
        ID3D12PipelineState* const pipelineState = m_pipelineStates->FindOrCreateCompute(isRayTraced ? *m_shadowRtShader : *m_shadowShader);
        if (pipelineState == nullptr) {
            return; // Error は PipelineStateCache が出す
        }
        std::array<std::uint32_t, kShadowSlotCount> indices{};
        indices[kShadowSlotParticles] = m_particles->GetUavIndex();
        indices[kShadowSlotOutput] = m_shadows->GetUavIndex();
        // 影の絵は ShadowPass が PS と PS の外で読む状態にしてある（ShadowPass が無いか段が 0 個のフレームは、CS が読まない）
        indices[kShadowSlotShadowMap] = context.m_shadowMapSrvIndex.value_or(0u);
        if (isRayTraced) {
            indices[kShadowSlotTlas] = *context.m_sceneAccelerationStructureSrvIndex;
            indices[kShadowSlotGeometry] = *context.m_raytracingGeometryTableSrvIndex;
        }
        ResourceStateTracker& tracker = context.m_stateTracker;
        const GpuMarkerScope marker(context.m_device, context.m_commandList, L"GpuParticleShadow");
        if (!context.BindComputePipeline(pipelineState)) {
            return;
        }
        for (GpuBuffer* buffer : { m_particles.get(), m_shadows.get() }) {
            tracker.Transition(buffer->GetTrackedResource(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        tracker.Flush(context.m_commandList);
        context.SetComputeIndices(indices);
        context.DispatchCompute((kGpuParticleCapacity + kGpuParticleGroupSize - 1) / kGpuParticleGroupSize, 1, 1);
        // 区切りの終わりにバッファを COMMON へ戻す（GpuBuffer の決まり。描く VS は COMMON のまま読む）
        for (GpuBuffer* buffer : { m_particles.get(), m_shadows.get() }) {
            tracker.Transition(buffer->GetTrackedResource(), D3D12_RESOURCE_STATE_COMMON);
        }
        tracker.Flush(context.m_commandList);
        m_hasShadows = true;
    }

    void GpuParticlePass::DrawParticles(RenderContext& context) {
        // 1 回目: 柔らかい縁でない種類を、深度で比べて描く
        DrawParticlePass(context, false, nullptr);
        // 2 回目: 柔らかい縁の種類（霧・密なしぶき・泡の輪）を、色だけを置き、場面の深度を読んで描く。最後に柔らかい縁の種類を生んでから
        // kSoftIdleFrames の間だけ（天気と火の粉だけのフレームは、描く数を増やさない）
        if (!IsSoftParticleEnabled(context.m_device) || m_lastSoftEmitFrame == 0 || m_frameSerial > m_lastSoftEmitFrame + kSoftIdleFrames) {
            return;
        }
        RenderTarget* const sceneTarget = m_sceneTargetPass->FindActiveTarget(context);
        if (sceneTarget == nullptr || !m_sceneTargetPass->CanResolveDepth(context, *sceneTarget)) {
            return;
        }
        RenderTarget& depthSource = m_sceneTargetPass->ResolveDepth(context, *sceneTarget);
        context.m_stateTracker.Transition(depthSource.GetDepth(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.BindTargetColorOnly(*sceneTarget);
        DrawParticlePass(context, true, &depthSource);
        // 場面の的を深度ごと置き直す（深度は DEPTH_WRITE に戻る。後のパスが深度を比べる）
        context.BindTarget(*sceneTarget);
    }

    void GpuParticlePass::DrawParticlePass(RenderContext& context, bool isSoftPass, const RenderTarget* depthSource) {
        PipelineStateKey key{};
        key.m_shader = m_drawShader.get();
        key.m_shaderVersion = m_drawShader->GetVersion();
        key.m_rasterizer = RasterizerStateType::CullNone;
        key.m_depthStencil = isSoftPass ? DepthStencilStateType::Disabled : DepthStencilStateType::ReadOnly;
        key.m_blend = BlendStateType::AlphaBlend;
        key.m_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        key.m_renderTargetFormat = context.GetTargetColorFormat();
        key.m_depthFormat = isSoftPass ? DXGI_FORMAT_UNKNOWN : context.GetTargetDepthFormat();
        key.m_sampleCount = context.GetTargetSampleCount();
        ID3D12PipelineState* const pipelineState = m_pipelineStates->FindOrCreate(key);
        if (pipelineState == nullptr) {
            return; // Error は PipelineStateCache が出す
        }
        GpuParticleDrawCB constants;
        constants.g_gpParticlesIndex = m_particles->GetSrvIndex();
        constants.g_gpMistScale = context.m_device.IsUnifiedMemoryArchitecture() ? kIntegratedMistScale : 1.0f;
        constants.g_gpSoftInFirstPass = IsSoftParticleEnabled(context.m_device) ? 0u : 1u;
        if (m_hasShadows) {
            constants.g_gpShadowIndex = m_shadows->GetSrvIndex();
            constants.g_gpHasShadow = 1;
        }
        if (isSoftPass && depthSource != nullptr) {
            const RenderView& view = context.GetView();
            bool isInvertible = false;
            const Matrix inverse = (view.m_view * view.m_projection).Inverse(&isInvertible);
            if (!isInvertible) {
                return; // 逆にできない視点（カメラの無い場面など）は、柔らかい縁の種類を描かない
            }
            constants.g_gpSoftPass = 1;
            constants.g_gpDepthIndex = depthSource->GetDepthSrvIndex();
            constants.g_gpDepthSize[0] = depthSource->GetDesc().m_width;
            constants.g_gpDepthSize[1] = depthSource->GetDesc().m_height;
            constants.g_gpSoftRange = kSoftParticleRange;
            constants.g_gpInverseViewProjection = inverse;
        }
        const std::optional<UploadAllocation> allocation = context.m_device.GetUploadRing().TryAllocate(sizeof(GpuParticleDrawCB), UploadRing::kDefaultAlignment);
        if (!allocation) {
            return; // Error は UploadRing が出す
        }
        std::memcpy(allocation->m_cpu, &constants, sizeof(constants));
        const GpuMarkerScope marker(context.m_device, context.m_commandList, isSoftPass ? L"GpuParticleDrawSoft" : L"GpuParticleDraw");
        ID3D12GraphicsCommandList* const commandList = context.m_commandList;
        commandList->SetPipelineState(pipelineState);
        commandList->SetGraphicsRootConstantBufferView(kRootParameterSkyCB, allocation->m_gpu);
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        commandList->DrawInstanced(4, kGpuParticleCapacity, 0, 0);
    }
} // namespace Engine
