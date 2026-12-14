#include "Game/Components/MouseRayProbe.h"

#include <optional>

#include "Engine/Platform/Input.h"
#include "Engine/Render/RenderFrame.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/ViewportInfo.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Physics/PhysicsQuery.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Utility/Math/Vector2.h"

#if ENGINE_DEBUG_TOOLS
#include <format>
#include <string>

#include "Engine/Render/DebugDraw.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Engine/Utility/Math/Vector4.h"
#endif

namespace {
    /// @brief レイの届く距離（m）。
    constexpr float kMaxDistance = 100.0f;

#if ENGINE_DEBUG_TOOLS
    /// @brief 当たった点の球の半径と法線の線の長さ、当たらなかったときの終点の印の距離（m）。
    constexpr float kHitSphereRadius = 0.05f;
    constexpr float kNormalLength = 0.3f;
    constexpr float kMissMarkerDistance = 20.0f;

    /// @brief 当たった点の球、法線の線、終点の印の色。
    constexpr Engine::Vector4 kHitColor(1.0f, 0.45f, 0.1f, 1.0f);
    constexpr Engine::Vector4 kNormalColor(0.1f, 0.9f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kMissColor(0.6f, 0.3f, 1.0f, 1.0f);
#endif
} // namespace

void MouseRayProbe::Describe(Engine::TypeBuilder<MouseRayProbe>& t) {
    ENGINE_PROPERTY(t, "triggerHitEnabled", IsTriggerHitEnabled, SetTriggerHitEnabled).Label("Trigger にも当てる", "Hit triggers");
}

void MouseRayProbe::LateUpdate(float /*deltaTime*/) {
    m_ray.reset();
    m_hit.reset();
    // 画面の大きさは、窓でなく GetViewport から読む（Debug では Game の窓の的の大きさ。マウスの位置も同じ画面の画素。FW12-ARC-007）
    const Engine::ViewportInfo& viewport = GetServices().GetViewport();
    const Engine::Vector2 screenSize(static_cast<float>(viewport.m_width), static_cast<float>(viewport.m_height));
    const Engine::CameraComponent* camera = GetGameObject().FindComponent<Engine::CameraComponent>();
    if (camera == nullptr || !(screenSize.x > 0.0f) || !(screenSize.y > 0.0f)) {
        return; // カメラが無いか、画面の大きさが 0
    }
    // 描画と同じ縦横比（画面の幅 / 高さ）で作った行列から、マウスの下のレイを作る
    const Engine::RenderView view = camera->BuildView(screenSize.x / screenSize.y);
    m_ray = Engine::Ray::TryFromScreenPoint(GetInput().GetMousePosition(), screenSize, view.m_view, view.m_projection);
    if (!m_ray.has_value()) {
        return;
    }
    Engine::PhysicsQueryFilter filter;
    filter.m_shouldHitTriggers = m_isTriggerHitEnabled;
    filter.m_excluded = GetGameObject().GetHandle(); // カメラ自身（と、その子）には当てない
    if (const std::optional<Engine::RaycastHit> hit = Engine::TryRaycast(GetScene(), *m_ray, kMaxDistance, filter)) {
        m_hit = Hit{ hit->m_point, hit->m_normal, hit->m_distance, hit->m_gameObject };
    }
}

#if ENGINE_DEBUG_TOOLS
void MouseRayProbe::OnDebugGui(Engine::IDebugGui& gui) {
    // 当たりはその瞬間の結果なので、欄の表に入れず、文で出すだけにする
    const Engine::DebugLanguage language = gui.GetLanguage();
    std::string text;
    if (m_hit.has_value()) {
        const Engine::GameObject* object = GetScene().Resolve(m_hit->m_gameObject);
        const std::string name = object != nullptr ? object->GetName() : std::string("?");
        text = language == Engine::DebugLanguage::Japanese ? std::format("当たった物: {}（距離 {:.2f} m）", name, m_hit->m_distance)
                                                           : std::format("Hit: {} ({:.2f} m)", name, m_hit->m_distance);
    }
    else if (m_ray.has_value()) {
        text = Engine::SelectDebugText(language, "当たっていない（100 m まで）", "No hit (within 100 m)");
    }
    else {
        text = Engine::SelectDebugText(language, "レイを作れない（画面の大きさが 0 か、カメラが無い）", "No ray (viewport size is 0 or no camera)");
    }
    gui.ShowText(text.c_str());
}

void MouseRayProbe::OnDebugDraw(Engine::DebugDraw& draw) const {
    if (m_hit.has_value()) {
        draw.Sphere(m_hit->m_point, kHitSphereRadius, kHitColor);
        draw.Ray(m_hit->m_point, m_hit->m_normal * kNormalLength, kNormalColor);
    }
    else if (m_ray.has_value()) {
        draw.Sphere(m_ray->GetPoint(kMissMarkerDistance), kHitSphereRadius, kMissColor);
    }
}
#endif

ENGINE_REGISTER_COMPONENT(MouseRayProbe, "Game");
