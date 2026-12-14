#include "Game/Scenes/Demo/DemoLoadingScene.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>

#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSceneCatalog.h"
#include "Game/Scenes/Demo/DemoGltfScene.h"
#include "Game/SampleUi.h"

namespace {
    // 並びと色は LoadingScene と同じ値（基準の解像度 1280 × 720 の画素）
    constexpr Engine::Vector2 kLabelPosition(0.0f, 50.0f);
    constexpr Engine::Vector2 kLabelSize(800.0f, 44.0f);
    constexpr float kLabelFontSize = 30.0f;
    constexpr Engine::Vector2 kBarPosition(0.0f, -10.0f);
    constexpr Engine::Vector2 kBarSize(640.0f, 16.0f);
    constexpr Engine::Vector4 kBarBackColor(0.25f, 0.28f, 0.35f, 1.0f);
    constexpr Engine::Vector4 kBarFillColor(0.85f, 0.90f, 1.0f, 1.0f);
    constexpr Engine::Vector2 kCountPosition(0.0f, -50.0f);
    constexpr Engine::Vector2 kCountSize(800.0f, 32.0f);
    constexpr float kCountFontSize = 22.0f;
    constexpr Engine::Vector2 kSpinnerPosition(-80.0f, 80.0f);
    constexpr Engine::Vector2 kSpinnerSize(40.0f, 40.0f);
    constexpr Engine::Vector4 kSpinnerColor(0.85f, 0.90f, 1.0f, 1.0f);
    constexpr float kSpinnerRadiansPerSecond = 4.0f;
    /// @brief 止めている間に見せる進みの割合。
    constexpr float kHoldRatio = 0.6f;
} // namespace

DemoLoadingScene::DemoLoadingScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Loading, context, L"12 読み込み中の画面", L"1: 途中（6 割）で止める ⇄ 進める（読み終えると glTF の Scene へ）") {}

void DemoLoadingScene::OnVariantKey(std::size_t index) {
    if (index != 0) {
        return;
    }
    m_isHolding = !m_isHolding;
    ShowStatus(m_isHolding ? L"途中（6 割）で止める" : L"進める（読み終えると glTF の Scene へ）");
}

void DemoLoadingScene::BuildScene() {
    GetCamera().SetClearColor(SampleUi::kFlowBackgroundColor);
    m_preload = GetServices().GetAssetManager().RequestPreload(DemoGltfScene::CollectPreloadRequests(GetServices().GetSaveStore()));

    const std::shared_ptr<Engine::Font>& font = GetKit().m_uiFont;
    Engine::GameObject& label = CreateObject("LoadingLabel");
    SampleUi::AddCenteredText(label, font, kLabelPosition, kLabelSize, kLabelFontSize).SetText(L"読み込み中");
    Engine::GameObject& count = CreateObject("LoadingCount");
    SampleUi::AddCenteredText(count, font, kCountPosition, kCountSize, kCountFontSize);
    m_countText = count.GetHandle();

    Engine::GameObject& barBack = CreateObject("LoadingBarBack");
    Engine::UiImage& backImage = barBack.AddComponent<Engine::UiImage>();
    backImage.SetAnchors(Engine::Vector2(0.5f, 0.5f), Engine::Vector2(0.5f, 0.5f));
    backImage.SetPivot(Engine::Vector2(0.5f, 0.5f));
    backImage.SetAnchoredPosition(kBarPosition);
    backImage.SetSizeDelta(kBarSize);
    backImage.SetColor(kBarBackColor);
    Engine::GameObject& barFill = CreateObject("LoadingBarFill");
    Engine::UiImage& fillImage = barFill.AddComponent<Engine::UiImage>();
    fillImage.SetAnchors(Engine::Vector2(0.5f, 0.5f), Engine::Vector2(0.5f, 0.5f));
    fillImage.SetPivot(Engine::Vector2(0.0f, 0.5f));
    fillImage.SetAnchoredPosition(Engine::Vector2(kBarPosition.x - kBarSize.x * 0.5f, kBarPosition.y));
    fillImage.SetSizeDelta(Engine::Vector2(0.0f, kBarSize.y));
    fillImage.SetColor(kBarFillColor);
    fillImage.SetOrderInLayer(1);
    m_barFill = barFill.GetHandle();

    Engine::GameObject& spinner = CreateObject("LoadingSpinner");
    Engine::UiImage& spinnerImage = spinner.AddComponent<Engine::UiImage>();
    spinnerImage.SetAnchors(Engine::Vector2(1.0f, 0.0f), Engine::Vector2(1.0f, 0.0f));
    spinnerImage.SetPivot(Engine::Vector2(0.5f, 0.5f));
    spinnerImage.SetAnchoredPosition(kSpinnerPosition);
    spinnerImage.SetSizeDelta(kSpinnerSize);
    spinnerImage.SetColor(kSpinnerColor);
    m_spinner = spinner.GetHandle();

    UpdateProgress();
}

void DemoLoadingScene::OnUpdate(float deltaTime) {
    m_spinnerRadians = std::fmod(m_spinnerRadians + kSpinnerRadiansPerSecond * deltaTime, 2.0f * Engine::Math::kPi);
    if (Engine::GameObject* spinner = Resolve(m_spinner)) {
        spinner->GetComponent<Engine::UiImage>().SetRotation(m_spinnerRadians);
    }
    UpdateProgress();
    // 「進める」を選び、読み終えたら、持ち手を付けて DemoGltfScene へ（1 回だけ頼む）
    if (!m_isSwitchRequested && !m_isHolding && m_preload.IsComplete()) {
        m_isSwitchRequested = true;
        RequestScene(CreatePhotoScene(PhotoSceneId::Gltf, GetContext()), m_preload);
    }
}

void DemoLoadingScene::UpdateProgress() {
    if (!m_preload.IsValid()) {
        return;
    }
    Engine::PreloadProgress progress = m_preload.GetProgress();
    float ratio = progress.GetRatio();
    // 止めている間は、バーを 6 割まで、済んだ数を 6 割に近い数（四捨五入。1 以上）までにして見せる（裏読みそのものは進む。件数が少ないと、
    // 済んだ数の割合はちょうど 6 割にならないので、バーは割合で止める）
    if (m_isHolding) {
        ratio = std::min(ratio, kHoldRatio);
        const auto held = static_cast<std::uint32_t>(std::lround(static_cast<float>(progress.m_totalCount) * kHoldRatio));
        progress.m_completedCount = std::min(progress.m_completedCount, std::max<std::uint32_t>(held, 1));
    }
    if (Engine::GameObject* barFill = Resolve(m_barFill)) {
        barFill->GetComponent<Engine::UiImage>().SetSizeDelta(Engine::Vector2(kBarSize.x * ratio, kBarSize.y));
    }
    if (progress.m_completedCount == m_shownCompletedCount) {
        return;
    }
    m_shownCompletedCount = progress.m_completedCount;
    if (Engine::GameObject* count = Resolve(m_countText)) {
        count->GetComponent<Engine::UiText>().SetText(std::format(L"{} / {}", progress.m_completedCount, progress.m_totalCount));
    }
}
