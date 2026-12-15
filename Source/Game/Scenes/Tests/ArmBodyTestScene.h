#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief 要件「腕を体から出す」（Animator の腕の押し出し。ArmBodySolver）のテストの Scene（FW12-SCN-001）。
/// @note  物はカメラと光と説明だけ。腕の押し出しが効くのは、人型の骨で移したモーション（Mixamo の動きを VRoid に当てる、など）なので、
///        確かめに要る人形とモーションは手元の素材になり、コミットするコードからは読まない（FW12-AST-001）。PlaceDolls は人形を置かず、
///        真ん中に「手元の素材が無い」の 1 行を出す。レーンの手の確かめの写しだけが、差分で PlaceDolls に人形を足す
///        （左から VRoid（押し出し「しない」）、VRoid（「自動」）、X Bot（「自動」。自分の体の動きなので補正はほぼ 0）に Jogging）。
///        Debug のインスペクターの Animator の「腕と体」で、効く時の切り替え、余白、体の当たりの線、今の補正の角度を見る。
class ArmBodyTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。Toon のシェーダー、字体）
    explicit ArmBodyTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    /// @brief 人形を置き、置いた数を返す（コミットするコードは置かずに 0 を返す。手の確かめの写しだけが差分で足す）。
    [[nodiscard]] int PlaceDolls();

    TestContext m_context;
};
