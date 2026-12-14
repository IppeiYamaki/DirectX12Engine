#include "Game/Scenes/Tests/InertializationTestScene.h"

#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Animation/ModelMorphs.h"
#include "Engine/Graphics/Animation/ModelPhysics.h"
#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/MotionSwitcher.h"

namespace {
    /// @brief 人形のモデルと、手を振るモーション（DemoScene と同じ資産）。
    constexpr std::string_view kDollModelPath = "Models/PmxDoll/PmxDoll.pmx";
    constexpr std::string_view kDollMotionPath = "Models/PmxDoll/PmxDollWave.vmd";
    /// @brief 切り替える秒数（混ぜと慣性化で同じ値にして比べる）。
    constexpr float kSwitchSeconds = 0.5f;
    /// @brief 人形の左右の位置（m。左が混ぜ、右が慣性化）と、カメラの位置と見る点（m。人形の正面の少し上から、2 体が入る所）。
    constexpr float kDollOffsetX = 0.6f;
    constexpr Engine::Vector3 kCameraPosition(0.0f, 1.0f, -3.2f);
    constexpr Engine::Vector3 kCameraTarget(0.0f, 0.8f, 0.0f);
    /// @brief 背景の色。
    constexpr Engine::Vector4 kClearColor(0.18f, 0.2f, 0.24f, 1.0f);
} // namespace

InertializationTestScene::InertializationTestScene(std::shared_ptr<Engine::Shader> toonShader) : m_toonShader(std::move(toonShader)) {}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> InertializationTestScene::CreateFreshCopy() const { return std::make_unique<InertializationTestScene>(m_toonShader); }
#endif

void InertializationTestScene::OnLoad() {
    Engine::GameObject& camera = CreateObject("InertializationCamera");
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(kCameraTarget);
    camera.AddComponent<Engine::CameraComponent>().SetClearColor(kClearColor);

    Engine::GameObject& sun = CreateObject("InertializationSun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(Engine::Vector3(0.4f, -1.0f, 0.6f), Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();

    // カメラから見て左の人形が混ぜ、右の人形が慣性化
    CreateDoll("InertializationCrossFade", -kDollOffsetX, false);
    CreateDoll("InertializationInertialize", kDollOffsetX, true);
}

void InertializationTestScene::CreateDoll(const char* name, float x, bool isInertial) {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    Engine::Model model = assets.LoadModel(kDollModelPath, m_toonShader);
    std::shared_ptr<const Engine::ModelSkeleton> skeleton = model.m_mesh != nullptr ? model.m_mesh->FindSkeleton() : nullptr;
    std::shared_ptr<const Engine::ModelMorphs> morphs = model.m_mesh != nullptr ? model.m_mesh->FindMorphs() : nullptr;
    std::shared_ptr<const Engine::ModelPhysics> physics = model.m_mesh != nullptr ? model.m_mesh->FindPhysics() : nullptr;

    Engine::GameObject& doll = CreateObject(name);
    doll.GetTransform().SetLocalPosition(Engine::Vector3(x, 0.0f, 0.0f));
    // モデルの前（+Z）を、カメラの方へ向ける（同じ高さの点を向くので傾かない）
    doll.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, 0.0f, kCameraPosition.z));
    Engine::MeshRenderer& renderer = doll.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(model.m_mesh));
    renderer.SetMaterials(std::move(model.m_materials));

    Engine::Animator& animator = doll.AddComponent<Engine::Animator>();
    animator.SetSkeleton(std::move(skeleton));
    animator.SetMorphs(std::move(morphs));
    animator.SetPhysics(std::move(physics));
    std::shared_ptr<const Engine::MotionClip> motion = assets.LoadMotion(kDollMotionPath);
    animator.SetMotion(motion);
    animator.SetMotionLooping(true);
    animator.PlayMotion();

    // PmxDollWave と「なし」を、同じ秒数で切り替える（左は混ぜ、右は慣性化。インスペクターの欄で、どちらも替えられる）
    std::vector<MotionSwitcher::Choice> choices = { { "PmxDollWave", std::move(motion) }, { "なし", nullptr } };
    MotionSwitcher& switcher = doll.AddComponent<MotionSwitcher>(std::move(choices), 0, kSwitchSeconds);
    switcher.SetTransition(isInertial ? MotionSwitcher::Transition::Inertialize : MotionSwitcher::Transition::CrossFade);
}
