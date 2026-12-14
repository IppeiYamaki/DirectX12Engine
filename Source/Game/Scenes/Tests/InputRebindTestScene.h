#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief キーの割り当ての Engine の手順（InputBindingRules・InputBindingStore・InputRebinder）を窓で確かめるテストの Scene（「Esc でオプション」の
///        1 回目の X2）。オプションを開く操作（既定 Esc）と戻る操作（Esc に固定）を分けた、試しのゲームの割り当てを、字だけの画面で替える。
/// @note  画面の動きは InputRebindTester（同じ GameObject の TestSceneHelp の文を書き替える）。ゲームの割り当てと input_bindings.json は変えない
///        （保存は利用者のフォルダの下の InputRebindTest/）。物はカメラと光と床だけ。
class InputRebindTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。形の Mesh と Lit のシェーダー）
    explicit InputRebindTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    TestContext m_context;
};
