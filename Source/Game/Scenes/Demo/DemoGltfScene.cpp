#include "Game/Scenes/Demo/DemoGltfScene.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>

#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Platform/SaveStore.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief リポジトリの glTF の見本（DemoScene と同じファイル）。
    constexpr std::string_view kSampleModelPaths[] = { "Models/GltfCrate/GltfCrate.glb", "Models/GltfPair/GltfPair.gltf", "Models/GltfPbr/GltfPbr.glb" };
    /// @brief 利用者のフォルダの、並べるモデルの一覧のファイル（SaveStore の名前と形式）。
    constexpr std::string_view kListName = "photo_gltf";
    constexpr std::string_view kListFormat = "photo_gltf";
    /// @brief 一覧から並べる数の上限（台が並びきる数）。
    constexpr std::size_t kMaxModelCount = 24;
    /// @brief 台の間隔、台の高さと直径、モデルを収める 1 辺。
    constexpr float kSpacing = 2.0f;
    constexpr float kPedestalHeight = 0.5f;
    constexpr float kPedestalDiameter = 1.5f;
    constexpr float kModelFitSize = 1.3f;
    const Engine::Vector3 kSunDirection(0.45f, -0.75f, 0.5f);

    [[nodiscard]] float MaxComponent(const Engine::Vector3& value) { return std::max(value.x, std::max(value.y, value.z)); }
} // namespace

DemoGltfScene::DemoGltfScene(const PhotoContext& context) : PhotoScene(PhotoSceneId::Gltf, context, L"12 glTF のモデル", L"1: 回す・止める") {}

std::vector<std::filesystem::path> DemoGltfScene::CollectModelPaths(Engine::SaveStore& saveStore) {
    std::vector<std::filesystem::path> paths;
    for (std::string_view path : kSampleModelPaths) {
        paths.emplace_back(path);
    }
    // 一覧のファイルが無ければ見本だけ（無いのはふつうなので、ログを出さない）
    if (!saveStore.HasFile(kListName)) {
        return paths;
    }
    const std::optional<Engine::SaveDocument> document = saveStore.TryLoad(kListName, kListFormat);
    if (!document.has_value()) {
        return paths; // 読めない理由は SaveStore が Warn で出す
    }
    const Engine::JsonValue* models = document->m_data.Find("models");
    if (models == nullptr || !models->IsArray()) {
        ENGINE_LOG_WARN("photo_gltf.json: data.models is not an array; only the sample models are shown.");
        return paths;
    }
    for (std::size_t i = 0; i < models->GetSize() && paths.size() < std::size(kSampleModelPaths) + kMaxModelCount; ++i) {
        const Engine::JsonValue* model = models->At(i);
        if (model != nullptr && model->IsString() && !model->GetString().empty()) {
            paths.emplace_back(std::u8string(reinterpret_cast<const char8_t*>(model->GetString().data()), model->GetString().size()));
        }
    }
    return paths;
}

std::vector<Engine::AssetRequest> DemoGltfScene::CollectPreloadRequests(Engine::SaveStore& saveStore) {
    std::vector<Engine::AssetRequest> requests;
    for (std::filesystem::path& path : CollectModelPaths(saveStore)) {
        requests.push_back({ Engine::AssetRequestKind::Model, std::move(path) });
    }
    return requests;
}

void DemoGltfScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, 1.6f);
    sun.SetShadowDistance(40.0f);

    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const std::vector<std::filesystem::path> paths = CollectModelPaths(GetServices().GetSaveStore());
    const std::size_t columns = static_cast<std::size_t>(std::ceil(std::sqrt(static_cast<float>(paths.size()))));
    const std::size_t rows = (paths.size() + columns - 1) / columns;
    const float width = static_cast<float>(columns - 1) * kSpacing;
    const float depth = static_cast<float>(rows - 1) * kSpacing;

    CreateMeshObject("Floor", meshes.m_plane, MakePbr(Engine::Vector4(0.6f, 0.6f, 0.62f, 1.0f), 0.0f, 0.85f), Engine::Vector3(0.0f, 0.0f, depth * 0.5f),
        Engine::Vector3(width + 30.0f, 1.0f, depth + 30.0f));

    for (std::size_t i = 0; i < paths.size(); ++i) {
        const std::size_t column = i % columns;
        const std::size_t row = i / columns;
        const Engine::Vector3 base(static_cast<float>(column) * kSpacing - width * 0.5f, 0.0f, static_cast<float>(row) * kSpacing);
        CreateMeshObject(std::format("Pedestal{}", i), meshes.m_cylinder, MakePbr(Engine::Vector4(0.82f, 0.8f, 0.76f, 1.0f), 0.0f, 0.6f),
            base + Engine::Vector3(0.0f, kPedestalHeight * 0.5f, 0.0f), Engine::Vector3(kPedestalDiameter, kPedestalHeight, kPedestalDiameter));

        // glTF の材質（基本色、金属と粗さ、法線マップ、発光、unlit）は、標準の Pbr のシェーダーで読めば .gltf と .glb から入る
        Engine::Model model = assets.LoadModel(paths[i], GetKit().m_pbrShader);
        if (model.m_mesh == nullptr) {
            continue; // 読めない理由は AssetManager が Error で出す
        }
        // 境界の箱を、台の上の 1 辺 kModelFitSize に収め、底を台の上の面に置く
        const Engine::Vector3 boundsMin = model.m_mesh->GetLocalBoundsMin();
        const Engine::Vector3 boundsMax = model.m_mesh->GetLocalBoundsMax();
        const float size = MaxComponent(boundsMax - boundsMin);
        const float scale = size > 1.0e-4f ? kModelFitSize / size : 1.0f;
        const Engine::Vector3 center = (boundsMin + boundsMax) * 0.5f;
        // 台の上の真ん中で回す（回す親は台の上の面の真ん中、モデルは子にして、境界の箱の真ん中を親の真上に合わせる）
        Engine::GameObject& pivot = CreateObject(std::format("GltfPivot{}", i));
        pivot.GetTransform().SetLocalPosition(base + Engine::Vector3(0.0f, kPedestalHeight, 0.0f));
        pivot.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(12.0f));
        m_pivots.push_back(pivot.GetHandle());
        Engine::GameObject& object = CreateObject(std::format("GltfModel{}", i));
        Engine::Transform& transform = object.GetTransform();
        transform.SetParent(&pivot.GetTransform(), false);
        transform.SetLocalScale(Engine::Vector3(scale, scale, scale));
        transform.SetLocalPosition(Engine::Vector3(-center.x * scale, -boundsMin.y * scale, -center.z * scale));
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(model.m_mesh);
        renderer.SetMaterials(model.m_materials);
    }

    const Engine::Vector3 target(0.0f, 0.8f, depth * 0.45f);
    const float distance = std::max(width, depth) * 0.75f + 3.4f;
    SetCameraPoses({
        { target + Engine::Vector3(0.0f, distance * 0.45f, -distance), target, 45.0f },
        { target + Engine::Vector3(distance * 0.6f, distance * 0.3f, -distance * 0.75f), target, 45.0f },
    });
}

void DemoGltfScene::OnVariantKey(std::size_t index) {
    if (index != 0) {
        return;
    }
    m_isSpinning = !m_isSpinning;
    for (const Engine::GameObjectHandle& handle : m_pivots) {
        if (Engine::GameObject* pivot = Resolve(handle)) {
            if (Spinner* spinner = pivot->FindComponent<Spinner>()) {
                spinner->SetEnabled(m_isSpinning);
            }
        }
    }
    ShowStatus(std::format(L"回す {}", OnOff(m_isSpinning)));
}
