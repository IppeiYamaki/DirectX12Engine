#include "Game/Components/Spinner.h"

#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Math/Quaternion.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Render/DebugDraw.h"
#include "Engine/Utility/Math/Vector4.h"
#endif

namespace {
    /// @brief インスペクターの速さの欄の速さ（1 ピクセルのドラッグで変わる度）。
    constexpr float kSpeedDragSpeedDegrees = 1.0f;

#if ENGINE_DEBUG_TOOLS
    /// @brief 回す軸の線の色と長さ。
    constexpr Engine::Vector4 kAxisColor(1.0f, 0.9f, 0.1f, 1.0f);
    constexpr float kAxisLength = 1.0f;
#endif
} // namespace

Spinner::Spinner(const Engine::Vector3& axis, float speed) : m_axis(axis), m_speed(speed) {}

void Spinner::Describe(Engine::TypeBuilder<Spinner>& t) {
    // 軸が 0 でも壊れない（FromAxisAngle が回さない）。速さは欄では度、値はラジアン
    ENGINE_PROPERTY(t, "axis", GetAxis, SetAxis).Label("軸", "Axis");
    ENGINE_PROPERTY(t, "speed", GetSpeed, SetSpeed).Label("速さ（度/秒）", "Speed (deg/s)").Angle(kSpeedDragSpeedDegrees);
}

void Spinner::Update(float deltaTime) {
    Engine::Transform& transform = GetTransform();
    // 「この回転の後に今の向き」の順に重ねると、ローカルの軸の周りに回る
    const Engine::Quaternion step = Engine::Quaternion::FromAxisAngle(m_axis, m_speed * deltaTime);
    transform.SetLocalRotation((step * transform.GetLocalRotation()).Normalized());
}

#if ENGINE_DEBUG_TOOLS
void Spinner::OnDebugDraw(Engine::DebugDraw& draw) const {
    const Engine::Transform& transform = GetTransform();
    const Engine::Vector3 worldAxis = transform.GetWorldRotation().Rotate(m_axis.Normalized());
    draw.Ray(transform.GetWorldPosition(), worldAxis * kAxisLength, kAxisColor);
}
#endif

ENGINE_REGISTER_COMPONENT(Spinner, "Game");
