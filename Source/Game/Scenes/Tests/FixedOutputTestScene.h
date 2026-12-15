#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief 固定の出力（Game02 の D-017。場面を決まった大きさ 640x360 で描いて、窓へ点のまま引き伸ばす）を確かめるテストの Scene。
/// @note  物はカメラ（固定の出力 640x360 で始まる）・光・床と、点の絵を見る物（Toon の箱と球、細い柱、斜めの棒）、HUD の字（UiText）と、
///        マウスの位置に出す印（UiImage。窓の座標から出力の座標への直しを目で見る）。キーは FixedOutputTestController（1 で入り切り）。
class FixedOutputTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。床と箱の Mesh、Toon のシェーダー、字体）
    explicit FixedOutputTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    TestContext m_context;
};
