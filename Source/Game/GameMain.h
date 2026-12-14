#pragma once

#include <memory>
#include <optional>

#include "Engine/Core/IGame.h"
#include "Engine/Platform/InputActions.h"

class PhotoController;
class SceneFlow;
struct PhotoKit;

/// @brief Game 側の本体。最初の Scene の予約と、Scene をまたぐ Game 側のサービスの所有を行う。
/// @note  Game 側の名前空間はまだ決めていない（FW12-NAM-001）。
class GameMain final : public Engine::IGame {
public:
    GameMain();
    ~GameMain() override;

    [[nodiscard]] bool OnInitialize(Engine::Application& application) override;
    void OnFinalize() override;
    void OnUpdate(float deltaTime) override;

#if ENGINE_DEBUG_TOOLS
    /// @brief 動作確認の「ゲームのデバッグ」の窓（Game の物だけ）を出す。文字は日本語と英語。決まりは GameMain.cpp の OnDebugGui の上に書く。
    void OnDebugGui() override;

    /// @brief 「ファイル > 設定を保存」の前に、撮影用の Scene が変えた描画の設定を戻す。
    void OnBeforeSaveSettings() override;
#endif

private:
    /// @brief Game の操作を InputActions に登録する（組 Play と System と Flow と Photo。名前は GameActions.h、キーとパッドの割り当てはここだけ。FW12-INP-001）。
    void RegisterInputActions(Engine::InputActions& actions);

    Engine::Application* m_application = nullptr;   ///< 借用。OnInitialize から OnFinalize までの間だけ有効
    std::unique_ptr<SceneFlow> m_sceneFlow;         ///< 見本の流れの Scene を作る口（DemoScene の材料の Mesh とシェーダー、UI の字体を持つ。OnFinalize で手放す。8e の ④）
    std::unique_ptr<PhotoKit> m_photoKit;           ///< 撮影用の Scene の材料（形の Mesh、シェーダー、字体。OnFinalize で手放す）
    std::unique_ptr<PhotoController> m_photoController; ///< 撮影用の Scene の比べのキーと RenderSystem の設定の司令
    Engine::InputActionId m_quitAction;             ///< 操作 Quit（Esc。読むのは Release だけ）
    Engine::InputActionId m_screenshotAction;       ///< 操作 Screenshot（F9、パッドの Start）
    Engine::InputActionId m_toggleFullscreenAction; ///< 操作 ToggleFullscreen（F11。8d）
#if ENGINE_DEBUG_TOOLS
    Engine::InputActionId m_reloadShadersAction; ///< 操作 ReloadShaders（F5）
#endif
#if ENGINE_DEBUG_TOOLS
    bool m_isDebugWindowVisible = true;           ///< 「ゲームのデバッグ」の窓を出すか（メニューの帯の「窓 > ゲームのデバッグ」と、窓の × で切り替える。エンジン化の E0b）
    bool m_isImGuiDemoVisible = false;            ///< ImGui のデモの窓（使い方の手本）を出すか
#endif
};
