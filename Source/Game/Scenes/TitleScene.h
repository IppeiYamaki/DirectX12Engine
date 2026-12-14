#pragma once

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneTransition.h"

class SceneFlow;

/// @brief 見本の流れのタイトルの Scene（8e の ④）。カメラ、題、案内の字を置き、真っ黒から明るくする（SceneTransition）。
/// @note  操作 StartDemo（Enter、パッドの X）で暗くしてから LoadingScene へ切り替える。DemoScene と LoadingScene の BackToTitle（Backspace、パッドの Back）から来る。
///        最初の Scene ではない（起動したときは DemoScene。撮る絵と確かめの道を変えないため）。
class TitleScene final : public Engine::Scene {
public:
    /// @param flow 見本の流れの Scene を作る口（借用。GameMain が持ち、この Scene より長く生きる）
    explicit TitleScene(const SceneFlow& flow);

private:
    void OnLoad() override;
#if ENGINE_DEBUG_TOOLS
    /// @brief □（停止）で作り直す TitleScene（8c-2b）。
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif
    void OnUpdate(float deltaTime) override;

    const SceneFlow* m_flow = nullptr;       ///< 借用（GameMain が持つ）
    Engine::SceneTransition m_transition{ *this };   ///< 黒から明るくし、StartDemo で暗くしてから LoadingScene へ移る手順
    Engine::InputActionId m_startDemoAction; ///< 操作 StartDemo（OnLoad で GameActions.h の名前で引く）
};
