#include "Game/Scenes/Demo/DemoUiScene.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/UiLayout.h"
#include "Engine/Scene/UiNineSlice.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 枠の絵と、9 スライスの枠の幅（DemoScene と同じ 16 画素）。
    constexpr std::string_view kFrameTexturePath = "Textures/Ui/PanelFrame.png";
    constexpr float kFrameBorder = 16.0f;

    /// @brief 基準の解像度（キー 4 で替える）。
    const Engine::Vector2 kLargeReference(1920.0f, 1080.0f);
    const Engine::Vector2 kSmallReference(1280.0f, 720.0f);

    /// @brief ① と ② の真ん中（画面の真ん中からの位置。全部を見せるとき）と、1 つだけ見せるときの倍率。
    const Engine::Vector2 kSliceGroupCenter(-570.0f, -80.0f);
    const Engine::Vector2 kNestedGroupCenter(570.0f, -80.0f);
    constexpr float kSoloScale = 1.4f;

    /// @brief キー 3 の枠の倍率（① の板の元の倍率に掛ける）と、キー 2 の入れ子の親の値。
    constexpr std::array<float, 3> kBorderScaleFactors = { 1.0f, 2.0f, 0.5f };
    constexpr float kNestedRotationDegrees = 15.0f;
    constexpr float kNestedShrink = 0.7f;
    constexpr float kNestedAlpha = 0.4f;
    const Engine::Vector2 kNestedParentSize(600.0f, 440.0f);

    /// @brief 色（落ち着いた青灰の背景に乗る、明るい板）。
    const Engine::Vector4 kPanelColor(0.62f, 0.74f, 0.92f, 0.95f);
    const Engine::Vector4 kChildPanelColor(0.55f, 0.88f, 0.68f, 1.0f);
    const Engine::Vector4 kDarkPanelColor(0.16f, 0.2f, 0.27f, 0.9f);
    const Engine::Vector4 kTextColor(1.0f, 1.0f, 1.0f, 1.0f);
    const Engine::Vector4 kHealthColor(0.86f, 0.3f, 0.3f, 1.0f);
    /// ボタンの 3 つの見た目（通常・指が乗った・押している）
    const std::array<Engine::Vector4, 3> kButtonColors = { Engine::Vector4(1.0f, 0.68f, 0.3f, 1.0f), Engine::Vector4(1.0f, 0.8f, 0.48f, 1.0f),
        Engine::Vector4(0.78f, 0.48f, 0.18f, 1.0f) };
    constexpr std::array<const wchar_t*, 3> kButtonLabels = { L"通常", L"指が乗った", L"押している" };

    constexpr std::array<const wchar_t*, 4> kShowModeNames = { L"全部", L"① 9 スライスだけ", L"② 入れ子だけ", L"③ アンカーだけ" };
    constexpr std::array<const wchar_t*, 4> kNestedStateNames = { L"元", L"回す（15°）", L"縮める（0.7 倍）", L"透明（0.4）" };

    /// @brief 背景の床と柱の色（柱は遠いほど空に近い色にし、ぼけて見せる）。
    const Engine::Vector4 kFloorColor(0.17f, 0.2f, 0.26f, 1.0f);
    const Engine::Vector4 kNearPillarColor(0.42f, 0.48f, 0.58f, 1.0f);
    const Engine::Vector4 kFarPillarColor(0.66f, 0.73f, 0.82f, 1.0f);

    /// @brief 字の板を置く（アンカーは親の四角いっぱい。余白 inset）。
    Engine::UiText& AddFillText(Engine::GameObject& gameObject, const std::shared_ptr<Engine::Font>& font, float fontSize, const Engine::Vector4& color, std::wstring text,
        float inset = 0.0f) {
        Engine::UiText& uiText = gameObject.AddComponent<Engine::UiText>();
        uiText.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(1.0f, 1.0f));
        uiText.SetSizeDelta(Engine::Vector2(-inset * 2.0f, -inset * 2.0f));
        uiText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
        uiText.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
        uiText.SetWrapEnabled(true);
        uiText.SetFont(font);
        uiText.SetFontSize(fontSize);
        uiText.SetColor(color);
        uiText.SetText(std::move(text));
        return uiText;
    }
} // namespace

DemoUiScene::DemoUiScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Ui, context, L"9 UI（9 スライス、入れ子、アンカー）",
          L"1: 見せる物（全部 → ① → ② → ③）、2: 入れ子の親（元 → 回す → 縮める → 透明）、3: ① の枠の倍率（1 → 2 → 0.5）、4: 基準の解像度（1920 × 1080 ⇄ 1280 × 720）") {}

void DemoUiScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_showMode = (m_showMode + 1) % kShowModeNames.size();
        break;
    case 1:
        m_nestedState = (m_nestedState + 1) % kNestedStateNames.size();
        break;
    case 2:
        m_borderScaleIndex = (m_borderScaleIndex + 1) % kBorderScaleFactors.size();
        break;
    case 3:
        m_isSmallReference = !m_isSmallReference;
        SetUiCanvasSettings(Engine::UiCanvasSettings{ m_isSmallReference ? kSmallReference : kLargeReference, 0.5f });
        break;
    default:
        return;
    }
    ApplyLayout();
    UpdateStatus();
}

void DemoUiScene::BuildScene() {
    SetUiCanvasSettings(Engine::UiCanvasSettings{ kLargeReference, 0.5f });
    BuildBackground();
    BuildSliceGroup();
    BuildNestedGroup();
    BuildAnchorGroup();
    ApplyLayout();
    SetCameraPoses({ { Engine::Vector3(0.0f, 1.7f, -8.0f), Engine::Vector3(0.0f, 3.2f, 20.0f), 50.0f } });
}

void DemoUiScene::BuildBackground() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(35.0f, 150.0f), 1.1f);
    sun.SetShadowDistance(80.0f);
    CreateMeshObject("Floor", meshes.m_plane, MakePbr(kFloorColor, 0.0f, 0.8f), Engine::Vector3::Zero(), Engine::Vector3(240.0f, 1.0f, 240.0f));

    // 遠い柱: 奥へ 2 列。遠いほど空に近い色で、ぼけて見せる（被写界深度も霧も無いので、色で遠さを出す）
    constexpr std::size_t kPillarCount = 9;
    for (std::size_t row = 0; row < 2; ++row) {
        const float depth = row == 0 ? 34.0f : 58.0f;
        const float t = row == 0 ? 0.35f : 1.0f;
        const Engine::Vector4 color = kNearPillarColor + (kFarPillarColor - kNearPillarColor) * t;
        const std::shared_ptr<Engine::Material> material = MakePbr(color, 0.0f, 0.9f);
        for (std::size_t i = 0; i < kPillarCount; ++i) {
            const float x = (static_cast<float>(i) - (static_cast<float>(kPillarCount) - 1.0f) * 0.5f) * (row == 0 ? 9.0f : 13.0f) + (row == 0 ? 0.0f : 6.0f);
            const float height = row == 0 ? 14.0f : 20.0f;
            CreateMeshObject(std::format("Pillar{}_{}", row, i), meshes.m_cylinder, material, Engine::Vector3(x, height * 0.5f, depth),
                Engine::Vector3(1.6f, height, 1.6f));
        }
    }
}

void DemoUiScene::BuildSliceGroup() {
    const std::shared_ptr<Engine::Texture> frameTexture = GetServices().GetAssetManager().LoadTexture(kFrameTexturePath);
    // 同じ枠の絵で、大きさの違う 4 枚（細長い・正方形・大きい・小さい）、枠の倍率 0.5・1・2 の 3 枚、真ん中を描かない枠だけの 1 枚
    struct Spec {
        const char* m_name;
        Engine::Vector2 m_position;
        Engine::Vector2 m_size;
        float m_borderScale;
        bool m_shouldDrawCenter;
    };
    constexpr float kRowTop = 150.0f;
    constexpr float kRowBottom = -110.0f;
    const std::array<Spec, 8> specs = { {
        { "SliceWide", Engine::Vector2(-60.0f, kRowTop + 60.0f), Engine::Vector2(560.0f, 70.0f), 1.0f, true },
        { "SliceSquare", Engine::Vector2(-240.0f, kRowTop - 60.0f), Engine::Vector2(140.0f, 140.0f), 1.0f, true },
        { "SliceLarge", Engine::Vector2(40.0f, kRowTop - 60.0f), Engine::Vector2(360.0f, 150.0f), 1.0f, true },
        { "SliceSmall", Engine::Vector2(285.0f, kRowTop - 60.0f), Engine::Vector2(70.0f, 70.0f), 1.0f, true },
        { "SliceScaleHalf", Engine::Vector2(-240.0f, kRowBottom), Engine::Vector2(150.0f, 150.0f), 0.5f, true },
        { "SliceScaleOne", Engine::Vector2(-70.0f, kRowBottom), Engine::Vector2(150.0f, 150.0f), 1.0f, true },
        { "SliceScaleTwo", Engine::Vector2(100.0f, kRowBottom), Engine::Vector2(150.0f, 150.0f), 2.0f, true },
        { "SliceOutline", Engine::Vector2(270.0f, kRowBottom), Engine::Vector2(150.0f, 150.0f), 1.0f, false },
    } };
    for (const Spec& spec : specs) {
        Engine::GameObject& panel = CreateObject(spec.m_name);
        Engine::UiImage& image = panel.AddComponent<Engine::UiImage>();
        image.SetTexture(frameTexture);
        image.SetAnchors(Engine::Vector2(0.5f, 0.5f), Engine::Vector2(0.5f, 0.5f));
        image.SetColor(kPanelColor);
        m_slicePanels.push_back(SlicePanel{ panel.GetHandle(), spec.m_position, spec.m_size, spec.m_borderScale, spec.m_shouldDrawCenter });
    }
}

void DemoUiScene::BuildNestedGroup() {
    const std::shared_ptr<Engine::Texture> frameTexture = GetServices().GetAssetManager().LoadTexture(kFrameTexturePath);
    const std::shared_ptr<Engine::Font>& font = GetKit().m_uiFont;
    Engine::UiNineSlice slice;
    slice.m_left = kFrameBorder;
    slice.m_top = kFrameBorder;
    slice.m_right = kFrameBorder;
    slice.m_bottom = kFrameBorder;
    const auto createChild = [this](Engine::GameObject& parent, std::string name) -> Engine::GameObject& {
        Engine::GameObject& child = CreateObject(std::move(name));
        child.GetTransform().SetParent(&parent.GetTransform(), false);
        return child;
    };
    // 子のアンカーは親の四角に対する割合（親を回す・縮める・薄くすると、子が一緒に変わる）
    const auto setStretch = [](auto& ui, float minX, float minY, float maxX, float maxY) {
        ui.SetAnchors(Engine::Vector2(minX, minY), Engine::Vector2(maxX, maxY));
        ui.SetSizeDelta(Engine::Vector2(0.0f, 0.0f));
    };

    Engine::GameObject& parent = CreateObject("NestedParent");
    Engine::UiImage& parentImage = parent.AddComponent<Engine::UiImage>();
    parentImage.SetTexture(frameTexture);
    parentImage.SetNineSlice(slice);
    parentImage.SetAnchors(Engine::Vector2(0.5f, 0.5f), Engine::Vector2(0.5f, 0.5f));
    parentImage.SetColor(kPanelColor);
    m_nestedParent = parent.GetHandle();

    Engine::GameObject& label = createChild(parent, "NestedParentLabel");
    setStretch(AddFillText(label, font, 28.0f, kTextColor, L"親の板"), 0.05f, 0.82f, 0.95f, 0.97f);

    Engine::GameObject& child = createChild(parent, "NestedChild");
    Engine::UiImage& childImage = child.AddComponent<Engine::UiImage>();
    childImage.SetTexture(frameTexture);
    childImage.SetNineSlice(slice);
    childImage.SetColor(kChildPanelColor);
    setStretch(childImage, 0.08f, 0.38f, 0.92f, 0.8f);
    Engine::GameObject& childText = createChild(child, "NestedChildText");
    setStretch(AddFillText(childText, font, 30.0f, kTextColor, L"子の板と日本語の字"), 0.0f, 0.0f, 1.0f, 1.0f);

    Engine::UiNineSlice buttonSlice = slice;
    buttonSlice.m_borderScale = 0.75f;
    Engine::GameObject& button = createChild(parent, "NestedButton");
    Engine::UiImage& buttonImage = button.AddComponent<Engine::UiImage>();
    buttonImage.SetTexture(frameTexture);
    buttonImage.SetNineSlice(buttonSlice);
    buttonImage.SetColor(kButtonColors[0]);
    setStretch(buttonImage, 0.28f, 0.08f, 0.72f, 0.3f);
    Engine::GameObject& buttonText = createChild(button, "NestedButtonText");
    setStretch(AddFillText(buttonText, font, 26.0f, kTextColor, L"ボタン"), 0.0f, 0.0f, 1.0f, 1.0f);
}

void DemoUiScene::BuildAnchorGroup() {
    const std::shared_ptr<Engine::Texture> frameTexture = GetServices().GetAssetManager().LoadTexture(kFrameTexturePath);
    const std::shared_ptr<Engine::Font>& font = GetKit().m_uiFont;
    Engine::UiNineSlice slice;
    slice.m_left = kFrameBorder;
    slice.m_top = kFrameBorder;
    slice.m_right = kFrameBorder;
    slice.m_bottom = kFrameBorder;
    const auto createChild = [this](Engine::GameObject& parent, std::string name) -> Engine::GameObject& {
        Engine::GameObject& child = CreateObject(std::move(name));
        child.GetTransform().SetParent(&parent.GetTransform(), false);
        return child;
    };
    // 画面の角に付けた板（アンカーとピボットを角にそろえ、角から内へ margin だけ離す）
    constexpr float kMargin = 40.0f;
    const auto createCornerPanel = [&](std::string name, const Engine::Vector2& corner, const Engine::Vector2& size, const Engine::Vector4& color, bool shouldDrawCenter)
        -> Engine::GameObject& {
        Engine::GameObject& panel = CreateObject(std::move(name));
        Engine::UiImage& image = panel.AddComponent<Engine::UiImage>();
        image.SetTexture(frameTexture);
        Engine::UiNineSlice panelSlice = slice;
        panelSlice.m_shouldDrawCenter = shouldDrawCenter;
        image.SetNineSlice(panelSlice);
        image.SetAnchors(corner, corner);
        image.SetPivot(corner);
        image.SetAnchoredPosition(Engine::Vector2(corner.x < 0.5f ? kMargin : (corner.x > 0.5f ? -kMargin : 0.0f),
            corner.y < 0.5f ? kMargin : (corner.y > 0.5f ? -kMargin : 0.0f)));
        image.SetSizeDelta(size);
        image.SetColor(color);
        m_anchorObjects.push_back(panel.GetHandle());
        return panel;
    };

    // 左上: 体力の帯（枠の中に、7 割の長さの赤い帯と字）
    Engine::GameObject& health = createCornerPanel("AnchorHealth", Engine::Vector2(0.0f, 1.0f), Engine::Vector2(480.0f, 64.0f), kDarkPanelColor, true);
    Engine::GameObject& healthFill = createChild(health, "AnchorHealthFill");
    Engine::UiImage& fillImage = healthFill.AddComponent<Engine::UiImage>();
    fillImage.SetColor(kHealthColor);
    fillImage.SetAnchors(Engine::Vector2(0.04f, 0.28f), Engine::Vector2(0.6f, 0.72f));
    fillImage.SetSizeDelta(Engine::Vector2(0.0f, 0.0f));
    Engine::GameObject& healthText = createChild(health, "AnchorHealthText");
    Engine::UiText& healthLabel = AddFillText(healthText, font, 24.0f, kTextColor, L"体力 70 / 100");
    healthLabel.SetAnchors(Engine::Vector2(0.6f, 0.0f), Engine::Vector2(1.0f, 1.0f));
    healthLabel.SetWrapEnabled(false);

    // 右上: 地図の枠（真ん中を描かない枠と、中の暗い面と字）
    Engine::GameObject& map = createCornerPanel("AnchorMap", Engine::Vector2(1.0f, 1.0f), Engine::Vector2(280.0f, 280.0f), kPanelColor, false);
    Engine::GameObject& mapInner = createChild(map, "AnchorMapInner");
    Engine::UiImage& mapInnerImage = mapInner.AddComponent<Engine::UiImage>();
    mapInnerImage.SetColor(kDarkPanelColor);
    mapInnerImage.SetAnchors(Engine::Vector2(0.08f, 0.08f), Engine::Vector2(0.92f, 0.92f));
    mapInnerImage.SetSizeDelta(Engine::Vector2(0.0f, 0.0f));
    Engine::GameObject& mapText = createChild(mapInner, "AnchorMapText");
    AddFillText(mapText, font, 26.0f, kTextColor, L"地図");

    // 左下: 字の板
    Engine::GameObject& note = createCornerPanel("AnchorNote", Engine::Vector2(0.0f, 0.0f), Engine::Vector2(520.0f, 140.0f), kDarkPanelColor, true);
    Engine::GameObject& noteText = createChild(note, "AnchorNoteText");
    AddFillText(noteText, font, 24.0f, kTextColor, L"左下の角に付いた字の板。\n基準の解像度を替えても、角に付いたまま。", 18.0f);

    // 右下: 3 つの見た目のボタンの列（右の端から左へ並べる）
    constexpr float kButtonWidth = 200.0f;
    constexpr float kButtonGap = 20.0f;
    Engine::UiNineSlice buttonSlice = slice;
    buttonSlice.m_borderScale = 0.75f;
    for (std::size_t i = 0; i < kButtonLabels.size(); ++i) {
        Engine::GameObject& button = CreateObject(std::format("AnchorButton{}", i));
        Engine::UiImage& image = button.AddComponent<Engine::UiImage>();
        image.SetTexture(frameTexture);
        image.SetNineSlice(buttonSlice);
        image.SetAnchors(Engine::Vector2(1.0f, 0.0f), Engine::Vector2(1.0f, 0.0f));
        image.SetPivot(Engine::Vector2(1.0f, 0.0f));
        const std::size_t fromRight = kButtonLabels.size() - 1 - i;
        image.SetAnchoredPosition(Engine::Vector2(-kMargin - static_cast<float>(fromRight) * (kButtonWidth + kButtonGap), kMargin));
        image.SetSizeDelta(Engine::Vector2(kButtonWidth, 72.0f));
        image.SetColor(kButtonColors[i]);
        Engine::GameObject& text = createChild(button, std::format("AnchorButton{}Text", i));
        AddFillText(text, font, 26.0f, kTextColor, kButtonLabels[i]);
        m_anchorObjects.push_back(button.GetHandle());
    }

    // 真ん中: 題名のない字の板
    Engine::GameObject& center = createCornerPanel("AnchorCenter", Engine::Vector2(0.5f, 0.5f), Engine::Vector2(380.0f, 170.0f), kDarkPanelColor, true);
    Engine::GameObject& centerText = createChild(center, "AnchorCenterText");
    AddFillText(centerText, font, 26.0f, kTextColor, L"旅の支度はできましたか？\n門は日暮れに閉まります。", 18.0f);
}

void DemoUiScene::ApplyLayout() {
    const bool showsSlices = m_showMode == 0 || m_showMode == 1;
    const bool showsNested = m_showMode == 0 || m_showMode == 2;
    const bool showsAnchors = m_showMode == 0 || m_showMode == 3;
    // 1 つだけ見せるときは、画面の真ん中に大きく出す
    const float sliceScale = m_showMode == 1 ? kSoloScale : 1.0f;
    const Engine::Vector2 sliceCenter = m_showMode == 1 ? Engine::Vector2(0.0f, 0.0f) : kSliceGroupCenter;
    const float borderFactor = kBorderScaleFactors[m_borderScaleIndex];
    for (const SlicePanel& panel : m_slicePanels) {
        Engine::GameObject* object = Resolve(panel.m_handle);
        if (object == nullptr) {
            continue;
        }
        object->SetActive(showsSlices);
        Engine::UiImage& image = object->GetComponent<Engine::UiImage>();
        Engine::UiNineSlice slice;
        slice.m_left = kFrameBorder;
        slice.m_top = kFrameBorder;
        slice.m_right = kFrameBorder;
        slice.m_bottom = kFrameBorder;
        slice.m_borderScale = panel.m_borderScale * borderFactor * sliceScale;
        slice.m_shouldDrawCenter = panel.m_shouldDrawCenter;
        image.SetNineSlice(slice);
        image.SetAnchoredPosition(sliceCenter + panel.m_position * sliceScale);
        image.SetSizeDelta(panel.m_size * sliceScale);
    }

    if (Engine::GameObject* parent = Resolve(m_nestedParent)) {
        parent->SetActive(showsNested);
        const float nestedScale = m_showMode == 2 ? kSoloScale : 1.0f;
        const float shrink = m_nestedState == 2 ? kNestedShrink : 1.0f;
        Engine::UiImage& image = parent->GetComponent<Engine::UiImage>();
        image.SetAnchoredPosition(m_showMode == 2 ? Engine::Vector2(0.0f, 0.0f) : kNestedGroupCenter);
        image.SetSizeDelta(kNestedParentSize * (nestedScale * shrink));
        image.SetRotation(m_nestedState == 1 ? Engine::Math::ToRadians(kNestedRotationDegrees) : 0.0f);
        image.SetGroupAlpha(m_nestedState == 3 ? kNestedAlpha : 1.0f);
    }

    for (const Engine::GameObjectHandle handle : m_anchorObjects) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->SetActive(showsAnchors);
        }
    }
}

void DemoUiScene::UpdateStatus() {
    const Engine::Vector2 reference = m_isSmallReference ? kSmallReference : kLargeReference;
    ShowStatus(std::format(L"見せる物 {}、入れ子の親 {}、① の枠の倍率 × {}、基準の解像度 {} × {}", kShowModeNames[m_showMode], kNestedStateNames[m_nestedState],
        kBorderScaleFactors[m_borderScaleIndex], reference.x, reference.y));
}
