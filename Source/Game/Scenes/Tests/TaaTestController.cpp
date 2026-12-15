#include "Game/Scenes/Tests/TaaTestController.h"

#include <format>
#include <string>
#include <string_view>

#include "Engine/Platform/Input.h"
#include "Engine/Render/AntiAliasingMode.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Scene/Scene.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    /// @brief 縁の取り方を替えるカメラの名前（TaaTestScene が作る）。
    constexpr std::string_view kCameraName = "MainCamera";

    /// @brief 縁の取り方の表示の名前。
    [[nodiscard]] std::wstring_view DescribeMode(Engine::AntiAliasingMode mode) {
        switch (mode) {
        case Engine::AntiAliasingMode::Msaa:
            return L"MSAA";
        case Engine::AntiAliasingMode::Taa:
            return L"TAA";
        case Engine::AntiAliasingMode::None:
            return L"なし";
        }
        return L"?";
    }

    /// @brief Scene の "MainCamera" の CameraComponent（無ければ nullptr）。
    [[nodiscard]] Engine::CameraComponent* FindCamera(Engine::Scene& scene) {
        Engine::GameObject* const camera = scene.FindByName(kCameraName);
        return camera != nullptr ? camera->FindComponent<Engine::CameraComponent>() : nullptr;
    }
} // namespace

void TaaTestController::Describe([[maybe_unused]] Engine::TypeBuilder<TaaTestController>& t) {}

void TaaTestController::OnStart() { WriteHelp(); }

void TaaTestController::Update([[maybe_unused]] float deltaTime) {
    Engine::CameraComponent* const camera = FindCamera(GetScene());
    if (camera == nullptr) {
        return;
    }
    const Engine::Input& input = GetInput();
    bool isChanged = true;
    if (input.IsKeyPressed(Engine::Key::Digit1)) {
        camera->SetAntiAliasingMode(Engine::AntiAliasingMode::Msaa);
    }
    else if (input.IsKeyPressed(Engine::Key::Digit2)) {
        camera->SetAntiAliasingMode(Engine::AntiAliasingMode::Taa);
    }
    else if (input.IsKeyPressed(Engine::Key::Digit3)) {
        camera->SetAntiAliasingMode(Engine::AntiAliasingMode::None);
    }
    else if (input.IsKeyPressed(Engine::Key::Digit4)) {
        camera->SetTaaJitterLength(camera->GetTaaJitterLength() == Engine::kShortTaaJitterLength ? Engine::kLongTaaJitterLength : Engine::kShortTaaJitterLength);
    }
    else {
        isChanged = false;
    }
    if (isChanged) {
        WriteHelp();
    }
}

void TaaTestController::WriteHelp() {
    TestSceneHelp* const help = GetGameObject().FindComponent<TestSceneHelp>();
    const Engine::CameraComponent* const camera = FindCamera(GetScene());
    if (help == nullptr || camera == nullptr) {
        return;
    }
    help->SetText(std::format(L"TaaTestScene（TAA の確かめ。今: {}、ジッターの並び {}、履歴の重み {:.2f}）\n"
                              L"左: 白い壁の前の細い柱と斜めの棒（縁）。真ん中: 手を振る人形（スキン）と火の粉（粒）。右: 回る細い棒（動く物）と球・トーラス（止まった物）\n"
                              L"キー: 1 MSAA、2 TAA、3 なし、4 ジッターの並び 8 と 16（再生の間。カメラは Game の窓で動かせる）",
        DescribeMode(camera->GetAntiAliasingMode()), camera->GetTaaJitterLength(), camera->GetTaaHistoryWeight()));
}

ENGINE_REGISTER_COMPONENT(TaaTestController, "Game");
