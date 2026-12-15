#include "Engine/Render/TaaPass.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

#include "Engine/Graphics/GpuMarkerScope.h"
#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/PipelineStateCache.h"
#include "Engine/Graphics/Shader.h"
#include "Engine/Render/AntiAliasingMode.h"
#include "Engine/Render/MotionVectorPass.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Render/SceneTargetPass.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Platform/Time.h"

namespace Engine {
    namespace {
        /// 途中の的の一覧の行の名前（Debug の窓に出す。メインの視点の、今のフレームに書いた履歴）
        constexpr const char* kDebugTargetName = "TaaHistory";
        /// 全画面の三角形の頂点の数（FullScreenVS が SV_VertexID から作る）
        constexpr std::uint32_t kFullScreenVertexCount = 3;
    } // namespace

    TaaPass::~TaaPass() { Finalize(); }

    bool TaaPass::Initialize(GraphicsDevice& device, RenderSystem& renderSystem) {
        if (m_pipelineStates != nullptr) {
            return true;
        }
        m_resolveShader = renderSystem.GetStandardShader(StandardShader::TaaResolve);
        if (m_resolveShader == nullptr) {
            ENGINE_LOG_ERROR("failed: the standard TaaResolve shader is not loaded.");
            Finalize();
            return false;
        }
        m_device = &device;
        m_renderSystem = &renderSystem;
        m_pipelineStates = &renderSystem.GetPipelineStateCache();
#if ENGINE_DEBUG_TOOLS
        // 途中の的の窓に、メインの視点の今の履歴を出す（場面の的へ写し戻す前の、混ぜた色）
        renderSystem.RegisterDebugTarget(DebugTargetEntry{ kDebugTargetName, DebugTargetViewMode::LinearColor, [this] {
                                                              ViewHistory& history = m_views[static_cast<std::size_t>(RenderViewId::Main)];
                                                              RenderTarget& target = history.m_targets[history.m_writeIndex ^ 1u]; // Draw の終わりで入れ替えた後なので、前に書いた方
                                                              return target.IsCreated() ? DebugTargetSource{ &target.GetColor(), target.GetColorSrvIndex(), target.GetDesc().m_width, target.GetDesc().m_height }
                                                                                        : DebugTargetSource{};
                                                          } });
#endif
        return true;
    }

    void TaaPass::Finalize() {
        for (std::size_t view = 0; view < m_views.size(); ++view) {
            ReleaseTargets(static_cast<RenderViewId>(view));
        }
        m_resolveShader.reset();
        m_pipelineStates = nullptr;
        m_renderSystem = nullptr;
        m_device = nullptr;
        m_debugTargetIndex = -1;
    }

    bool TaaPass::EnsureTargets(RenderViewId view, int width, int height) {
        if (width <= 0 || height <= 0) {
            return false;
        }
        ViewHistory& history = m_views[static_cast<std::size_t>(view)];
        for (std::size_t index = 0; index < history.m_targets.size(); ++index) {
            RenderTarget& target = history.m_targets[index];
            if (!target.IsCreated()) {
                RenderTargetDesc desc{};
                desc.m_width = static_cast<std::uint32_t>(width);
                desc.m_height = static_cast<std::uint32_t>(height);
                desc.m_colorFormat = RenderTargetColorFormat::Rgba16Float;
                desc.m_depthFormat = RenderTargetDepthFormat::None;
                const wchar_t* const name = view == RenderViewId::Main ? (index == 0 ? L"TaaHistory0" : L"TaaHistory1") : (index == 0 ? L"TaaHistoryEditor0" : L"TaaHistoryEditor1");
                if (!target.Create(*m_device, desc, name)) {
                    return false; // Error は RenderTarget が出す
                }
                history.m_history.m_isValid = false;
            }
            else if (target.GetDesc().m_width != static_cast<std::uint32_t>(width) || target.GetDesc().m_height != static_cast<std::uint32_t>(height)) {
                if (!target.Resize(*m_device, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height))) {
                    return false;
                }
                history.m_history.m_isValid = false;
            }
        }
        return true;
    }

    void TaaPass::ReleaseTargets(RenderViewId view) {
        ViewHistory& history = m_views[static_cast<std::size_t>(view)];
        for (RenderTarget& target : history.m_targets) {
            target.Destroy();
        }
        history.m_writeIndex = 0;
        history.m_history = TaaHistoryState{};
    }

    void TaaPass::PrepareFrame(const RenderFrame& frame) {
        if (m_renderSystem == nullptr || m_motionVectorPass == nullptr) {
            return;
        }
        // 縁の取り方が Taa の視点だけ、履歴の的を用意する（Taa を外した視点は手放す。速度の的は MotionVectorPass が同じ決め方で用意する）
        if (frame.m_mainView.m_postEffects.m_antiAliasingMode == AntiAliasingMode::Taa) {
            static_cast<void>(EnsureTargets(RenderViewId::Main, m_renderSystem->GetOutputWidth(), m_renderSystem->GetOutputHeight()));
        }
        else {
            ReleaseTargets(RenderViewId::Main);
        }
#if ENGINE_DEBUG_TOOLS
        if (frame.m_editorView.has_value() && frame.m_editorView->m_postEffects.m_antiAliasingMode == AntiAliasingMode::Taa) {
            static_cast<void>(EnsureTargets(RenderViewId::Editor, m_renderSystem->GetEditorOutputWidth(), m_renderSystem->GetEditorOutputHeight()));
        }
        else if (frame.m_editorView.has_value()) {
            ReleaseTargets(RenderViewId::Editor); // Scene の窓が絵を出さないフレーム（視点が空）は、履歴の的を残す（窓を戻したときに作り直さない）
        }
#endif
    }

    void TaaPass::OnResize(RenderViewId view, int width, int height) {
        ViewHistory& history = m_views[static_cast<std::size_t>(view)];
        if (!history.m_targets[0].IsCreated() || m_device == nullptr) {
            return;
        }
        static_cast<void>(EnsureTargets(view, width, height)); // 失敗は Error。次の PrepareFrame が作り直す
    }

    void TaaPass::Draw(RenderContext& context) {
        ENGINE_ASSERT(m_pipelineStates != nullptr, "TaaPass is not initialized.");
        const RenderViewId viewId = context.m_viewFrame.m_id;
        ViewHistory& history = m_views[static_cast<std::size_t>(viewId)];
        if (!m_renderSystem->IsTaaJitterActive(viewId) || !m_motionVectorPass->IsVelocityRequested(viewId)) {
            history.m_history.m_isValid = false; // ジッターの無いフレームを挟んだら、次に描くときは履歴を捨てる
            return;
        }
        RenderTarget& current = history.m_targets[history.m_writeIndex];
        RenderTarget& previous = history.m_targets[history.m_writeIndex ^ 1u];
        RenderTarget* const velocity = m_motionVectorPass->FindVelocityTarget(viewId);
        RenderTarget* const sceneTarget = m_sceneTargetPass->FindActiveTarget(context);
        if (!current.IsCreated() || !previous.IsCreated() || velocity == nullptr || sceneTarget == nullptr || sceneTarget->GetDesc().m_sampleCount != 1) {
            history.m_history.m_isValid = false;
            return;
        }
        const std::uint32_t width = current.GetDesc().m_width;
        const std::uint32_t height = current.GetDesc().m_height;
        if (static_cast<int>(width) != context.m_outputWidth || static_cast<int>(height) != context.m_outputHeight || velocity->GetDesc().m_width != width ||
            velocity->GetDesc().m_height != height || sceneTarget->GetDesc().m_width != width || sceneTarget->GetDesc().m_height != height) {
            history.m_history.m_isValid = false;
            return; // 大きさが変わった途中のフレーム（次の PrepareFrame が合わせる）
        }
        // 履歴を捨てるか（初めて・続かないフレーム・大きさや投影が変わった・カメラが跳んだ）
        TaaHistoryInput input{};
        input.m_frameNumber = Time::GetFrameCount();
        input.m_width = static_cast<int>(width);
        input.m_height = static_cast<int>(height);
        input.m_projection = context.GetView().m_projection;
        input.m_cameraPosition = context.GetView().m_position;
        input.m_cameraForward = MakeTaaCameraForward(context.GetView().m_view);
        const bool isReset = ShouldResetTaaHistory(history.m_history, input);

        // 定数はリングに書かない（重みは FrameCB の g_taaHistoryWeight。FW12-GPU-004）
        const GpuMarkerScope marker(context.m_device, context.m_commandList, L"TaaResolve");
        ID3D12GraphicsCommandList* const commandList = context.m_commandList;
        // 1. 今の色・深度・速度・前の履歴を読む状態へ。今の履歴の的を描く先に置く
        context.m_stateTracker.Transition(sceneTarget->GetColor(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.m_stateTracker.Transition(sceneTarget->GetDepth(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.m_stateTracker.Transition(velocity->GetColor(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.m_stateTracker.Transition(previous.GetColor(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.BindTarget(current);
        const std::uint32_t historyIndex = isReset ? sceneTarget->GetColorSrvIndex() : previous.GetColorSrvIndex(); // 捨てるフレームは今の色を履歴として読む
        commandList->SetGraphicsRoot32BitConstant(kRootParameterTextureIndices, sceneTarget->GetColorSrvIndex(), kTaaCurrentTextureSlot);
        commandList->SetGraphicsRoot32BitConstant(kRootParameterTextureIndices, historyIndex, kTaaHistoryTextureSlot);
        commandList->SetGraphicsRoot32BitConstant(kRootParameterTextureIndices, velocity->GetColorSrvIndex(), kTaaVelocityTextureSlot);
        commandList->SetGraphicsRoot32BitConstant(kRootParameterTextureIndices, sceneTarget->GetDepthSrvIndex(), kTaaDepthTextureSlot);

        // 2. 混ぜる（全画面の三角形）
        PipelineStateKey key{};
        key.m_shader = m_resolveShader.get();
        key.m_shaderVersion = m_resolveShader->GetVersion();
        key.m_rasterizer = RasterizerStateType::CullNone;
        key.m_depthStencil = DepthStencilStateType::Disabled;
        key.m_blend = BlendStateType::Opaque;
        key.m_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        key.m_renderTargetFormat = context.GetTargetColorFormat();
        key.m_depthFormat = DXGI_FORMAT_UNKNOWN;
        key.m_sampleCount = 1;
        ID3D12PipelineState* const pipelineState = m_pipelineStates->FindOrCreate(key);
        if (pipelineState == nullptr) {
            context.BindTarget(*sceneTarget);
            history.m_history.m_isValid = false;
            return; // 作れない鍵（Error は PipelineStateCache が鍵ごとに 1 回出す）
        }
        commandList->SetPipelineState(pipelineState);
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList->DrawInstanced(kFullScreenVertexCount, 1, 0, 0);

        // 3. 今の履歴を場面の的の色へ写し戻す（後ろのパスは場面の的をそのまま読む。問 Q1 A）。場面の的を描く先に戻す
        context.m_stateTracker.Transition(current.GetColor(), D3D12_RESOURCE_STATE_COPY_SOURCE);
        context.m_stateTracker.Transition(sceneTarget->GetColor(), D3D12_RESOURCE_STATE_COPY_DEST);
        context.m_stateTracker.Flush(commandList);
        commandList->CopyResource(sceneTarget->GetColor().m_resource.Get(), current.GetColor().m_resource.Get());
        context.m_stateTracker.Transition(current.GetColor(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        context.BindTarget(*sceneTarget);

        // 4. 後ろのパスはジッターの無い FrameCB で描く（問 Q2 A）。履歴を覚えて、書く的を入れ替える
        m_renderSystem->BindUnjitteredFrameConstants(context);
        RememberTaaHistory(history.m_history, input);
        if (isReset) {
            m_renderSystem->ResetTaaJitterSequence(viewId);
        }
        history.m_writeIndex ^= 1u;
    }
} // namespace Engine
