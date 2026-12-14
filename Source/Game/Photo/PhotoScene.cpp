#include "Game/Photo/PhotoScene.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SceneViewCameraController.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoController.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSceneCatalog.h"

namespace {
    /// @brief 撮影のカメラの背景の色（空が描かれない所。空があれば見えない）。
    constexpr Engine::Vector4 kPhotoClearColor(0.62f, 0.66f, 0.72f, 1.0f);
    /// @brief 空の地面の色（地平線より下の色）。DemoScene と同じ値。
    constexpr Engine::Vector3 kPhotoSkyGroundColor(0.55f, 0.58f, 0.63f);
    /// @brief ブルームの閾値と強さ（DemoScene と同じ値。Engine の既定の強さ 0.5 は、線形の色ではにじみが強い）。
    constexpr float kPhotoBloomThreshold = 1.0f;
    constexpr float kPhotoBloomIntensity = 0.3f;
    /// @brief 見本のトゥーンのランプ（光の反対側にだけ影を付ける）。
    constexpr std::string_view kToonRampTexturePath = "Textures/ToonRamp.png";
    /// @brief カメラの操作の注視点の距離の下限（置き場所の位置と見る点が同じでも、0 を渡さない）。
    constexpr float kMinPivotDistance = 0.05f;
} // namespace

PhotoScene::PhotoScene(PhotoSceneId id, const PhotoContext& context, std::wstring heading, std::wstring keyHelp)
    : m_id(id), m_context(context), m_heading(std::move(heading)), m_keyHelp(std::move(keyHelp)) {
    ENGINE_ASSERT(context.m_kit != nullptr && context.m_controller != nullptr, "PhotoContext needs a kit and a controller.");
}

PhotoScene::~PhotoScene() {
    // 下ろす前に壊れた（読み込まずに捨てた）ときも、司令に残さない
    if (m_isAttached) {
        m_context.m_controller->Detach(*this);
    }
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> PhotoScene::CreateFreshCopy() const { return CreatePhotoScene(m_id, m_context); }
#endif

void PhotoScene::HandleVariantKey(std::size_t index) { OnVariantKey(index); }

void PhotoScene::NextCamera() {
    if (m_cameraPoses.empty()) {
        return;
    }
    // 今の置き場所の番号は、Debug の窓の「撮影」の見出しに出る（GetCameraPoseIndex）
    m_cameraPoseIndex = (m_cameraPoseIndex + 1) % m_cameraPoses.size();
    ApplyCameraPose();
}

void PhotoScene::OnLoad() {
    // カメラ（ブルーム、空、ディザ）。トーンマップと露出は Engine の既定のまま（派生が GetCamera で直す）
    Engine::GameObject& camera = CreateObject("MainCamera");
    m_camera = camera.GetHandle();
    Engine::CameraComponent& component = camera.AddComponent<Engine::CameraComponent>();
    component.SetClearColor(kPhotoClearColor);
    if (UsesSky()) {
        component.SetBloomEnabled(true);
        component.SetBloomThreshold(kPhotoBloomThreshold);
        component.SetBloomIntensity(kPhotoBloomIntensity);
        component.SetDitherEnabled(true);
        camera.AddComponent<Engine::SkyComponent>().SetGroundColor(kPhotoSkyGroundColor);
    }
    // マウスとキーボードでカメラを動かす（README の「カメラの操作」。Debug では、Game の窓の絵の上で、再生の間に動く。動かした後も、C で置き場所へ戻れる）
    camera.AddComponent<Engine::SceneViewCameraController>();

    BuildScene();

    // 数字のキーを読む司令に自分を登録する（下ろすときに外す）
    m_context.m_controller->Attach(*this);
    m_isAttached = true;
}

void PhotoScene::OnUnload() {
    if (m_isAttached) {
        m_context.m_controller->Detach(*this);
        m_isAttached = false;
    }
}

void PhotoScene::SetCameraPoses(std::vector<PhotoCameraPose> poses) {
    m_cameraPoses = std::move(poses);
    m_cameraPoseIndex = 0;
    ApplyCameraPose();
}

void PhotoScene::ApplyCameraPose() {
    Engine::GameObject* camera = Resolve(m_camera);
    if (camera == nullptr || m_cameraPoses.empty()) {
        return;
    }
    const PhotoCameraPose& pose = m_cameraPoses[m_cameraPoseIndex];
    camera->GetTransform().SetLocalPosition(pose.m_position);
    camera->GetTransform().LookAt(pose.m_target);
    camera->GetComponent<Engine::CameraComponent>().SetFieldOfView(Engine::Math::ToRadians(pose.m_fieldOfViewDegrees));
    // カメラの操作の注視点（回り込みと寄るの中心）は、見ている点にする
    camera->GetComponent<Engine::SceneViewCameraController>().SetPivotDistance(std::max(kMinPivotDistance, (pose.m_target - pose.m_position).Length()));
}

Engine::CameraComponent& PhotoScene::GetCamera() { return GetCameraObject().GetComponent<Engine::CameraComponent>(); }

Engine::GameObject& PhotoScene::GetCameraObject() {
    Engine::GameObject* camera = Resolve(m_camera);
    ENGINE_ASSERT(camera != nullptr, "PhotoScene::GetCameraObject is called before OnLoad.");
    return *camera;
}

Engine::LightComponent& PhotoScene::CreateSun(const Engine::Vector3& direction, float intensity) {
    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(direction, Engine::Vector3::Up()));
    Engine::LightComponent& light = sun.AddComponent<Engine::LightComponent>();
    light.SetIntensity(intensity);
    return light;
}

Engine::Vector3 PhotoScene::ComputeSunlightDirection(float elevationDegrees, float azimuthDegrees) {
    const float elevation = Engine::Math::ToRadians(elevationDegrees);
    const float azimuth = Engine::Math::ToRadians(azimuthDegrees);
    const Engine::Vector3 towardSun(std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth));
    return -towardSun;
}

Engine::GameObject& PhotoScene::CreateMeshObject(std::string name, const std::shared_ptr<Engine::Mesh>& mesh, std::shared_ptr<Engine::Material> material,
    const Engine::Vector3& position, const Engine::Vector3& scale, const Engine::Quaternion& rotation) {
    Engine::GameObject& object = CreateObject(std::move(name));
    Engine::Transform& transform = object.GetTransform();
    transform.SetLocalPosition(position);
    transform.SetLocalRotation(rotation);
    transform.SetLocalScale(scale);
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(mesh);
    renderer.SetMaterial(std::move(material));
    return object;
}

std::shared_ptr<Engine::Material> PhotoScene::MakeLit(const Engine::Vector4& color) const { return std::make_shared<Engine::Material>(GetKit().m_litShader, color); }

std::shared_ptr<Engine::Material> PhotoScene::MakePbr(const Engine::Vector4& color, float metallic, float roughness) const {
    auto material = std::make_shared<Engine::Material>(GetKit().m_pbrShader, color);
    material->SetMetallic(metallic);
    material->SetRoughness(roughness);
    return material;
}

std::shared_ptr<Engine::Material> PhotoScene::MakeToon(const Engine::Vector4& color) {
    auto material = std::make_shared<Engine::Material>(GetKit().m_toonShader, color);
    material->SetToonTexture(GetServices().GetAssetManager().LoadTexture(kToonRampTexturePath));
    return material;
}

Engine::GameObjectHandle PhotoScene::CreateDollSlot(std::string name, const Engine::Vector3& position, const Engine::Vector3& facing) {
    Engine::GameObject& slot = CreateObject(std::move(name));
    slot.GetTransform().SetLocalPosition(position);
    slot.GetTransform().LookAt(Engine::Vector3(facing.x, position.y, facing.z));
    return slot.GetHandle();
}
