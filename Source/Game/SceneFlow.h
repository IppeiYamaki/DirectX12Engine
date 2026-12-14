#pragma once

#include <memory>

#include "Game/Scenes/DemoScene.h"

namespace Engine {
    class Font;
    class Scene;
    class Shader;
} // namespace Engine

/// @brief 見本の流れ（DemoScene → TitleScene → LoadingScene → DemoScene）の Scene を作る口（8e の ④）。GameMain が持ち、各 Scene に借用で渡す。
/// @note  DemoScene の材料（コードで作る形の Mesh と、標準の Lit と Toon と Pbr のシェーダー）を持ち、DemoScene を何度でも作れるようにする（Scene から
///        GraphicsDevice に届かないため）。見本の UI の字体（SampleUi::kFontFamily）の Font も持つ（AssetManager は Font を weak_ptr で覚えるので、
///        Scene ごとに LoadFont すると、切り替えのたびに字のアトラスを作り直すため）。GPU の物を持つので、GameMain::OnFinalize で手放す
///        （World の Finalize の後なので Scene はもう無く、GraphicsDevice の Finalize の前）。
class SceneFlow final {
public:
    /// @param meshes     DemoScene が使う形の Mesh（DemoScene::TryCreateMeshes で作った物。DemoScene を作るたびに分け合う）
    /// @param litShader  標準の Lit シェーダー
    /// @param toonShader 標準の Toon シェーダー
    /// @param pbrShader  標準の Pbr シェーダー（PBR の見本。9e1b）
    /// @param uiFont     見本の UI の字体（SampleUi::kFontFamily を LoadFont した物。nullptr なら字は出ない）
    SceneFlow(DemoMeshes meshes, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader, std::shared_ptr<Engine::Shader> pbrShader,
        std::shared_ptr<Engine::Font> uiFont);
    ~SceneFlow();
    SceneFlow(const SceneFlow&) = delete;
    SceneFlow& operator=(const SceneFlow&) = delete;

    /// @brief TitleScene を作る（操作 StartDemo で LoadingScene へ）。
    /// @return 作った TitleScene（RequestScene に渡す）
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateTitle() const;

    /// @brief LoadingScene を作る（DemoScene の資産を裏で読み、済んだら DemoScene へ。操作 BackToTitle で TitleScene へ）。
    /// @return 作った LoadingScene（RequestScene に渡す）
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateLoading() const;

    /// @brief DemoScene を作る。
    /// @param shouldFadeIn 黒から明るくするか（LoadingScene から来たとき true。最初の DemoScene は false で、OnLoad で ScreenFade を作らない（撮る絵を変えない））
    /// @return 作った DemoScene（RequestScene に渡す）
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateDemo(bool shouldFadeIn) const;

    /// @brief 見本の UI の字体（3 つの Scene の UiText に渡す）。
    /// @return Font（字体が無い PC では nullptr）
    [[nodiscard]] const std::shared_ptr<Engine::Font>& GetUiFont() const { return m_uiFont; }

private:
    DemoMeshes m_meshes;
    std::shared_ptr<Engine::Shader> m_litShader;
    std::shared_ptr<Engine::Shader> m_toonShader;
    std::shared_ptr<Engine::Shader> m_pbrShader;
    std::shared_ptr<Engine::Font> m_uiFont;
};
