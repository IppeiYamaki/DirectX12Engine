#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "Engine/Graphics/ConstantBuffer.h"
#include "Engine/Graphics/RenderTarget.h"
#include "Engine/Render/IRenderPass.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Render/ShaderConstants.h"
#include "Engine/Render/SkinnedDrawBindings.h"

namespace Engine {
    class GraphicsDevice;
    class PipelineStateCache;
    class SceneTargetPass;
    class Shader;
    class VegetationPass;

    /// @brief モーションベクトル（画面の速度。TAA の t1）を、視点ごとの速度の的（R16G16_FLOAT。値は UV の差（今 − 前））に描く。
    /// @note  速度の的が要るフレームの、要る視点だけ描く（縁の取り方が Taa の視点（TAA の t2）と、Debug の途中の的の窓か Game の窓の「途中の的」が
    ///        "MotionVectors" の行を選んでいる時のメインの視点）。
    ///        要らないフレームは何もしない（的も深度の解決も作らないので、絵と時間は今のまま）。場面の束で、草木（VegetationPass）の後・空（SkyPass）の前に置く。
    ///        1 段目: 場面の 1 サンプルの深度（SceneTargetPass::ResolveDepth）から位置を戻し、前のフレームの view-projection（FrameCB の g_previousViewProjection）で
    ///        写して、カメラの動きだけの速度を全画面に書く（MotionVectorCameraPS）。
    ///        2 段目: 前の world（RenderQueue::PreviousMotion::m_world。MeshRenderer が覚える）が今の world と違う剛体だけ、前と今の world で写し直した速度を上に書く
    ///        （MotionVectorObjectVS / PS。前の world は、RenderSystem が物の表と同じ番号で書く列から読む）。場面の的は多重サンプルのことがあり速度の的と深度の形が合わないので、
    ///        深度のテストは使わず、PS が場面の深度と比べて隠れた画素を捨てる。
    ///        スキンの物（TAA の t2-5）は、world が動いたか骨の行が前と違う物を、スキンの版（MotionVectorObjectSkinnedVS）で、今の骨の行（b4。SkinnedDrawBindings）と
    ///        前の骨の行（RenderQueue::PreviousMotion::m_skinRows をリングに写し、場所をスロット 6 に置く）でそれぞれスキンして描く。頂点モーフの動きは速度に入れない（今の差分を
    ///        前にも足す）。
    ///        3 段目（TAA の t2-6）: 草木のパスが、この視点のカリングの結果のまま、風で揺れる型の速度を、今と前の時刻の風で写して描く（VegetationPass::DrawVelocity）。
    ///        描き終えたら場面の的を描く先に置き直す（後の SkyPass はそのまま描く）。
    class MotionVectorPass final : public IRenderPass {
    public:
        /// @param vegetationPass 草木のパス（借用。nullptr なら草木の速度を描かない。標準のパスの並びでは、このパスより先に足す。TAA の t2-6）
        explicit MotionVectorPass(SceneTargetPass& sceneTargetPass, VegetationPass* vegetationPass = nullptr) : m_sceneTargetPass(&sceneTargetPass), m_vegetationPass(vegetationPass) {}
        ~MotionVectorPass() override; ///< Finalize を呼ぶ（CPP-OWN-004）
        MotionVectorPass(const MotionVectorPass&) = delete;
        MotionVectorPass& operator=(const MotionVectorPass&) = delete;

        [[nodiscard]] bool Initialize(GraphicsDevice& device, RenderSystem& renderSystem) override;
        void Finalize() override;
        void PrepareFrame(const RenderFrame& frame) override;
        void Draw(RenderContext& context) override;
        void OnResize(RenderViewId view, int width, int height) override;
        [[nodiscard]] bool IsDrawnAtRenderSize() const override { return true; } ///< 的は場面を描く大きさ（TaaPass より前。TAA の t3）
        [[nodiscard]] RecordingBatch GetRecordingBatch() const override { return RecordingBatch::Scene; } ///< 場面の束（深度を読み、場面の的に戻す）
        [[nodiscard]] bool IsReplacedByPathTrace() const override { return true; }                        ///< パストレースの視点では描かない（問 5 A）
        [[nodiscard]] bool IsDrawnInEditorView() const override { return true; }                          ///< Scene の窓の視点も TAA を使うことがある（t2）
        [[nodiscard]] const wchar_t* GetMarkerName() const override { return L"MotionVectorPass"; }

        /// @brief view の視点の速度の的（このフレームに描いていなければ、前に描いた中身か未作成。作っていなければ nullptr）。
        [[nodiscard]] RenderTarget* FindVelocityTarget(RenderViewId view) {
            RenderTarget& target = m_velocityTargets[static_cast<std::size_t>(view)];
            return target.IsCreated() ? &target : nullptr;
        }
        /// @brief このフレームに view の視点の速度を描くか（PrepareFrame が決める。TaaPass が、速度の的を読めるかを見る）。
        [[nodiscard]] bool IsVelocityRequested(RenderViewId view) const { return m_isRequested[static_cast<std::size_t>(view)]; }

    private:
        /// @brief Debug の途中の的の窓がメインの視点の速度の的を選んでいるか（Release は false）。
        [[nodiscard]] bool IsDebugVelocityRequested() const;
        /// @brief view の視点の速度の的を width × height で用意する（無ければ作り、あれば大きさを合わせる）。できたら true。
        [[nodiscard]] bool EnsureVelocityTarget(RenderViewId view, int width, int height);

        /// @brief 2 段目: 動いた剛体とスキンの物の速度を描く（1 段目の後、速度の的を描く先に置いたまま呼ぶ）。
        void DrawMovingObjects(RenderContext& context);
        /// @brief 2 段目の続き: 動いた物（DrawMovingObjects と同じ選び方）のうち輪郭線を描く物の、輪郭線の殻の速度を描く（OutlinePass と同じ式で押し出し、
        ///        表を消して裏の面だけを描く。本体より奥の殻は、場面の深度と比べて捨てる。TAA の t2 の直し）。
        void DrawMovingOutlines(RenderContext& context);
        /// @brief スキンの要求の前のフレームの骨の行をリングに写し、その場所（リングの頭からのバイト）をスロット 6 にストライド 0 で置く。前に写した行と同じ列なら
        ///        置き直さない（同じ物のサブメッシュが続く間）。前の行が無い要求は、今の行を前の行にする。
        /// @param previousSkinRows 要求の前のフレームの骨の行（RenderQueue::PreviousMotion::m_skinRows。DOD-2 の ⑭b）
        /// @return 置けたら true。リングが溢れたら false（Error は UploadRing が 1 フレームに 1 回出す）
        [[nodiscard]] bool BindPreviousSkinRows(RenderContext& context, const RenderItem& item, std::span<const Vector4> previousSkinRows);

        SceneTargetPass* m_sceneTargetPass = nullptr;   ///< 借用
        VegetationPass* m_vegetationPass = nullptr;     ///< 借用（草木の速度を描く口。nullptr なら描かない。TAA の t2-6）
        GraphicsDevice* m_device = nullptr;             ///< 借用（的を作る）
        RenderSystem* m_renderSystem = nullptr;         ///< 借用（途中の的の頼みを読む）
        PipelineStateCache* m_pipelineStates = nullptr; ///< 借用（RenderSystem が持つ）
        std::shared_ptr<Shader> m_cameraShader;         ///< 標準の MotionVectorCamera
        std::shared_ptr<Shader> m_objectShader;         ///< 標準の MotionVectorObject（スキンの版あり）
        std::shared_ptr<Shader> m_outlineShader;        ///< 標準の MotionVectorOutline（スキンの版あり。TAA の t2 の直し）
        ConstantBuffer<OutlineCB> m_outlineConstants;   ///< 輪郭線の殻の Material ごとの太さと印（b3。OutlinePass::MakeOutlineConstants の値）
        SkinnedDrawBindings m_skinBindings;             ///< スキンの要求の b4 の骨の行とスロット 2・3 を置く部品（TAA の t2-5）
        const Vector4* m_writtenPreviousSkinRows = nullptr; ///< このパスでスロット 6 に置いた前の骨の行の列の場所（覚え。DrawMovingObjects の頭で消す）
        std::size_t m_writtenPreviousSkinRowCount = 0;      ///< その行の数
        std::array<RenderTarget, static_cast<std::size_t>(RenderViewId::Count)> m_velocityTargets; ///< 視点ごとの速度の的（R16G16_FLOAT。深度なし。要るフレームが来てから作る）
        int m_debugTargetIndex = -1;                    ///< 途中の的の一覧の "MotionVectors" の行の番号（Debug だけ。引けるまで -1）
        std::array<bool, static_cast<std::size_t>(RenderViewId::Count)> m_isRequested{}; ///< このフレームに、視点ごとに描くか（PrepareFrame が決める）
    };
} // namespace Engine
