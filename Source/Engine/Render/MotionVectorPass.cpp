#include "Engine/Render/MotionVectorPass.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <utility>

#include "Engine/Graphics/GpuMarkerScope.h"
#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/PipelineStateCache.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Graphics/UploadRing.h"
#include "Engine/Render/AntiAliasingMode.h"
#include "Engine/Render/FrustumCulling.h"
#include "Engine/Render/OutlinePass.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Render/SceneTargetPass.h"
#include "Engine/Render/VegetationPass.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"

namespace Engine {
    namespace {
        /// 途中の的の一覧の行の名前（Debug の窓に出す。的の資源の名前と同じ）
        constexpr const char* kDebugTargetName = "MotionVectors";
        /// 全画面の三角形の頂点の数（FullScreenVS が SV_VertexID から作る）
        constexpr std::uint32_t kFullScreenVertexCount = 3;

        /// @brief 前の骨の行の場所（uint 1 つ）の後ろに、骨の行を並べる位置（リングの切り出しの頭からのバイト。行は float4 の並びなので 16 の境界）。
        constexpr std::uint64_t kPreviousSkinRowsHeaderBytes = 16;

        /// @brief 2 段目で描き直す剛体か（前の動きがあり、前の world が今の world と違う、スキンでない物）。
        /// @param previous 要求の前のフレームの動き（RenderQueue::FindPreviousMotion。nullptr は無し）
        [[nodiscard]] bool IsMovingRigidItem(const RenderItem& item, const RenderQueue::PreviousMotion* previous) {
            return previous != nullptr && item.m_skinRows.empty() && previous->m_world != item.m_world;
        }

        /// @brief 2 段目で描き直すスキンの物か（world が動いたか、前の骨の行が今の行と違う物。前の行が無い物は、world が動いたときだけ）。
        /// @param previous 要求の前のフレームの動き（RenderQueue::FindPreviousMotion。nullptr は無し）
        [[nodiscard]] bool IsMovingSkinnedItem(const RenderItem& item, const RenderQueue::PreviousMotion* previous) {
            if (item.m_skinRows.empty() || previous == nullptr) {
                return false;
            }
            if (previous->m_world != item.m_world) {
                return true;
            }
            const std::span<const Vector4> rows = previous->m_skinRows;
            return rows.size() == item.m_skinRows.size() && std::memcmp(rows.data(), item.m_skinRows.data(), rows.size_bytes()) != 0;
        }
    } // namespace

    MotionVectorPass::~MotionVectorPass() { Finalize(); }

    bool MotionVectorPass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (m_pipelineStates != nullptr) {
            return true;
        }
        m_cameraShader = renderSystem.GetStandardShader(StandardShader::MotionVectorCamera);
        m_objectShader = renderSystem.GetStandardShader(StandardShader::MotionVectorObject);
        m_outlineShader = renderSystem.GetStandardShader(StandardShader::MotionVectorOutline);
        if (m_cameraShader == nullptr || m_objectShader == nullptr || m_outlineShader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard MotionVector shaders are not loaded.");
            Finalize();
            return false;
        }
        m_device = &device;
        m_renderSystem = &renderSystem;
        m_pipelineStates = &renderSystem.GetPipelineStateCache();
#if ENGINE_DEBUG_TOOLS
        // 途中の的の窓に、メインの視点の速度の的を出す（向きを色で見る。値は UV の差でとても小さいので、表示の露出に 20 を掛ける）。この行を選ぶと、速度の的を描き始める
        DebugTargetEntry entry{ kDebugTargetName, DebugTargetViewMode::MotionVector, [this] {
                                   RenderTarget& target = m_velocityTargets[static_cast<std::size_t>(RenderViewId::Main)];
                                   return target.IsCreated() ? DebugTargetSource{ &target.GetColor(), target.GetColorSrvIndex(), target.GetDesc().m_width, target.GetDesc().m_height }
                                                             : DebugTargetSource{};
                               } };
        entry.m_exposureScale = 20.0f;
        renderSystem.RegisterDebugTarget(std::move(entry));
#endif
        return true;
    }

    void MotionVectorPass::Finalize() {
        for (RenderTarget& target : m_velocityTargets) {
            target.Destroy();
        }
        m_outlineShader.reset();
        m_objectShader.reset();
        m_cameraShader.reset();
        m_pipelineStates = nullptr;
        m_renderSystem = nullptr;
        m_device = nullptr;
        m_debugTargetIndex = -1;
        m_isRequested.fill(false);
    }

    bool MotionVectorPass::IsDebugVelocityRequested() const {
#if ENGINE_DEBUG_TOOLS
        if (m_debugTargetIndex < 0) {
            return false;
        }
        return m_renderSystem->GetDebugTargetViewRequest(DebugTargetViewChannel::Panel).m_index == m_debugTargetIndex ||
            m_renderSystem->GetDebugTargetViewRequest(DebugTargetViewChannel::GameView).m_index == m_debugTargetIndex;
#else
        return false;
#endif
    }

    bool MotionVectorPass::EnsureVelocityTarget(RenderViewId view, int width, int height) {
        if (width <= 0 || height <= 0) {
            return false;
        }
        // 速度の的は、要るフレームが来てから作る（作れなければ、このフレームは描かない。Error は RenderTarget が出す）
        RenderTarget& target = m_velocityTargets[static_cast<std::size_t>(view)];
        if (!target.IsCreated()) {
            RenderTargetDesc desc{};
            desc.m_width = static_cast<std::uint32_t>(width);
            desc.m_height = static_cast<std::uint32_t>(height);
            desc.m_colorFormat = RenderTargetColorFormat::Rg16Float;
            desc.m_depthFormat = RenderTargetDepthFormat::None;
            return target.Create(*m_device, desc, view == RenderViewId::Main ? L"MotionVectors" : L"MotionVectorsEditor");
        }
        return target.Resize(*m_device, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
    }

    void MotionVectorPass::PrepareFrame(const RenderFrame& frame) {
        m_isRequested.fill(false);
        if (m_renderSystem == nullptr || m_sceneTargetPass == nullptr) {
            return;
        }
#if ENGINE_DEBUG_TOOLS
        // 行の番号は、全部のパスが Initialize で登録し終えてから引く（一覧は Finalize まで足すだけなので、引けた番号は変わらない）
        if (m_debugTargetIndex < 0) {
            const std::span<const DebugTargetEntry> targets = m_renderSystem->GetDebugTargets();
            for (std::size_t index = 0; index < targets.size(); ++index) {
                if (targets[index].m_name == kDebugTargetName) {
                    m_debugTargetIndex = static_cast<int>(index);
                    break;
                }
            }
        }
#endif
        // メインの視点: 縁の取り方が Taa か、Debug の窓が速度の的を選んでいる時
        const std::size_t mainIndex = static_cast<std::size_t>(RenderViewId::Main);
        if (frame.m_mainView.m_postEffects.m_antiAliasingMode == AntiAliasingMode::Taa || IsDebugVelocityRequested()) {
            m_isRequested[mainIndex] = EnsureVelocityTarget(RenderViewId::Main, m_renderSystem->GetRenderWidth(RenderViewId::Main), m_renderSystem->GetRenderHeight(RenderViewId::Main));
        }
#if ENGINE_DEBUG_TOOLS
        // 編集用の視点（Scene の窓）: 縁の取り方が Taa の時だけ（途中の的の窓はメインの視点の的を出す）
        if (frame.m_editorView.has_value() && frame.m_editorView->m_postEffects.m_antiAliasingMode == AntiAliasingMode::Taa) {
            m_isRequested[static_cast<std::size_t>(RenderViewId::Editor)] =
                EnsureVelocityTarget(RenderViewId::Editor, m_renderSystem->GetRenderWidth(RenderViewId::Editor), m_renderSystem->GetRenderHeight(RenderViewId::Editor));
        }
#endif
        if (!m_isRequested[mainIndex] && !m_isRequested[static_cast<std::size_t>(RenderViewId::Editor)]) {
            return;
        }
        m_sceneTargetPass->RequireDepthResolveTarget();
        m_renderSystem->RequestPreviousWorldTable(); // 前の world の列は、次の Draw で RenderSystem が物の表と一緒に書く
    }

    void MotionVectorPass::OnResize(RenderViewId view, int width, int height) {
        RenderTarget& target = m_velocityTargets[static_cast<std::size_t>(view)];
        if (!target.IsCreated() || width <= 0 || height <= 0 || m_device == nullptr) {
            return;
        }
        static_cast<void>(target.Resize(*m_device, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height))); // 失敗は Error。次の PrepareFrame が作り直す
    }

    void MotionVectorPass::Draw(RenderContext& context) {
        ENGINE_ASSERT(m_pipelineStates != nullptr, "MotionVectorPass is not initialized.");
        const std::size_t viewIndex = static_cast<std::size_t>(context.m_viewFrame.m_id);
        RenderTarget& velocityTarget = m_velocityTargets[viewIndex];
        if (!m_isRequested[viewIndex] || !velocityTarget.IsCreated()) {
            return;
        }
        if (static_cast<int>(velocityTarget.GetDesc().m_width) != context.m_renderWidth || static_cast<int>(velocityTarget.GetDesc().m_height) != context.m_renderHeight) {
            return; // 大きさが変わった途中のフレーム（次の PrepareFrame が合わせる）
        }
        RenderTarget* const sceneTarget = m_sceneTargetPass->FindActiveTarget(context);
        if (sceneTarget == nullptr || !m_sceneTargetPass->CanResolveDepth(context, *sceneTarget)) {
            return;
        }
        // 定数はリングに書かない（前のフレームの値は FrameCB、前の world は RenderSystem が書いた列から読む。FW12-GPU-004）
        const GpuMarkerScope marker(context.m_device, context.m_commandList, L"MotionVectors");
        ID3D12GraphicsCommandList* const commandList = context.m_commandList;
        // 1. 場面の 1 サンプルの深度（多重サンプルなら解決した物。解決は描く先を深度の的に変える）を PS で読む状態へ。速度の的を描く先に置いて 0 で消す
        RenderTarget& depthSource = m_sceneTargetPass->ResolveDepth(context, *sceneTarget);
        context.m_stateTracker.Transition(depthSource.GetDepth(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.BindTarget(velocityTarget);
        velocityTarget.Clear(commandList);
        commandList->SetGraphicsRoot32BitConstant(kRootParameterTextureIndices, depthSource.GetDepthSrvIndex(), kPostEffectSourceTextureSlot);

        // 2. カメラの動きだけの速度（全画面の三角形）
        PipelineStateKey key{};
        key.m_shader = m_cameraShader.get();
        key.m_shaderVersion = m_cameraShader->GetVersion();
        key.m_rasterizer = RasterizerStateType::CullNone;
        key.m_depthStencil = DepthStencilStateType::Disabled;
        key.m_blend = BlendStateType::Opaque;
        key.m_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        key.m_renderTargetFormat = context.GetTargetColorFormat();
        key.m_depthFormat = DXGI_FORMAT_UNKNOWN;
        key.m_sampleCount = 1;
        if (ID3D12PipelineState* const cameraPipelineState = m_pipelineStates->FindOrCreate(key); cameraPipelineState != nullptr) {
            commandList->SetPipelineState(cameraPipelineState);
            commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            commandList->DrawInstanced(kFullScreenVertexCount, 1, 0, 0);
            // 3. 動いた剛体の速度を上に書く（前の world の列を書けたフレームだけ）
            if (m_renderSystem->IsPreviousWorldTableWritten()) {
                DrawMovingObjects(context);
                // 3b. その物の輪郭線の殻の速度（殻は本体の外へはみ出すので、本体の速度だけでは、はみ出した所に背景の速度が残り、TAA の履歴が尾を引く）
                DrawMovingOutlines(context);
            }
            // 4. 風で揺れる草木の速度を上に書く（物の表と同じ番号で、草木の行列を読む。TAA の t2-6）
            if (m_vegetationPass != nullptr) {
                m_vegetationPass->DrawVelocity(context);
            }
        }

        // 5. 速度の的を読む状態へ（途中の的の窓と t2 の TAA が読む）。場面の的を描く先に戻す（深度は DEPTH_WRITE へ。後の SkyPass がそのまま描く）
        context.m_stateTracker.Transition(velocityTarget.GetColor(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.BindTarget(*sceneTarget);
    }

    void MotionVectorPass::DrawMovingObjects(RenderContext& context) {
        ID3D12GraphicsCommandList* const commandList = context.m_commandList;
        UploadRing& ring = context.m_device.GetUploadRing();
        // スキンの要求の b4 とスロット 3・6 の覚えを消す（前のパスが別の物を置いているかもしれない）
        m_skinBindings.NewPass();
        m_writtenPreviousSkinRows = nullptr;
        m_writtenPreviousSkinRowCount = 0;
        PipelineStateKey key{};
        key.m_shader = m_objectShader.get();
        key.m_shaderVersion = m_objectShader->GetVersion();
        key.m_rasterizer = RasterizerStateType::CullBack;
        key.m_depthStencil = DepthStencilStateType::Disabled;
        key.m_blend = BlendStateType::Opaque;
        key.m_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        key.m_renderTargetFormat = context.GetTargetColorFormat();
        key.m_depthFormat = DXGI_FORMAT_UNKNOWN;
        key.m_sampleCount = 1;
        // 剛体の鍵とスキンの版の鍵（作れない鍵は nullptr。Error は PipelineStateCache が鍵ごとに 1 回出す。その種類の物だけ描かない）
        ID3D12PipelineState* const rigidPipelineState = m_pipelineStates->FindOrCreate(key);
        key.m_isSkinned = true;
        ID3D12PipelineState* const skinnedPipelineState = m_objectShader->HasSkinnedVariant() ? m_pipelineStates->FindOrCreate(key) : nullptr;
        ID3D12PipelineState* boundPipelineState = nullptr;
        const std::span<const std::uint8_t> visible = context.m_viewFrame.m_visibleObjects;
        const Mesh* boundMesh = nullptr;
        bool isMeshBoundSkinned = false; // boundMesh を、スロット 2 の重みと一緒に置いたか
        const RenderQueue& queue = context.m_frame.m_queue;
        for (const RenderItem& item : queue.GetOpaqueItems()) {
            const bool isSkinned = !item.m_skinRows.empty();
            const RenderQueue::PreviousMotion* const previous = queue.FindPreviousMotion(item);
            if (!(isSkinned ? IsMovingSkinnedItem(item, previous) : IsMovingRigidItem(item, previous)) || !IsObjectVisible(visible, item.m_objectIndex)) {
                continue;
            }
            ID3D12PipelineState* const pipelineState = isSkinned ? skinnedPipelineState : rigidPipelineState;
            const SubMesh& subMesh = item.m_mesh->GetSubMeshes()[item.m_subMeshIndex];
            if (pipelineState == nullptr || subMesh.m_indexCount == 0) {
                continue;
            }
            if (!context.BindObject(item.m_objectIndex)) {
                return; // 物の表が無いフレーム（ふつうは IsPreviousWorldTableWritten が false で、ここに来ない）
            }
            if (pipelineState != boundPipelineState) {
                commandList->SetPipelineState(pipelineState);
                boundPipelineState = pipelineState;
            }
            if (item.m_mesh != boundMesh || isSkinned != isMeshBoundSkinned) {
                item.m_mesh->Bind(commandList);
                if (isSkinned) {
                    SkinnedDrawBindings::BindSkinWeights(commandList, *item.m_mesh);
                }
                boundMesh = item.m_mesh;
                isMeshBoundSkinned = isSkinned;
            }
            if (isSkinned && (!m_skinBindings.BindItem(ring, commandList, item) || !BindPreviousSkinRows(context, item, previous->m_skinRows))) {
                return; // リングが溢れた（Error は UploadRing が出す）。この要求から後を描かない
            }
            commandList->DrawIndexedInstanced(subMesh.m_indexCount, 1, subMesh.m_startIndex, 0, 0);
        }
    }

    void MotionVectorPass::DrawMovingOutlines(RenderContext& context) {
        const RenderQueue& queue = context.m_frame.m_queue;
        const std::span<const RenderItem> items = queue.GetOpaqueItems();
        if (std::ranges::none_of(items, [](const RenderItem& item) { return item.m_material->ShouldDrawOutline(); })) {
            return; // 輪郭線を描く物が無ければ、リングも使わない
        }
        ID3D12GraphicsCommandList* const commandList = context.m_commandList;
        UploadRing& ring = context.m_device.GetUploadRing();
        const std::uint64_t scaleOneGpu = OutlinePass::WriteOutlineScaleOne(ring);
        if (scaleOneGpu == 0) {
            return; // リングが溢れた（Error は UploadRing が出す）
        }
        // 表を消して殻の裏の面だけを描く（OutlinePass と同じ。本体の手前の殻の面は消え、シルエットの外にはみ出した裏の面と、本体の奥の裏の面が残る。奥の面は PS が深度で捨てる）
        PipelineStateKey key{};
        key.m_shader = m_outlineShader.get();
        key.m_shaderVersion = m_outlineShader->GetVersion();
        key.m_rasterizer = RasterizerStateType::CullFront;
        key.m_depthStencil = DepthStencilStateType::Disabled;
        key.m_blend = BlendStateType::Opaque;
        key.m_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        key.m_renderTargetFormat = context.GetTargetColorFormat();
        key.m_depthFormat = DXGI_FORMAT_UNKNOWN;
        key.m_sampleCount = 1;
        ID3D12PipelineState* const rigidPipelineState = m_pipelineStates->FindOrCreate(key);
        key.m_isSkinned = true;
        ID3D12PipelineState* const skinnedPipelineState = m_outlineShader->HasSkinnedVariant() ? m_pipelineStates->FindOrCreate(key) : nullptr;
        ID3D12PipelineState* boundPipelineState = nullptr;
        const std::span<const std::uint8_t> visible = context.m_viewFrame.m_visibleObjects;
        const Mesh* boundMesh = nullptr;
        bool isMeshBoundSkinned = false;
        const Material* boundMaterial = nullptr;
        for (const RenderItem& item : items) {
            // LOD の段の替わり目の帯の中は、割合の大きい方の段だけ（OutlinePass と同じ）
            if (!item.m_material->ShouldDrawOutline() || item.m_isLodFadeSecondary || item.m_isLodFadeUnpaired) {
                continue;
            }
            const bool isSkinned = !item.m_skinRows.empty();
            const RenderQueue::PreviousMotion* const previous = queue.FindPreviousMotion(item);
            if (!(isSkinned ? IsMovingSkinnedItem(item, previous) : IsMovingRigidItem(item, previous)) || !IsObjectVisible(visible, item.m_objectIndex)) {
                continue;
            }
            ID3D12PipelineState* const pipelineState = isSkinned ? skinnedPipelineState : rigidPipelineState;
            const SubMesh& subMesh = item.m_mesh->GetSubMeshes()[item.m_subMeshIndex];
            if (pipelineState == nullptr || subMesh.m_indexCount == 0) {
                continue;
            }
            if (!context.BindObject(item.m_objectIndex)) {
                return;
            }
            if (pipelineState != boundPipelineState) {
                commandList->SetPipelineState(pipelineState);
                boundPipelineState = pipelineState;
            }
            if (item.m_material != boundMaterial) {
                if (!m_outlineConstants.WriteAndBind(ring, commandList, kRootParameterOutlineCB, OutlinePass::MakeOutlineConstants(*item.m_material, context.m_renderHeight))) {
                    return; // リングが溢れた（Error は UploadRing が出す）
                }
                boundMaterial = item.m_material;
            }
            // 入力レイアウトが読むスロット 0・1・4（とスキンの物の 2）を、(Mesh, スキンか) が変わるたびに一緒に置く（OutlinePass と同じ）
            if (item.m_mesh != boundMesh || isSkinned != isMeshBoundSkinned) {
                item.m_mesh->Bind(commandList);
                item.m_mesh->BindOutlineScales(commandList, scaleOneGpu);
                item.m_mesh->BindOutlineNormals(commandList);
                if (isSkinned) {
                    SkinnedDrawBindings::BindSkinWeights(commandList, *item.m_mesh);
                }
                boundMesh = item.m_mesh;
                isMeshBoundSkinned = isSkinned;
            }
            if (isSkinned && (!m_skinBindings.BindItem(ring, commandList, item) || !BindPreviousSkinRows(context, item, previous->m_skinRows))) {
                return; // リングが溢れた（Error は UploadRing が出す）
            }
            commandList->DrawIndexedInstanced(subMesh.m_indexCount, 1, subMesh.m_startIndex, 0, 0);
        }
    }

    bool MotionVectorPass::BindPreviousSkinRows(RenderContext& context, const RenderItem& item, std::span<const Vector4> previousSkinRows) {
        // 前の行が無いか数が違う要求は、今の行を前の行にする（骨の動きを速度に入れない。world の動きだけ）
        const std::span<const Vector4> rows = previousSkinRows.size() == item.m_skinRows.size() ? previousSkinRows : item.m_skinRows;
        if (rows.data() == m_writtenPreviousSkinRows && rows.size() == m_writtenPreviousSkinRowCount) {
            return true; // 同じ物のサブメッシュが続く間は、置いたスロット 6 のまま
        }
        const std::optional<UploadAllocation> allocation = context.m_device.GetUploadRing().TryAllocate(kPreviousSkinRowsHeaderBytes + rows.size_bytes());
        if (!allocation.has_value()) {
            return false;
        }
        // 頭に行の場所（uint 1 つ。全部の頂点がストライド 0 で読む）、その後ろに行を写す（シェーダーは、リング全体の生の SRV からこの場所で読む）
        auto* const bytes = static_cast<std::uint8_t*>(allocation->m_cpu);
        const std::uint32_t rowsOffset = context.m_device.GetUploadRingByteOffset(allocation->m_gpu + kPreviousSkinRowsHeaderBytes);
        std::memcpy(bytes, &rowsOffset, sizeof(rowsOffset));
        std::memcpy(bytes + kPreviousSkinRowsHeaderBytes, rows.data(), rows.size_bytes());
        const D3D12_VERTEX_BUFFER_VIEW view{ allocation->m_gpu, static_cast<UINT>(sizeof(rowsOffset)), 0 };
        context.m_commandList->IASetVertexBuffers(Mesh::kPreviousSkinRowsSlot, 1, &view);
        m_writtenPreviousSkinRows = rows.data();
        m_writtenPreviousSkinRowCount = rows.size();
        return true;
    }
} // namespace Engine
