#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief Material の資産の編集を確かめるテストの Scene（エンジン化の E2 の R1〜R7。▷ □ の戻し、場面の切り替えと閉じる時の確かめ、保存して終わる）。
/// @note  球と立方体は Material の資産 MaterialEditTestRock を一緒に使い、トーラスは MaterialEditTestMoss を使う（Assets/Materials。AssetManager::LoadMaterial で読む。
///        読めなければ Error を出し、Scene の中の Material で置く）。床は Scene の中の Material（資産にしない）。キーの動きは無い（カメラの操作だけ）。
class MaterialEditTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。形の Mesh と Pbr・Lit のシェーダー）
    explicit MaterialEditTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    TestContext m_context;
};
