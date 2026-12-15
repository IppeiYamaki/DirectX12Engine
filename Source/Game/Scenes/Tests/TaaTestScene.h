#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief 要件「TAA（時間方向のアンチエイリアス。Backlog 17 の t2）」のテストの Scene（FW12-SCN-001）。
/// @note  カメラの縁の取り方は TAA で始まる。物は、縁の多い細い物（白い壁の前の細い柱の列と、斜めの細い棒）、止まった丸い物（球とトーラス）、
///        動く物（回る細い棒の羽根。剛体の速度）、手を振る人形（PmxDoll と PmxDollWave。スキンの速度）、火の粉（粒）。
///        キー 1・2・3 で縁の取り方を MSAA・TAA・なしに、キー 4 でジッターの並びを 8・16 に替える（TaaTestController。説明の文に今の値を出す）。
///        再生の間は、Game の窓でカメラを動かせる（SceneViewCameraController。カメラを動かしたときのにじみを見る）。
class TaaTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。形の Mesh、Lit と Toon のシェーダー）
    explicit TaaTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    /// @brief 手を振る人形を置く（PmxDoll に PmxDollWave を繰り返し再生する）。
    void CreateDoll();
    /// @brief 奥の風で揺れる草木（手続きの木 2 本（樹皮と、切り抜きの葉）と、曲がる低木の列。TAA の t2-6 の草木の速度）を置く。
    void CreatePlants();

    TestContext m_context;
};
