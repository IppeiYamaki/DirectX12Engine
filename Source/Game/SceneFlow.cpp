#include "Game/SceneFlow.h"

#include <utility>

#include "Engine/Scene/Scene.h"
#include "Game/Scenes/LoadingScene.h"
#include "Game/Scenes/TitleScene.h"

SceneFlow::SceneFlow(DemoMeshes meshes, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader, std::shared_ptr<Engine::Shader> pbrShader,
    std::shared_ptr<Engine::Font> uiFont)
    : m_meshes(std::move(meshes)), m_litShader(std::move(litShader)), m_toonShader(std::move(toonShader)), m_pbrShader(std::move(pbrShader)), m_uiFont(std::move(uiFont)) {}

SceneFlow::~SceneFlow() = default;

std::unique_ptr<Engine::Scene> SceneFlow::CreateTitle() const { return std::make_unique<TitleScene>(*this); }

std::unique_ptr<Engine::Scene> SceneFlow::CreateLoading() const { return std::make_unique<LoadingScene>(*this); }

std::unique_ptr<Engine::Scene> SceneFlow::CreateDemo(bool shouldFadeIn) const {
    return std::make_unique<DemoScene>(m_meshes, m_litShader, m_toonShader, m_pbrShader, *this, shouldFadeIn);
}
