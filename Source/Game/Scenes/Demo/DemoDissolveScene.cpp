#include "Game/Scenes/Demo/DemoDissolveScene.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/ShaderDesc.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Components/DissolveSample.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 溶けるシェーダー（DemoScene の見本と同じ組。.cso はビルドが実行ファイルの隣の Assets/Shaders に出す）。
    constexpr std::string_view kDissolveVertexShaderPath = "EngineAssets/Shaders/LitVS.hlsl";
    constexpr std::string_view kDissolveSkinnedVertexShaderPath = "EngineAssets/Shaders/LitSkinnedVS.hlsl";
    constexpr std::string_view kDissolvePixelShaderPath = "DissolvePS.hlsl";
    constexpr std::string_view kDissolveRayTracedShadowPixelShaderPath = "DissolveRtShadowPS.hlsl";

    /// @brief 3 つの物の、溶け方の時間のずらし（DissolveSample の周期 5 秒の 3 分の 1 ずつ。いつ止めても、3 つの溶け方が違う）と、置き場所。
    constexpr std::array<float, 3> kElapsedSeconds = { 0.0f, 5.0f / 3.0f, 10.0f / 3.0f };
    constexpr std::array<Engine::Vector3, 3> kPositions = { Engine::Vector3(-1.9f, 0.9f, 0.0f), Engine::Vector3(0.0f, 0.9f, 0.3f), Engine::Vector3(1.9f, 0.9f, 0.0f) };

    const Engine::Vector3 kSunDirection(0.4f, -0.75f, 0.55f);
    constexpr float kSunIntensity = 1.3f;
} // namespace

DemoDissolveScene::DemoDissolveScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Dissolve, context, L"11 ゲーム側のシェーダー（溶ける見本）", L"1: 溶けるシェーダー ⇄ 元の Lit　2: 回す・止める") {}

void DemoDissolveScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(kSunDirection, kSunIntensity);
    sun.SetShadowDistance(15.0f);

    // 暗めの床（光る縁が目立つように）
    CreateMeshObject("Floor", meshes.m_plane, MakePbr(Engine::Vector4(0.22f, 0.23f, 0.26f, 1.0f), 0.0f, 0.7f), Engine::Vector3(0.0f, 0.0f, 2.0f),
        Engine::Vector3(20.0f, 1.0f, 20.0f));

    Engine::AssetManager& assets = GetServices().GetAssetManager();
    Engine::ShaderDesc desc;
    desc.m_vertexShader = kDissolveVertexShaderPath;
    desc.m_pixelShader = kDissolvePixelShaderPath;
    desc.m_skinnedVertexShader = kDissolveSkinnedVertexShaderPath;
    desc.m_rayTracedShadowPixelShader = kDissolveRayTracedShadowPixelShaderPath;
    const std::shared_ptr<Engine::Shader> dissolveShader = assets.LoadShader(desc);

    // 球、トーラス、箱（Lit の色。溶けるシェーダーは Lit の光の式）
    const std::array<std::shared_ptr<Engine::Mesh>, 3> shapes = { meshes.m_sphere, meshes.m_torus, meshes.m_cube };
    const std::array<Engine::Vector3, 3> scales = { Engine::Vector3(1.4f, 1.4f, 1.4f), Engine::Vector3(1.3f, 1.3f, 1.3f), Engine::Vector3(1.1f, 1.1f, 1.1f) };
    const std::array<Engine::Vector4, 3> colors = { Engine::Vector4(0.75f, 0.78f, 0.85f, 1.0f), Engine::Vector4(0.3f, 0.45f, 0.75f, 1.0f),
        Engine::Vector4(0.8f, 0.72f, 0.55f, 1.0f) };
    const std::array<std::string_view, 3> names = { "DissolveSphere", "DissolveTorus", "DissolveBox" };
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        const Engine::Quaternion rotation = i == 1 ? Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(-60.0f))
                                                   : Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), Engine::Math::ToRadians(35.0f));
        auto material = MakeLit(colors[i]);
        material->SetSpecularEnabled(true);
        Engine::GameObject& object = CreateMeshObject(std::string(names[i]), shapes[i], std::move(material), kPositions[i], scales[i], rotation);
        object.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(15.0f));
        if (dissolveShader != nullptr) {
            DissolveSample& sample = object.AddComponent<DissolveSample>(dissolveShader, true);
            sample.SetElapsedSeconds(kElapsedSeconds[i]);
            // 溶けている間は影を落とさない（影の絵は溶ける模様を知らないシェーダーで描くので、溶けた所にも元の形の影が落ちる。ApplyState が切り替える）
            object.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);
        }
        m_objects[i] = object.GetHandle();
    }

    SetCameraPoses({
        { Engine::Vector3(0.0f, 2.0f, -5.0f), Engine::Vector3(0.0f, 0.8f, 0.2f), 45.0f },
        { Engine::Vector3(0.6f, 1.3f, -2.2f), Engine::Vector3(0.0f, 0.9f, 0.3f), 40.0f },
    });
}

void DemoDissolveScene::OnVariantKey(std::size_t index) {
    if (index == 0) {
        m_isDissolveOn = !m_isDissolveOn;
    }
    else if (index == 1) {
        m_isSpinning = !m_isSpinning;
    }
    else {
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"シェーダー: {}　回す {}", m_isDissolveOn ? L"溶ける（Game のシェーダー）" : L"元の Lit", OnOff(m_isSpinning)));
}

void DemoDissolveScene::ApplyState() {
    for (const Engine::GameObjectHandle& handle : m_objects) {
        Engine::GameObject* object = Resolve(handle);
        if (object == nullptr) {
            continue;
        }
        // 溶けるシェーダーを読めなかったときは DissolveSample が無い（元の Lit のまま）
        if (DissolveSample* sample = object->FindComponent<DissolveSample>()) {
            sample->SetDissolveEnabled(m_isDissolveOn);
            // 溶けている間は影を落とさない（元の Lit に戻したら落とす）
            object->GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(!m_isDissolveOn);
        }
        if (Spinner* spinner = object->FindComponent<Spinner>()) {
            spinner->SetEnabled(m_isSpinning);
        }
    }
}
