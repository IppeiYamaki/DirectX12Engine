#include "Game/Scenes/Demo/DemoClassroomScene.h"

#include <array>
#include <format>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Platform/SaveStore.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 利用者のフォルダの、部屋のモデルのパスを書くファイル（SaveStore の名前と形式）。
    constexpr std::string_view kConfigName = "photo_classroom";
    constexpr std::string_view kConfigFormat = "photo_classroom";

    // 光と位置は、書き出しの台本（LT12 の tests/tools/export_classroom.py）が元の .blend から書き出した classroom_scene.json の値（FW12 の座標）
    /// @brief 太陽（元の .blend の sun の向き。窓から差す）。
    const Engine::Vector3 kSunDirection(0.87f, -0.48f, -0.08f);
    constexpr float kSunIntensity = 3.0f;
    /// @brief 空から作る環境の光の強さ（9e1c。窓から入る空の光と、壁や床から返る光の代わり。Pbr の材質の拡散と鏡面を照らす）。
    constexpr float kEnvironmentIntensity = 1.0f;
    /// @brief 環境光の色（環境の光を使わない Toon と、環境の光の強さを 0 にしたときの明るさ）。
    const Engine::Vector3 kAmbientColor(0.16f, 0.17f, 0.2f);
    constexpr float kExposure = 1.0f;
    /// @brief 天井の蛍光灯（元の .blend の点光源 6 個。高さ 2.31 m の笠の少し下から下へ）。
    constexpr std::array<float, 2> kLampX = { -1.99f, 0.6f };
    constexpr std::array<float, 3> kLampZ = { 2.73f, 0.67f, -1.41f };
    constexpr float kLampHeight = 2.25f;
    const Engine::Vector3 kLampColor(1.0f, 0.95f, 0.88f);
    constexpr float kLampIntensity = 1.5f;
    /// @brief 黒板の灯り（元の .blend の面光源 blackBoard_light の位置）。
    const Engine::Vector3 kBoardLampPosition(-0.9f, 1.98f, -3.0f);
    /// @brief 窓ぎわの補いの灯り（元の .blend の窓の外の面光源 exterior_fillLight の代わり。窓の内側から部屋の奥へ弱く）。
    constexpr std::array<float, 3> kWindowFillZ = { 2.4f, 0.5f, -1.4f };
    constexpr float kWindowFillX = -3.6f;
    constexpr float kWindowFillIntensity = 0.6f;
} // namespace

DemoClassroomScene::DemoClassroomScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Classroom, context, L"Classroom（ページの頭の絵とサムネイル）",
          L"1: レイの影 ⇄ シャドウマップ　2: 遮蔽（AO）　3: 出口の曲線（S 字 ⇄ 切るだけ）　4: MSAA（4x ⇄ なし）") {}

std::optional<std::filesystem::path> DemoClassroomScene::FindModelPath(Engine::SaveStore& saveStore) {
    if (!saveStore.HasFile(kConfigName)) {
        return std::nullopt;
    }
    const std::optional<Engine::SaveDocument> document = saveStore.TryLoad(kConfigName, kConfigFormat);
    if (!document.has_value()) {
        return std::nullopt; // 読めない理由は SaveStore が Warn で出す
    }
    const Engine::JsonValue* model = document->m_data.Find("model");
    if (model == nullptr || !model->IsString() || model->GetString().empty()) {
        ENGINE_LOG_WARN("photo_classroom.json: data.model is not a non-empty string; the classroom is not placed.");
        return std::nullopt;
    }
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(model->GetString().data()), model->GetString().size()));
}

PhotoRenderOverrides DemoClassroomScene::GetRenderOverrides() const {
    PhotoRenderOverrides overrides;
    overrides.m_msaaSampleCount = m_isMsaaOn ? 4u : 1u;
    return overrides;
}

void DemoClassroomScene::BuildScene() {
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetShadowDistance(30.0f);
    sun.SetAmbientColor(kAmbientColor);
    m_sun = sun.GetGameObject().GetHandle();
    CreateLamps();

    Engine::CameraComponent& camera = GetCamera();
    camera.SetExposure(kExposure);
    // 空から作る環境の光（9e1c）。部屋の中も外の空の光で照らすので、日の当たらない所と天井が暗くなりすぎない
    Engine::SkyComponent& sky = camera.GetGameObject().GetComponent<Engine::SkyComponent>();
    sky.SetEnvironmentLightingEnabled(true);
    sky.SetEnvironmentIntensity(kEnvironmentIntensity);

    // 人形の置き場所（教室の真ん中の通路と、教卓の前。FBX と VRM の読み込みが入ったら置く）
    CreateDollSlot("DollSlot_Aisle", Engine::Vector3(-0.7f, 0.0f, 1.6f), Engine::Vector3(-2.6f, 0.0f, 4.5f));
    CreateDollSlot("DollSlot_Teacher", Engine::Vector3(0.2f, 0.0f, -2.2f), Engine::Vector3(-1.0f, 0.0f, 3.0f));

    // カメラの置き場所: 1 は元の .blend のカメラ（renderCam。いつもの Classroom の絵）
    SetCameraPoses({
        { Engine::Vector3(-2.58f, 1.09f, 4.47f), Engine::Vector3(-1.82f, 1.13f, 1.56f), 39.6f },
        { Engine::Vector3(1.6f, 1.6f, 4.6f), Engine::Vector3(-1.5f, 1.0f, -2.5f), 50.0f },
        { Engine::Vector3(-2.0f, 1.3f, 1.8f), Engine::Vector3(-3.4f, 0.7f, -0.5f), 45.0f },
        { Engine::Vector3(0.9f, 1.6f, -2.6f), Engine::Vector3(-3.0f, 1.0f, 3.0f), 50.0f },
    });

    // 部屋のモデルを裏で読む（読み終えたフレームに OnUpdate が置く）
    m_modelPath = FindModelPath(GetServices().GetSaveStore());
    if (m_modelPath.has_value()) {
        const std::array<Engine::AssetRequest, 1> requests = { Engine::AssetRequest{ Engine::AssetRequestKind::Model, *m_modelPath } };
        m_preload = GetServices().GetAssetManager().RequestPreload(requests);
        ShowStatus(L"読み込み中（部屋のモデルを裏で読んでいる）");
    }
    else {
        ENGINE_LOG_WARN("DemoClassroomScene: photo_classroom.json is not found in the user data folder; only the sky is shown. See README (Photo scenes).");
        ShowStatus(L"部屋のモデルが無い: 利用者のフォルダの photo_classroom.json に { \"format\": \"photo_classroom\", \"version\": 1, \"data\": { \"model\": "
                   L"\"Private/Classroom/Classroom.gltf\" } } の形で書く（README の「撮影用の Scene」の節）");
    }
    ApplyState();
}

void DemoClassroomScene::CreateLamps() {
    const auto createSpot = [this](std::string name, const Engine::Vector3& position, const Engine::Vector3& target, float intensity, float range, float angleDegrees) {
        Engine::GameObject& lamp = CreateObject(std::move(name));
        lamp.GetTransform().SetLocalPosition(position);
        lamp.GetTransform().LookAt(target);
        Engine::LightComponent& light = lamp.AddComponent<Engine::LightComponent>();
        light.SetType(Engine::LightType::Spot);
        light.SetColor(kLampColor);
        light.SetIntensity(intensity);
        light.SetRange(range);
        light.SetSpotAngle(Engine::Math::ToRadians(angleDegrees));
        light.SetSpotInnerAngle(Engine::Math::ToRadians(angleDegrees * 0.45f));
    };
    // 天井の蛍光灯 6 個（真下を向けると向きが決まらないので、少しだけ前へ傾ける）
    int index = 0;
    for (const float x : kLampX) {
        for (const float z : kLampZ) {
            createSpot(std::format("CeilingLamp{}", index++), Engine::Vector3(x, kLampHeight, z), Engine::Vector3(x, 0.0f, z + 0.4f), kLampIntensity, 6.0f, 150.0f);
        }
    }
    // 黒板の灯り（黒板へ斜め下に）
    createSpot("BoardLamp", kBoardLampPosition, kBoardLampPosition + Engine::Vector3(0.0f, -1.0f, -0.6f), 1.2f, 4.0f, 110.0f);
    // 窓ぎわの補いの灯り（窓の内側から部屋の奥へ、弱く広く）
    index = 0;
    for (const float z : kWindowFillZ) {
        createSpot(std::format("WindowFill{}", index++), Engine::Vector3(kWindowFillX, 2.2f, z), Engine::Vector3(kWindowFillX + 3.0f, 0.6f, z), kWindowFillIntensity, 7.0f, 140.0f);
    }
}

void DemoClassroomScene::OnUpdate([[maybe_unused]] float deltaTime) {
    if (!m_isRoomPlaced && m_modelPath.has_value() && m_preload.IsValid() && m_preload.IsComplete()) {
        PlaceRoom();
    }
}

void DemoClassroomScene::PlaceRoom() {
    m_isRoomPlaced = true;
    // 裏で読み終えたので、キャッシュから受け取る（読めなかった理由は AssetManager が Error で出してある）
    Engine::Model model = GetServices().GetAssetManager().LoadModel(*m_modelPath, GetKit().m_pbrShader);
    if (model.m_mesh == nullptr) {
        ShowStatus(L"部屋のモデルを読めなかった（ログの Error を見る）");
        return;
    }
    Engine::GameObject& room = CreateObject("Classroom");
    Engine::MeshRenderer& renderer = room.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(model.m_mesh);
    renderer.SetMaterials(model.m_materials);
    ApplyState();
}

void DemoClassroomScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        m_isRayTraced = !m_isRayTraced;
        break;
    case 1:
        m_isAoOn = !m_isAoOn;
        break;
    case 2:
        m_isFilmic = !m_isFilmic;
        break;
    case 3:
        m_isMsaaOn = !m_isMsaaOn;
        break;
    default:
        return;
    }
    ApplyState();
}

void DemoClassroomScene::ApplyState() {
    Engine::CameraComponent& camera = GetCamera();
    camera.SetAmbientOcclusionEnabled(m_isAoOn);
    camera.SetToneMappingMode(m_isFilmic ? Engine::ToneMappingMode::Filmic : Engine::ToneMappingMode::None);
    if (Engine::GameObject* sun = Resolve(m_sun)) {
        sun->GetComponent<Engine::LightComponent>().SetShadowTechnique(m_isRayTraced ? Engine::ShadowTechnique::RayTraced : Engine::ShadowTechnique::ShadowMap);
    }
    if (m_modelPath.has_value() && !m_isRoomPlaced) {
        return; // 読み込み中の文のまま
    }
    if (!m_modelPath.has_value()) {
        return; // 書き方の案内のまま
    }
    ShowStatus(std::format(L"影: {}　遮蔽（AO） {}　出口の曲線: {}　MSAA {}", m_isRayTraced ? L"レイの影" : L"シャドウマップ", OnOff(m_isAoOn),
        m_isFilmic ? L"S 字" : L"切るだけ", m_isMsaaOn ? L"4x" : L"なし"));
}
