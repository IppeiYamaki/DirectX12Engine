#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief 物を作った直後に、階層のその行が名前の欄になる事を確かめるテストの Scene（エディターの作ると名前の C1）。
/// @note  物はカメラと光と床と、子を作る試しの親（Group と、その子 GroupChild）だけ。キーの動きは無い（カメラの操作だけ）。
class ObjectCreateTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。床の Mesh と Lit のシェーダー）
    explicit ObjectCreateTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    TestContext m_context;
};
