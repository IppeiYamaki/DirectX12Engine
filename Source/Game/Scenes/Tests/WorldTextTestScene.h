#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

/// @brief 3D 空間の字（WorldText）を確かめるテストの Scene。
/// @note  物はカメラ・光・床・壁と、字の塊が 7 つ: 壁の奥に隠れる字と隠れない字、画面で一定の字を 2 m・6 m・14 m、世界の大きさの看板、
///        地の板と遠さで消す字（12 m から 18 m で消える）。キーの動きは無い（再生の間は、Game の窓でカメラの操作）。
class WorldTextTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。床と壁の Mesh、Lit のシェーダー、字体）
    explicit WorldTextTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

private:
    TestContext m_context;
};
