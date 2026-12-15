#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief スクリプトの読み直し（Ctrl+R）と保存の自動の反映を確かめるテストの Scene（エンジン化の E4 ②③）。
/// @note  物はカメラと光と床と、Spinner の付いた立方体 1 つだけ。キーの動きは無い（カメラの操作だけ）。
class ScriptReloadTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。立方体と床の Mesh と Lit のシェーダー）
    explicit ScriptReloadTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    TestContext m_context;
};
