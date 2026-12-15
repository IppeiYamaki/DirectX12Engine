#include "Game/Scenes/Tests/FixedOutputTestController.h"

#include <cmath>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

#include "Engine/Platform/Input.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/UiLayout.h"
#include "Engine/Scene/ViewportInfo.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 固定の出力を替えるカメラと、マウスの位置の印の名前（FixedOutputTestScene が作る）。
    constexpr std::string_view kCameraName = "MainCamera";
    constexpr std::string_view kPointerMarkName = "PointerMark";
    /// @brief 窓の解像度で描く板の名前（L-2b。キー 2 で印を入り切りする）。
    constexpr std::string_view kPanelName = "WindowResolutionPanel";
    /// @brief on のときの固定の出力の大きさ（Game02 の区画の場面と同じ）。
    constexpr std::uint32_t kFixedOutputWidth = 640;
    constexpr std::uint32_t kFixedOutputHeight = 360;

    /// @brief Scene の "MainCamera" の CameraComponent（無ければ nullptr）。
    [[nodiscard]] Engine::CameraComponent* FindCamera(Engine::Scene& scene) {
        Engine::GameObject* const camera = scene.FindByName(kCameraName);
        return camera != nullptr ? camera->FindComponent<Engine::CameraComponent>() : nullptr;
    }
} // namespace

void FixedOutputTestController::Describe([[maybe_unused]] Engine::TypeBuilder<FixedOutputTestController>& t) {}

void FixedOutputTestController::OnStart() { WriteHelp(); }

void FixedOutputTestController::Update([[maybe_unused]] float deltaTime) {
    Engine::Scene& scene = GetScene();
    Engine::CameraComponent* const camera = FindCamera(scene);
    if (camera == nullptr) {
        return;
    }
    const Engine::Input& input = GetInput();
    if (input.IsKeyPressed(Engine::Key::Digit1)) {
        const bool isOn = camera->GetFixedOutputWidth() > 0;
        camera->SetFixedOutputSize(isOn ? 0u : kFixedOutputWidth, isOn ? 0u : kFixedOutputHeight);
    }
    if (input.IsKeyPressed(Engine::Key::Digit2)) {
        Engine::GameObject* const panel = scene.FindByName(kPanelName);
        Engine::UiImage* const panelImage = panel != nullptr ? panel->FindComponent<Engine::UiImage>() : nullptr;
        if (panelImage != nullptr) {
            panelImage->SetDrawnAtWindowResolution(!panelImage->IsDrawnAtWindowResolution());
            m_lastMouseX = -1000000; // 文を書き直す
        }
    }
    // マウスの位置の印（画面の左上が原点の画素を、UI の置き方の単位に直す。UI は y が上向きなので、左上のアンカーから下へ負の向きに置く）
    const Engine::ViewportInfo& viewport = GetServices().GetViewport();
    Engine::GameObject* const mark = scene.FindByName(kPointerMarkName);
    Engine::UiImage* const markImage = mark != nullptr ? mark->FindComponent<Engine::UiImage>() : nullptr;
    const float canvasScale = Engine::ComputeUiCanvasScale(viewport.m_width, viewport.m_height, scene.GetUiCanvasSettings());
    if (markImage != nullptr && canvasScale > 0.0f) {
        const Engine::Vector2 mouse = input.GetMousePosition();
        markImage->SetAnchoredPosition(Engine::Vector2(mouse.x / canvasScale, -mouse.y / canvasScale));
    }
    WriteHelp();
}

void FixedOutputTestController::WriteHelp() {
    TestSceneHelp* const help = GetGameObject().FindComponent<TestSceneHelp>();
    const Engine::CameraComponent* const camera = FindCamera(GetScene());
    if (help == nullptr || camera == nullptr) {
        return;
    }
    const Engine::ViewportInfo& viewport = GetServices().GetViewport();
    const Engine::Vector2 mouse = GetInput().GetMousePosition();
    const int mouseX = static_cast<int>(std::floor(mouse.x));
    const int mouseY = static_cast<int>(std::floor(mouse.y));
    if (mouseX == m_lastMouseX && mouseY == m_lastMouseY && viewport.m_width == m_lastViewportWidth && viewport.m_height == m_lastViewportHeight &&
        viewport.m_windowWidth == m_lastWindowWidth && viewport.m_windowHeight == m_lastWindowHeight) {
        return;
    }
    m_lastMouseX = mouseX;
    m_lastMouseY = mouseY;
    m_lastViewportWidth = viewport.m_width;
    m_lastViewportHeight = viewport.m_height;
    m_lastWindowWidth = viewport.m_windowWidth;
    m_lastWindowHeight = viewport.m_windowHeight;
    help->SetText(std::format(L"FixedOutputTestScene（固定の出力の確かめ。今: {}。画面 {}x{}、窓 {}x{}、マウス ({}, {})）\n"
                              L"左: 細い柱と斜めの棒（点の境）。真ん中: Toon の箱と球（縁取り）。右上: HUD の字。赤い四角: マウスの位置（出力の画素）\n"
                              L"キー: 1 固定の出力の入り切り（640x360 と窓の大きさ）、2 左下の板の「窓の解像度で描く」の入り切り（再生の間）",
        camera->GetFixedOutputWidth() > 0 ? L"640x360" : L"off", viewport.m_width, viewport.m_height, viewport.m_windowWidth, viewport.m_windowHeight, mouseX, mouseY));
}

ENGINE_REGISTER_COMPONENT(FixedOutputTestController, "Game");
