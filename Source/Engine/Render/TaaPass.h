#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "Engine/Graphics/RenderTarget.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/TaaHistory.h"

namespace Engine {
    class GraphicsDevice;
    class MotionVectorPass;
    class PipelineStateCache;
    class SceneTargetPass;
    class Shader;

    /// @brief TAA（時間方向のアンチエイリアス。TAA の t2）。縁の取り方が Taa の視点で、ジッターを入れて描いた今の場面の色と、前のフレームの履歴を混ぜる。
    /// @note  後の束で、場面の物を全部描いた後（LightningPass の後）・EditorLinePass とポストエフェクトの前に置く（AO・透明・粒・火も履歴に入る。問 Q3 A）。
    ///        視点ごとに履歴の的を 2 枚（Rgba16Float。出力の大きさ）持ち、交互に読む・書く。TAA の視点が来てから作り、縁の取り方を替えたら手放す。
    ///        1 フレーム（TAA の視点ごと）: 今の履歴の的に TaaResolvePS を描き（今の色・前の履歴・速度の的・深度を読む）、今の履歴を場面の的の色へ写し戻す（問 Q1 A。
    ///        後ろのパスは何も変えずに場面の的を読む）。最後に、b0 をジッターの無い FrameCB に置き直す（問 Q2 A。RenderSystem::BindUnjitteredFrameConstants）。
    ///        履歴を捨てるフレーム（ShouldResetTaaHistory）は、前の履歴の代わりに今の色を読ませる（今の色がそのまま履歴になる）。
    ///        パストレースの視点では描かない（問 5 A）。パスはリングに何も書かない（重みは FrameCB の g_taaHistoryWeight。FW12-GPU-004）。
    class TaaPass final : public IRenderPass {
    public:
        TaaPass(SceneTargetPass& sceneTargetPass, MotionVectorPass& motionVectorPass) : m_sceneTargetPass(&sceneTargetPass), m_motionVectorPass(&motionVectorPass) {}
        ~TaaPass() override; ///< Finalize を呼ぶ（CPP-OWN-004）
        TaaPass(const TaaPass&) = delete;
        TaaPass& operator=(const TaaPass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void PrepareFrame(const RenderFrame& frame) override;
        void Draw(RenderContext& context) override;
        void OnResize(RenderViewId view, int width, int height) override;
        [[nodiscard]] bool IsDrawnInEditorView() const override { return true; }    ///< Scene の窓の視点にも掛ける（問 5 A。履歴は視点ごと）
        [[nodiscard]] bool IsReplacedByPathTrace() const override { return true; } ///< パストレースの視点では描かない
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"TaaPass"; }

        /// @brief view の視点の、次のフレームの履歴を捨てる（Debug の「履歴を捨てる」の押し釦など）。
        void ResetHistory(RenderViewId view) { m_views[static_cast<std::size_t>(view)].m_history.m_isValid = false; }

    private:
        /// @brief 視点 1 つ分の履歴。
        struct ViewHistory {
            std::array<RenderTarget, 2> m_targets; ///< 履歴の的（Rgba16Float、深度なし、出力の大きさ。m_writeIndex の方に今を書き、もう一方が前）
            std::uint32_t m_writeIndex = 0;        ///< 今のフレームに書く的の番号
            TaaHistoryState m_history;             ///< 前に描いたフレームの覚え（捨てる判断）
        };

        /// @brief view の視点の履歴の的を width × height で用意する（無ければ作り、あれば大きさを合わせる）。できたら true。
        [[nodiscard]] bool EnsureTargets(RenderViewId view, int width, int height);
        /// @brief view の視点の履歴の的を手放す（TAA を外したとき）。
        void ReleaseTargets(RenderViewId view);

        SceneTargetPass* m_sceneTargetPass = nullptr;   ///< 借用
        MotionVectorPass* m_motionVectorPass = nullptr; ///< 借用（速度の的を読む・頼む）
        GraphicsDevice* m_device = nullptr;             ///< 借用
        RenderSystem* m_renderSystem = nullptr;         ///< 借用
        PipelineStateCache* m_pipelineStates = nullptr; ///< 借用（RenderSystem が持つ）
        std::shared_ptr<Shader> m_resolveShader;        ///< 標準の TaaResolve
        std::array<ViewHistory, static_cast<std::size_t>(RenderViewId::Count)> m_views; ///< 視点ごとの履歴
        int m_debugTargetIndex = -1;                    ///< 途中の的の一覧の "TaaHistory" の行の番号（Debug だけ。引けるまで -1）
    };
} // namespace Engine
