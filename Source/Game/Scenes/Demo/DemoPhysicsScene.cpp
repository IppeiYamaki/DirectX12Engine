#include "Game/Scenes/Demo/DemoPhysicsScene.h"

#include <cstddef>
#include <format>
#include <string>

#include "Engine/Scene/Components/Collider.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/Rigidbody.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    /// @brief 板の傾き（度）と、板の中心・大きさ。
    constexpr float kSlopeDegrees = 20.0f;
    constexpr Engine::Vector3 kSlopeCenter(-1.2f, 1.4f, 0.0f);
    constexpr Engine::Vector3 kSlopeSize(6.0f, 0.2f, 3.2f);

    /// @brief 摩擦（ふつう / 低い）と、落とす球の跳ね返り。
    constexpr float kFriction = 0.5f;
    constexpr float kLowFriction = 0.1f;
    constexpr float kBallBounciness = 0.6f;

    /// @brief 物の色。
    constexpr Engine::Vector4 kFloorColor(0.62f, 0.62f, 0.6f, 1.0f);
    constexpr Engine::Vector4 kSlopeColor(0.55f, 0.42f, 0.3f, 1.0f);
    constexpr Engine::Vector4 kCubeColor(0.85f, 0.35f, 0.3f, 1.0f);
    constexpr Engine::Vector4 kTallColor(0.3f, 0.55f, 0.85f, 1.0f);
    constexpr Engine::Vector4 kCapsuleColor(0.35f, 0.75f, 0.4f, 1.0f);
    constexpr Engine::Vector4 kSphereColor(0.9f, 0.75f, 0.25f, 1.0f);
    constexpr Engine::Vector4 kStackColor(0.75f, 0.7f, 0.62f, 1.0f);
    constexpr Engine::Vector4 kBallColor(0.8f, 0.3f, 0.7f, 1.0f);

    /// @brief 積む箱の数と大きさ、積む場所（床の上の底の真ん中）。
    constexpr int kStackCount = 5;
    constexpr float kStackBoxSize = 0.5f;
    constexpr Engine::Vector3 kStackBase(3.2f, 0.0f, -0.6f);

    /// @brief 落とす球の位置と半径。
    constexpr Engine::Vector3 kBallStart(3.0f, 3.5f, 1.4f);
    constexpr float kBallRadius = 0.3f;

    /// @brief カプセルの半径と高さ（両端の半球を含む）。
    constexpr float kCapsuleRadius = 0.2f;
    constexpr float kCapsuleHeight = 1.2f;
} // namespace

DemoPhysicsScene::DemoPhysicsScene(const PhotoContext& context)
    : PhotoScene(PhotoSceneId::Physics, context, L"14 物理の傾きと転がり",
          L"1: 置き直す　2: 摩擦（0.5 ⇄ 0.1）　3: 回転を止める（どの軸にも回らない。比べ用）　4: 落とす球の跳ね返り（0.6 ⇄ 0）") {}

void DemoPhysicsScene::BuildScene() {
    const PhotoMeshes& meshes = GetKit().m_meshes;
    Engine::LightComponent& sun = CreateSun(ComputeSunlightDirection(48.0f, -35.0f), 1.0f);
    sun.SetShadowDistance(20.0f);

    // 床と傾いた板（Rigidbody を付けないので静的）
    Engine::GameObject& floor = CreateMeshObject("Floor", meshes.m_cube, MakePbr(kFloorColor, 0.0f, 0.9f), Engine::Vector3(0.5f, -0.1f, 0.0f),
        Engine::Vector3(12.0f, 0.2f, 8.0f));
    floor.AddComponent<Engine::Collider>();
    m_statics.push_back(floor.GetHandle());
    // 床の左の端の低い壁（板を転がり落ちた球とカプセルを受け止め、床から落とさない）
    Engine::GameObject& stopper = CreateMeshObject("Stopper", meshes.m_cube, MakePbr(kSlopeColor, 0.0f, 0.7f), Engine::Vector3(-5.3f, 0.2f, 0.0f),
        Engine::Vector3(0.2f, 0.4f, 8.0f));
    stopper.AddComponent<Engine::Collider>();
    m_statics.push_back(stopper.GetHandle());
    const Engine::Quaternion slopeRotation = Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kSlopeDegrees));
    Engine::GameObject& slope = CreateMeshObject("Slope", meshes.m_cube, MakePbr(kSlopeColor, 0.0f, 0.7f), kSlopeCenter, kSlopeSize, slopeRotation);
    slope.AddComponent<Engine::Collider>();
    m_statics.push_back(slope.GetHandle());

    // 板の上の点: 板の面の真ん中から、上り下りの向きに along、横に across、面から height 上
    const Engine::Vector3 normal = slopeRotation.Rotate(Engine::Vector3::Up());
    const Engine::Vector3 alongAxis = slopeRotation.Rotate(Engine::Vector3::Right());
    const Engine::Vector3 uphill = alongAxis.y > 0.0f ? alongAxis : -alongAxis;
    const auto onSlope = [&](float along, float across, float height) {
        return kSlopeCenter + normal * (kSlopeSize.y * 0.5f + height) + uphill * along + Engine::Vector3::Forward() * across;
    };
    const auto addBox = [&](std::string name, const Engine::Vector4& color, const Engine::Vector3& position, const Engine::Vector3& size,
                            const Engine::Quaternion& rotation) {
        Engine::GameObject& box = CreateMeshObject(std::move(name), meshes.m_cube, MakePbr(color, 0.0f, 0.6f), position, size, rotation);
        box.AddComponent<Engine::Collider>();
        box.AddComponent<Engine::Rigidbody>();
        AddBody(box.GetHandle());
    };

    // 立方体（まっすぐに、板の少し上に置く。落ちて板に沿って傾き、面で載る。摩擦 0.5 は tan 20° より大きいので止まる）
    addBox("Cube", kCubeColor, onSlope(1.6f, -1.0f, 0.0f) + Engine::Vector3(0.0f, 0.42f, 0.0f), Engine::Vector3(0.5f, 0.5f, 0.5f), Engine::Quaternion::Identity());
    // 細長い箱（まっすぐ立てて置く。倒れる）
    addBox("TallBox", kTallColor, onSlope(1.0f, -0.3f, 0.0f) + Engine::Vector3(0.0f, 0.62f, 0.0f), Engine::Vector3(0.25f, 1.0f, 0.25f),
        Engine::Quaternion::Identity());

    // 立てたカプセル（倒れて、転がり落ちる）。見た目は円柱と 2 つの球の子
    {
        Engine::GameObject& capsule = CreateObject("Capsule");
        capsule.GetTransform().SetLocalPosition(onSlope(1.2f, 0.4f, 0.0f) + Engine::Vector3(0.0f, kCapsuleHeight * 0.5f + 0.15f, 0.0f));
        capsule.AddComponent<Engine::Collider>().SetCapsule(kCapsuleRadius, kCapsuleHeight);
        capsule.AddComponent<Engine::Rigidbody>();
        const float cylinderLength = kCapsuleHeight - 2.0f * kCapsuleRadius;
        const float diameter = kCapsuleRadius * 2.0f;
        Engine::GameObject& body = CreateMeshObject("CapsuleBody", meshes.m_cylinder, MakePbr(kCapsuleColor, 0.0f, 0.5f), Engine::Vector3::Zero(),
            Engine::Vector3(diameter, cylinderLength, diameter));
        body.GetTransform().SetParent(&capsule.GetTransform(), false);
        for (const float end : { -0.5f, 0.5f }) {
            Engine::GameObject& cap = CreateMeshObject("CapsuleEnd", meshes.m_sphere, MakePbr(kCapsuleColor, 0.0f, 0.5f),
                Engine::Vector3(0.0f, cylinderLength * end, 0.0f), Engine::Vector3(diameter, diameter, diameter));
            cap.GetTransform().SetParent(&capsule.GetTransform(), false);
        }
        AddBody(capsule.GetHandle());
    }

    // 球（転がり落ちる）
    {
        Engine::GameObject& sphere = CreateMeshObject("Sphere", meshes.m_sphere, MakePbr(kSphereColor, 0.0f, 0.4f), onSlope(1.8f, 1.1f, 0.3f + 0.01f),
            Engine::Vector3(0.6f, 0.6f, 0.6f));
        sphere.AddComponent<Engine::Collider>().SetSphere(0.5f);
        sphere.AddComponent<Engine::Rigidbody>();
        AddBody(sphere.GetHandle());
    }

    // 床に積んだ箱（崩れずに眠る）
    for (int i = 0; i < kStackCount; ++i) {
        const float y = kStackBoxSize * 0.5f + static_cast<float>(i) * (kStackBoxSize + 0.002f) + 0.002f;
        addBox(std::format("Stack{}", i), kStackColor, kStackBase + Engine::Vector3(0.0f, y, 0.0f), Engine::Vector3(kStackBoxSize, kStackBoxSize, kStackBoxSize),
            Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), 0.12f * static_cast<float>(i)));
    }

    // 落とす球（跳ねる）
    {
        Engine::GameObject& ball = CreateMeshObject("Ball", meshes.m_sphere, MakePbr(kBallColor, 0.0f, 0.3f), kBallStart,
            Engine::Vector3(kBallRadius * 2.0f, kBallRadius * 2.0f, kBallRadius * 2.0f));
        ball.AddComponent<Engine::Collider>().SetSphere(0.5f);
        ball.AddComponent<Engine::Rigidbody>();
        AddBody(ball.GetHandle(), true);
    }

    SetCameraPoses({
        { Engine::Vector3(0.6f, 3.2f, -7.5f), Engine::Vector3(0.4f, 1.0f, 0.0f), 50.0f },
        { Engine::Vector3(-1.0f, 2.4f, -4.2f), Engine::Vector3(-1.0f, 1.3f, 0.0f), 50.0f },
        { Engine::Vector3(5.2f, 2.0f, -3.4f), Engine::Vector3(3.2f, 1.2f, -0.2f), 45.0f },
    });
    ApplyState();
}

void DemoPhysicsScene::OnVariantKey(std::size_t index) {
    switch (index) {
    case 0:
        ResetBodies();
        ShowStatus(L"置き直した");
        return;
    case 1:
        m_isLowFriction = !m_isLowFriction;
        break;
    case 2:
        m_isRotationFrozen = !m_isRotationFrozen;
        break;
    case 3:
        m_isBouncy = !m_isBouncy;
        break;
    default:
        return;
    }
    ApplyState();
    ShowStatus(std::format(L"摩擦 {}　回転を止める {}　球の跳ね返り {}", m_isLowFriction ? L"0.1" : L"0.5", OnOff(m_isRotationFrozen),
        m_isBouncy ? L"0.6" : L"0"));
}

void DemoPhysicsScene::AddBody(Engine::GameObjectHandle handle, bool isBall) {
    const Engine::GameObject* object = Resolve(handle);
    if (object == nullptr) {
        return;
    }
    const Engine::Transform& transform = object->GetTransform();
    m_bodies.push_back({ handle, transform.GetWorldPosition(), transform.GetWorldRotation(), isBall });
}

void DemoPhysicsScene::ResetBodies() {
    for (const Body& body : m_bodies) {
        if (Engine::GameObject* object = Resolve(body.m_handle)) {
            Engine::Rigidbody& rigidbody = object->GetComponent<Engine::Rigidbody>();
            rigidbody.Teleport(body.m_position, body.m_rotation);
            rigidbody.SetVelocity(Engine::Vector3::Zero());
            rigidbody.SetAngularVelocity(Engine::Vector3::Zero());
        }
    }
}

void DemoPhysicsScene::ApplyState() {
    const float friction = m_isLowFriction ? kLowFriction : kFriction;
    for (const Engine::GameObjectHandle handle : m_statics) {
        if (Engine::GameObject* object = Resolve(handle)) {
            object->GetComponent<Engine::Collider>().SetFriction(friction);
        }
    }
    for (const Body& body : m_bodies) {
        if (Engine::GameObject* object = Resolve(body.m_handle)) {
            Engine::Collider& collider = object->GetComponent<Engine::Collider>();
            collider.SetFriction(friction);
            collider.SetBounciness(body.m_isBall && m_isBouncy ? kBallBounciness : 0.0f);
            object->GetComponent<Engine::Rigidbody>().SetFreezeRotation(m_isRotationFrozen);
        }
    }
}
