#include "Game/Scenes/Demo/DemoOutlineScene.h"

#include <format>
#include <memory>
#include <string>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/OutlineTechnique.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    const Engine::Vector3 kSunDirection(0.5f, -0.65f, 0.55f);
    constexpr Engine::Vector4 kOutlineColor(0.06f, 0.05f, 0.08f, 1.0f);
    constexpr float kOutlineSize = 3.0f;
} // namespace

DemoOutlineScene::DemoOutlineScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Outline, context, L"6 メッシュシェーダーの輪郭線", L"1: 輪郭線　2: 殻の作り方（メッシュシェーダー ⇄ 頂点シェーダー）") {}

void DemoOutlineScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, 1.4f);
    sun.SetShadowDistance(20.0f);

    CreateMeshObject("Ground", meshes.m_plane, MakeLit(Engine::Vector4(0.86f, 0.84f, 0.8f, 1.0f)), Engine::Vector3::Zero(), Engine::Vector3(40.0f, 1.0f, 40.0f));

    // Toon の材質に輪郭線を付ける（角のある形は、同じ位置の頂点の法線を平均した向きで押し出して、殻が割れないようにする）。on / off と殻の作り方は ApplyState が当てる
    const auto makeOutlined = [this](const Engine::Vector4& color, bool usesAveragedNormals) {
        std::shared_ptr<Engine::Material> material = MakeToon(color);
        material->SetOutlineColor(kOutlineColor);
        material->SetOutlineSize(kOutlineSize);
        material->SetOutlineAveragedNormalsEnabled(usesAveragedNormals);
        m_outlinedMaterials.push_back(material);
        return material;
    };

    Engine::GameObject& torus = CreateMeshObject("OutlineTorus", meshes.m_torus, makeOutlined(Engine::Vector4(0.95f, 0.55f, 0.3f, 1.0f), false),
        Engine::Vector3(-2.3f, 1.0f, 0.4f), Engine::Vector3(1.5f, 1.5f, 1.5f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-60.0f)));
    torus.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(20.0f));
    CreateMeshObject("OutlineBox", meshes.m_cube, makeOutlined(Engine::Vector4(0.35f, 0.65f, 0.9f, 1.0f), true), Engine::Vector3(2.3f, 0.6f, 0.6f),
        Engine::Vector3(1.2f, 1.2f, 1.2f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(32.0f)));
    CreateMeshObject("OutlineBoxSmall", meshes.m_cube, makeOutlined(Engine::Vector4(0.95f, 0.85f, 0.4f, 1.0f), true), Engine::Vector3(2.2f, 1.5f, 0.6f),
        Engine::Vector3(0.6f, 0.6f, 0.6f), Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(-18.0f)));
    CreateMeshObject("OutlineCylinder", meshes.m_cylinder, makeOutlined(Engine::Vector4(0.55f, 0.8f, 0.45f, 1.0f), true), Engine::Vector3(-0.9f, 0.5f, 1.8f),
        Engine::Vector3(0.8f, 1.0f, 0.8f));
    CreateMeshObject("OutlineSphere", meshes.m_sphere, makeOutlined(Engine::Vector4(0.9f, 0.5f, 0.7f, 1.0f), false), Engine::Vector3(1.0f, 0.5f, 1.9f),
        Engine::Vector3(1.0f, 1.0f, 1.0f));

    // 人形の置き場所（真ん中。カメラの方を向く）
    CreateDollSlot("DollSlot_Toon", Engine::Vector3(0.0f, 0.0f, 0.0f), Engine::Vector3(0.0f, 0.0f, -6.0f));

    SetCameraPoses({
        { Engine::Vector3(0.0f, 1.7f, -5.0f), Engine::Vector3(-0.05f, 0.85f, 0.6f), 43.0f },
        { Engine::Vector3(-4.2f, 1.6f, -3.4f), Engine::Vector3(-1.9f, 0.85f, 0.5f), 40.0f },
    });
    ApplyState();
}

void DemoOutlineScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isOutlineOn = !m_isOutlineOn;
    }
    else if (index == 1) {
        m_isMeshShader = !m_isMeshShader;
    }
    else {
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"輪郭線 {}　殻の作り方: {}", OnOff(m_isOutlineOn), m_isMeshShader ? L"メッシュシェーダー" : L"頂点シェーダー"));
}

void DemoOutlineScene::ApplyState() {
    for (const std::shared_ptr<Engine::Material>& material : m_outlinedMaterials) {
        material->SetOutlineEnabled(m_isOutlineOn);
        material->SetOutlineTechnique(m_isMeshShader ? Engine::OutlineTechnique::MeshShader : Engine::OutlineTechnique::VertexShader);
    }
}
