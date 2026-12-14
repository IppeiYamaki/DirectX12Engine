#include "Game/Scenes/Demo/DemoPathTraceReferenceScene.h"

#include <array>
#include <cstddef>
#include <format>

#include "Engine/Graphics/Material.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 板（灰色の拡散）と球（直径 kSphereScale。板の上に置く）。
    constexpr float kFloorSize = 12.0f;
    constexpr float kSphereScale = 1.2f;
    constexpr float kSphereY = kSphereScale * 0.5f;
    constexpr Engine::Vector4 kFloorColor(0.5f, 0.5f, 0.5f, 1.0f);
    constexpr Engine::Vector4 kDiffuseColor(0.8f, 0.8f, 0.8f, 1.0f);
    /// @brief 金属の球の色（銅の色）と粗さ（滑らかな方と粗い方）。
    constexpr Engine::Vector4 kMetalColor(0.95f, 0.64f, 0.45f, 1.0f);
    constexpr float kSmoothMetalRoughness = 0.3f;
    constexpr float kRoughMetalRoughness = 0.6f;
    const Engine::Vector3 kDiffuseSpherePosition(-1.6f, kSphereY, 0.0f);
    const Engine::Vector3 kSmoothMetalPosition(0.0f, kSphereY, 0.0f);
    const Engine::Vector3 kRoughMetalPosition(1.6f, kSphereY, 0.0f);
    /// @brief 太陽（斜め上の前から）。影は落とさず、環境光は 0（パストレースの PT2 の絵には、環境の光が無いので）。
    const Engine::Vector3 kSunDirection(0.4f, -1.0f, 0.5f);
    constexpr float kSunIntensity = 1.0f;
    /// @brief 点の光（左の手前の上。暖かい色）。
    const Engine::Vector3 kPointLightPosition(-1.0f, 1.8f, -1.2f);
    const Engine::Vector3 kPointLightColor(1.0f, 0.75f, 0.5f);
    constexpr float kPointLightIntensity = 2.0f;
    constexpr float kPointLightRange = 6.0f;
    /// @brief スポット（右の上から、粗い金属の球の足元へ。青みの色）。
    const Engine::Vector3 kSpotLightPosition(2.4f, 2.8f, -1.0f);
    const Engine::Vector3 kSpotLightTarget(1.4f, 0.0f, 0.2f);
    const Engine::Vector3 kSpotLightColor(0.55f, 0.7f, 1.0f);
    constexpr float kSpotLightIntensity = 4.0f;
    constexpr float kSpotLightRange = 8.0f;
    constexpr float kSpotLightAngleDegrees = 40.0f;
    constexpr float kSpotLightInnerAngleDegrees = 25.0f;
    /// @brief 表示（数字のキー 1〜2 の順）と、状態の文に出す名前。
    constexpr std::array<Engine::MaterialDebugView, 2> kViews = { Engine::MaterialDebugView::None, Engine::MaterialDebugView::LightingOnly };
    constexpr std::array<const wchar_t*, 2> kViewLabels = { L"通常", L"光だけ（基本色を灰色にする。パストレースの「光だけ（影なし）」と比べる）" };
} // namespace

DemoPathTraceReferenceScene::DemoPathTraceReferenceScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::PathTraceReference, context, L"パストレースの見本（直接光）", L"1: 通常　2: 光だけ") {}

PhotoRenderOverrides DemoPathTraceReferenceScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_materialDebugView = kViews[m_viewIndex];
    return overrides;
}

void DemoPathTraceReferenceScene::OnVariantKey(std::size_t index) {
    if (index >= kViews.size()) {
        return;
    }
    m_viewIndex = index;
    ShowStatus(std::format(L"表示: {}", kViewLabels[m_viewIndex]));
}

void DemoPathTraceReferenceScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetShadowCastingEnabled(false);
    sun.SetAmbientColor(Engine::Vector3(0.0f, 0.0f, 0.0f));
    sun.SetDebugLinesEnabled(false); // 光の向きの線は、比べる 2 枚の両方に重なるので出さない（Debug）

    CreateMeshObject("Floor", meshes.m_plane, MakePbr(kFloorColor, 0.0f, 1.0f), Engine::Vector3(0.0f, 0.0f, 0.0f), Engine::Vector3(kFloorSize, 1.0f, kFloorSize));
    const Engine::Vector3 sphereScale(kSphereScale, kSphereScale, kSphereScale);
    CreateMeshObject("DiffuseSphere", meshes.m_sphere, MakePbr(kDiffuseColor, 0.0f, 1.0f), kDiffuseSpherePosition, sphereScale);
    CreateMeshObject("SmoothMetalSphere", meshes.m_sphere, MakePbr(kMetalColor, 1.0f, kSmoothMetalRoughness), kSmoothMetalPosition, sphereScale);
    CreateMeshObject("RoughMetalSphere", meshes.m_sphere, MakePbr(kMetalColor, 1.0f, kRoughMetalRoughness), kRoughMetalPosition, sphereScale);

    // 点の光とスポット（影は落とさない）
    Engine::GameObject& pointObject = CreateObject("PointLight");
    pointObject.GetTransform().SetLocalPosition(kPointLightPosition);
    Engine::LightComponent& point = pointObject.AddComponent<Engine::LightComponent>();
    point.SetType(Engine::LightType::Point);
    point.SetColor(kPointLightColor);
    point.SetIntensity(kPointLightIntensity);
    point.SetRange(kPointLightRange);
    point.SetDebugLinesEnabled(false);

    Engine::GameObject& spotObject = CreateObject("SpotLight");
    spotObject.GetTransform().SetLocalPosition(kSpotLightPosition);
    spotObject.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSpotLightTarget - kSpotLightPosition, Engine::Vector3(0.0f, 0.0f, 1.0f)));
    Engine::LightComponent& spot = spotObject.AddComponent<Engine::LightComponent>();
    spot.SetType(Engine::LightType::Spot);
    spot.SetColor(kSpotLightColor);
    spot.SetIntensity(kSpotLightIntensity);
    spot.SetRange(kSpotLightRange);
    spot.SetSpotAngle(Engine::Math::ToRadians(kSpotLightAngleDegrees));
    spot.SetSpotInnerAngle(Engine::Math::ToRadians(kSpotLightInnerAngleDegrees));
    spot.SetDebugLinesEnabled(false);

    SetCameraPoses({
        { Engine::Vector3(0.0f, 2.4f, -5.6f), Engine::Vector3(0.0f, 0.5f, 0.0f), 45.0f },
        { Engine::Vector3(0.8f, 1.2f, -2.6f), Engine::Vector3(0.8f, kSphereY, 0.0f), 40.0f },
    });
}
