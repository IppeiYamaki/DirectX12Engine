#include "Game/Scenes/Demo/DemoPbrScene.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 球の並びの数（粗さ × 金属）、間隔、大きさ、並びの真ん中。
    constexpr std::size_t kGridCount = 5;
    constexpr float kGridSpacing = 1.05f;
    constexpr float kSphereScale = 0.9f;
    const Engine::Vector3 kGridCenter(0.0f, 2.6f, 0.0f);
    /// @brief 球の基本色（銅の色。金属の段では正面の反射の色、金属でない段では拡散の色になる）。
    constexpr Engine::Vector4 kSphereColor(0.95f, 0.64f, 0.45f, 1.0f);
    /// @brief 出っ張りの板（法線マップ、金属と粗さ、遮蔽の絵。DemoScene の PBR の見本と同じ絵）。
    constexpr std::string_view kBumpNormalTexturePath = "Textures/PbrBumpNormal.png";
    constexpr std::string_view kBumpMetallicRoughnessTexturePath = "Textures/PbrBumpMetallicRoughness.png";
    constexpr std::string_view kBumpOcclusionTexturePath = "Textures/PbrBumpOcclusion.png";
    const Engine::Vector3 kBoardPosition(5.6f, 1.6f, 0.4f);
    constexpr float kBoardSize = 2.6f;
    /// @brief 太陽（板の面をなでるように、横から低く当てる）。
    const Engine::Vector3 kSunDirection(0.9f, -0.32f, 0.3f);
    constexpr float kSunIntensity = 2.0f;
    /// @brief 材質の値の表示（数字のキー 1〜4 の順）と、状態の文に出す名前。
    constexpr std::array<Engine::MaterialDebugView, 4> kViews = { Engine::MaterialDebugView::None, Engine::MaterialDebugView::Normal, Engine::MaterialDebugView::Roughness,
        Engine::MaterialDebugView::Metallic };
    constexpr std::array<const wchar_t*, 4> kViewLabels = { L"通常（光を当てる）", L"法線（法線マップの後）", L"粗さ", L"金属" };
} // namespace

DemoPbrScene::DemoPbrScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Pbr, context, L"8 PBR と法線マップ", L"1: 通常　2: 法線　3: 粗さ　4: 金属（材質の値を色で見る）") {}

PhotoRenderOverrides DemoPbrScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_materialDebugView = kViews[m_viewIndex];
    return overrides;
}

void DemoPbrScene::OnVariantKey(std::size_t index) {
    if (index >= kViews.size()) {
        return;
    }
    m_viewIndex = index;
    ShowStatus(std::format(L"表示: {}", kViewLabels[m_viewIndex]));
}

void DemoPbrScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetShadowDistance(25.0f);

    // 床と、並びの後ろの壁（灰色。並びの影が落ちる）
    CreateMeshObject("Floor", meshes.m_plane, MakePbr(Engine::Vector4(0.5f, 0.5f, 0.52f, 1.0f), 0.0f, 0.8f), Engine::Vector3(2.5f, 0.0f, 1.0f),
        Engine::Vector3(24.0f, 1.0f, 16.0f));
    CreateMeshObject("BackWall", meshes.m_cube, MakePbr(Engine::Vector4(0.42f, 0.43f, 0.46f, 1.0f), 0.0f, 0.9f), Engine::Vector3(2.5f, 2.5f, 1.6f),
        Engine::Vector3(14.0f, 5.0f, 0.2f));

    // 粗さ × 金属の球の並び（左から右へ粗さ 0 → 1、下から上へ金属 0 → 1）
    for (std::size_t row = 0; row < kGridCount; ++row) {
        const float metallic = static_cast<float>(row) / static_cast<float>(kGridCount - 1);
        for (std::size_t column = 0; column < kGridCount; ++column) {
            const float roughness = static_cast<float>(column) / static_cast<float>(kGridCount - 1);
            const float half = static_cast<float>(kGridCount - 1) * 0.5f;
            const Engine::Vector3 position = kGridCenter + Engine::Vector3((static_cast<float>(column) - half) * kGridSpacing, (static_cast<float>(row) - half) * kGridSpacing, 0.0f);
            CreateMeshObject(std::format("Sphere_M{}_R{}", row, column), meshes.m_sphere, MakePbr(kSphereColor, metallic, roughness), position,
                Engine::Vector3(kSphereScale, kSphereScale, kSphereScale));
        }
    }

    // 出っ張りの板（立てて正面に向け、横からの低い光で凹凸の陰を出す）
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    auto boardMaterial = MakePbr(Engine::Vector4(0.8f, 0.8f, 0.82f, 1.0f), 1.0f, 1.0f);
    boardMaterial->SetNormalTexture(assets.LoadTexture(kBumpNormalTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetMetallicRoughnessTexture(assets.LoadTexture(kBumpMetallicRoughnessTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetOcclusionTexture(assets.LoadTexture(kBumpOcclusionTexturePath, Engine::TextureColorSpace::Data));
    CreateMeshObject("BumpBoard", meshes.m_plane, std::move(boardMaterial), kBoardPosition, Engine::Vector3(kBoardSize, 1.0f, kBoardSize),
        Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-90.0f)));

    SetCameraPoses({
        { Engine::Vector3(0.0f, 2.6f, -6.6f), kGridCenter, 50.0f },
        { Engine::Vector3(4.3f, 1.8f, -2.4f), kBoardPosition, 45.0f },
        { Engine::Vector3(-3.6f, 3.6f, -5.4f), kGridCenter, 45.0f },
    });
}
