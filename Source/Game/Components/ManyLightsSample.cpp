#include "Game/Components/ManyLightsSample.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <format>
#include <iterator>
#include <string>
#include <vector>

#include "Engine/Render/ShaderConstants.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/MathConstants.h"

namespace {
    // 置ける光の数の上限は、1 つの視点で使える数と同じ（ManyLightsSample.h の注釈）
    static_assert(ManyLightsSample::kMaxLightCount == Engine::kMaxVisiblePunctualLights, "ManyLightsSample::kMaxLightCount must match Engine::kMaxVisiblePunctualLights.");

    /// @brief 光が回る円の半径（m）と、回る速さ（ラジアン毎秒）の範囲。
    constexpr float kMinOrbitRadius = 0.1f;
    constexpr float kMaxOrbitRadius = 0.35f;
    constexpr float kMinOrbitSpeed = 0.4f;
    constexpr float kMaxOrbitSpeed = 1.4f;

    /// @brief 番号から値を作るときの、値の種類（同じ番号でも、種類ごとに別の値になる）。
    enum class SeedChannel : std::uint32_t {
        PositionX,
        PositionY,
        PositionZ,
        Hue,
        OrbitRadius,
        OrbitSpeed,
        OrbitPhase,
        OrbitDirection,
    };

    /// @brief 番号と種類から、0 以上 1 未満の決まった値を作る（同じ引数なら、いつも同じ値。乱数の代わり）。
    /// @note  黄金比の定数（2³² ÷ φ と、その 64 ビットの値の下の半分）の掛け算と、上の桁を下へ折り返す xor を重ねて混ぜる。見本の散らばりに足りる質でよい。
    [[nodiscard]] float MakeUnitValue(std::uint32_t index, SeedChannel channel) {
        std::uint32_t value = (index + 1u) * 0x9E3779B9u + (static_cast<std::uint32_t>(channel) + 1u) * 0x7F4A7C15u;
        value ^= value >> 15;
        value *= 0x9E3779B9u;
        value ^= value >> 13;
        value *= 0x7F4A7C15u;
        value ^= value >> 16;
        return static_cast<float>(value >> 8) * (1.0f / 16777216.0f); // 上の 24 ビット（float がそのまま持てる桁）を 0〜1 にする
    }

    /// @brief 色相（0〜1）の、彩度と明るさが 1 の色（見た目の色。赤 → 黄 → 緑 → 水色 → 青 → 赤紫 → 赤の順に回る）。
    [[nodiscard]] Engine::Vector3 MakeHueColor(float hue) {
        const float scaled = hue * 6.0f;
        const float red = std::clamp(std::abs(scaled - 3.0f) - 1.0f, 0.0f, 1.0f);
        const float green = std::clamp(2.0f - std::abs(scaled - 2.0f), 0.0f, 1.0f);
        const float blue = std::clamp(2.0f - std::abs(scaled - 4.0f), 0.0f, 1.0f);
        return Engine::Vector3(red, green, blue);
    }

    [[nodiscard]] float Between(float min, float max, float amount) { return min + (max - min) * amount; }

    /// @brief インスペクターの、数の選ぶ欄の項目（この中に無い数を SetLightCount で置いているときは、欄は何も選んでいない形になる）。
    constexpr std::uint32_t kInspectorLightCounts[] = { 64, 128, 256, 512, 1024, 2048, 4096 };
    constexpr const char* kInspectorLightCountNames[] = { "64", "128", "256", "512", "1,024", "2,048", "4,096" };

    /// @brief インスペクターの、届く範囲と強さの欄のドラッグの範囲と速さ。
    constexpr float kMinDebugRange = 0.05f;
    constexpr float kMaxDebugRange = 5.0f;
    constexpr float kRangeDragSpeed = 0.01f;
    constexpr float kMaxDebugIntensity = 20.0f;
    constexpr float kIntensityDragSpeed = 0.02f;
    /// @brief インスペクターの、箱の角の欄の速さ（m）。
    constexpr float kAreaDragSpeed = 0.01f;
} // namespace

ManyLightsSample::ManyLightsSample(const Engine::Vector3& areaMin, const Engine::Vector3& areaMax, std::uint32_t lightCount) {
    SetArea(areaMin, areaMax);
    ENGINE_ASSERT(lightCount >= kMinLightCount && lightCount <= kMaxLightCount, "The light count of ManyLightsSample is out of range.");
    m_lightCount = std::clamp(lightCount, kMinLightCount, kMaxLightCount);
}

void ManyLightsSample::Describe(Engine::TypeBuilder<ManyLightsSample>& t) {
    // 数は 64〜4,096 個を選ぶ欄（ファイルから読めるのも、この中の数だけ。コードの SetLightCount は、1〜4,096 のどの数でもよい）
    std::vector<Engine::FieldEnumItem> lightCounts;
    for (std::size_t i = 0; i < std::size(kInspectorLightCounts); ++i) {
        lightCounts.push_back(Engine::EnumItem(kInspectorLightCounts[i], std::to_string(kInspectorLightCounts[i]), kInspectorLightCountNames[i], kInspectorLightCountNames[i]));
    }
    ENGINE_PROPERTY(t, "lightCount", GetLightCount, SetLightCount).Label("光の数", "Light count").Enum(std::move(lightCounts));
    // 受け付ける範囲はセッターと同じ（届く範囲は 0 より大きい、強さは 0 以上）。ドラッグの範囲は別に置く
    ENGINE_PROPERTY(t, "lightRange", GetLightRange, SetLightRange)
        .Label("届く範囲", "Light range")
        .Speed(kRangeDragSpeed)
        .DragRange(kMinDebugRange, kMaxDebugRange)
        .MinExclusive(0.0);
    ENGINE_PROPERTY(t, "lightIntensity", GetLightIntensity, SetLightIntensity).Label("強さ", "Light intensity").Speed(kIntensityDragSpeed).DragRange(0.0, kMaxDebugIntensity).Min(0.0);
    ENGINE_PROPERTY(t, "moving", IsMoving, SetMoving).Label("動かす", "Moving");
    ENGINE_PROPERTY(t, "areaMin", GetAreaMin, SetAreaMin).Label("箱の角", "Area corner").Speed(kAreaDragSpeed);
    ENGINE_PROPERTY(t, "areaMax", GetAreaMax, SetAreaMax).Label("箱のもう 1 つの角", "Area other corner").Speed(kAreaDragSpeed);
}

void ManyLightsSample::SetArea(const Engine::Vector3& areaMin, const Engine::Vector3& areaMax) {
    m_areaMin = areaMin;
    m_areaMax = areaMax;
    ReplaceLights();
}

void ManyLightsSample::SetAreaMin(const Engine::Vector3& areaMin) {
    m_areaMin = areaMin;
    ReplaceLights();
}

void ManyLightsSample::SetAreaMax(const Engine::Vector3& areaMax) {
    m_areaMax = areaMax;
    ReplaceLights();
}

void ManyLightsSample::ReplaceLights() {
    // 動き始めた後（光を作った後）なら、今ある光の場所を、新しい箱で決め直す（コンストラクターから呼ばれたときは、光がまだ無いので何もしない）
    if (m_lights.empty()) {
        return;
    }
    Engine::Scene& scene = GetScene();
    for (std::size_t i = 0; i < m_lights.size(); ++i) {
        m_seeds[i] = MakeSeed(static_cast<std::uint32_t>(i));
        if (Engine::GameObject* object = scene.Resolve(m_lights[i])) {
            object->GetTransform().SetLocalPosition(ComputePosition(m_seeds[i]));
        }
    }
}

void ManyLightsSample::SetLightCount(std::uint32_t lightCount) {
    const bool isInRange = lightCount >= kMinLightCount && lightCount <= kMaxLightCount;
    ENGINE_ASSERT(isInRange, "The light count of ManyLightsSample is out of range.");
    if (!isInRange) {
        return;
    }
    m_lightCount = lightCount;
    if (m_hasStarted) {
        ResizeLights();
    }
}

void ManyLightsSample::SetLightRange(float range) {
    const bool isUsable = std::isfinite(range) && range > 0.0f;
    ENGINE_ASSERT(isUsable, "The light range of ManyLightsSample must be finite and greater than 0.");
    if (!isUsable) {
        return;
    }
    m_lightRange = range;
    for (const Engine::GameObjectHandle handle : m_lights) {
        if (Engine::GameObject* object = GetScene().Resolve(handle)) {
            if (Engine::LightComponent* light = object->FindComponent<Engine::LightComponent>()) {
                light->SetRange(m_lightRange);
            }
        }
    }
}

void ManyLightsSample::SetLightIntensity(float intensity) {
    const bool isUsable = std::isfinite(intensity) && intensity >= 0.0f;
    ENGINE_ASSERT(isUsable, "The light intensity of ManyLightsSample must be finite and not negative.");
    if (!isUsable) {
        return;
    }
    m_lightIntensity = intensity;
    for (const Engine::GameObjectHandle handle : m_lights) {
        if (Engine::GameObject* object = GetScene().Resolve(handle)) {
            if (Engine::LightComponent* light = object->FindComponent<Engine::LightComponent>()) {
                light->SetIntensity(m_lightIntensity);
            }
        }
    }
}

void ManyLightsSample::OnStart() {
    m_hasStarted = true;
    ResizeLights();
}

void ManyLightsSample::Update(float deltaTime) {
    if (!m_isMoving) {
        return;
    }
    m_time += deltaTime;
    Engine::Scene& scene = GetScene();
    for (std::size_t i = 0; i < m_lights.size(); ++i) {
        if (Engine::GameObject* object = scene.Resolve(m_lights[i])) {
            object->GetTransform().SetLocalPosition(ComputePosition(m_seeds[i]));
        }
    }
}

void ManyLightsSample::ResizeLights() {
    Engine::Scene& scene = GetScene();
    // 余った光は、後ろから破棄を予約する（フレームの区切りで消える）
    while (m_lights.size() > m_lightCount) {
        scene.Destroy(m_lights.back());
        m_lights.pop_back();
        m_seeds.pop_back();
    }
    // 足りない光を作る（値は番号から決まるので、数を減らして増やしても、同じ番号の光は同じ場所と色に戻る）
    m_lights.reserve(m_lightCount);
    m_seeds.reserve(m_lightCount);
    for (std::uint32_t index = static_cast<std::uint32_t>(m_lights.size()); index < m_lightCount; ++index) {
        const LightSeed seed = MakeSeed(index);
        Engine::GameObject& object = scene.CreateObject(std::format("ManyLight{:04}", index));
        Engine::Transform& transform = object.GetTransform();
        transform.SetParent(&GetTransform(), false);
        transform.SetLocalPosition(ComputePosition(seed));
        Engine::LightComponent& light = object.AddComponent<Engine::LightComponent>();
        light.SetType(Engine::LightType::Point);
        light.SetColor(MakeHueColor(MakeUnitValue(index, SeedChannel::Hue)));
        light.SetIntensity(m_lightIntensity);
        light.SetRange(m_lightRange);
        // 範囲の球の線は出さない（点光源 1 個で 96 本。数が多いと、デバッグの線の 1 フレームの上限を超えて、ほかの線が出なくなる）
        light.SetDebugLinesEnabled(false);
        m_lights.push_back(object.GetHandle());
        m_seeds.push_back(seed);
    }
}

ManyLightsSample::LightSeed ManyLightsSample::MakeSeed(std::uint32_t index) const {
    LightSeed seed;
    // 高さは 0〜1 の値の 3 乗（底の近くに多い。半分近くの光が、箱の高さの下から 1 割に入る）
    const float heightAmount = MakeUnitValue(index, SeedChannel::PositionY);
    seed.m_center = Engine::Vector3(Between(m_areaMin.x, m_areaMax.x, MakeUnitValue(index, SeedChannel::PositionX)),
        Between(m_areaMin.y, m_areaMax.y, heightAmount * heightAmount * heightAmount), Between(m_areaMin.z, m_areaMax.z, MakeUnitValue(index, SeedChannel::PositionZ)));
    seed.m_orbitRadius = Between(kMinOrbitRadius, kMaxOrbitRadius, MakeUnitValue(index, SeedChannel::OrbitRadius));
    const float direction = MakeUnitValue(index, SeedChannel::OrbitDirection) < 0.5f ? -1.0f : 1.0f;
    seed.m_orbitSpeed = direction * Between(kMinOrbitSpeed, kMaxOrbitSpeed, MakeUnitValue(index, SeedChannel::OrbitSpeed));
    seed.m_orbitPhase = 2.0f * Engine::Math::kPi * MakeUnitValue(index, SeedChannel::OrbitPhase);
    return seed;
}

Engine::Vector3 ManyLightsSample::ComputePosition(const LightSeed& seed) const {
    const float angle = seed.m_orbitPhase + seed.m_orbitSpeed * m_time;
    return seed.m_center + Engine::Vector3(std::cos(angle), 0.0f, std::sin(angle)) * seed.m_orbitRadius;
}

ENGINE_REGISTER_COMPONENT(ManyLightsSample, "Game");
