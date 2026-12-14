#pragma once

#include <optional>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"
#include "Engine/Utility/Math/Ray.h"
#include "Engine/Utility/Math/Vector3.h"

#if ENGINE_DEBUG_TOOLS
namespace Engine {
    class DebugDraw;
    class IDebugGui;
} // namespace Engine
#endif

/// @brief マウスの下へレイを打ち、Scene の Collider に当たった点と法線を覚える（物理の問い合わせの見本。Ray::TryFromScreenPoint と TryRaycast）。
/// @note  CameraComponent を付けた GameObject（MainCamera）に付ける。カメラを動かす Component（SceneViewCameraController など）も付けるときは、その後に付ける。
///        LateUpdate で問い合わせるので、同じフレームに動かした後のカメラの行列で撃てる（同じ GameObject では付けた順に回る）。
///        ENGINE_DEBUG_TOOLS のときは、当たった点に小さな球と法線の線を描き（当たらなければ、20 m 先の終点に別の色の小さな球）、
///        インスペクターに「Trigger にも当てる」の欄と、当たった物の名前と距離を出す。Release では問い合わせるだけで、絵は変わらない。
///        覚えるのは当たった物の Handle（Collider のポインタは、そのフレームの中だけ使えるので持たない。ENG-OBJ-002）。
///        ImGui の窓の上でもマウスの位置は返るので、窓の下の物にも当たる。
class MouseRayProbe final : public Engine::Component {
public:
    /// @brief 欄の表（Trigger にも当てるか。インスペクター、コードとしてコピー、保存に使う。エンジン化の E1）。
    static void Describe(Engine::TypeBuilder<MouseRayProbe>& t);

    /// @brief Trigger の Collider にも当てるか（既定は当てない。地面や視線を調べる問い合わせの既定と同じ）。
    void SetTriggerHitEnabled(bool isTriggerHitEnabled) { m_isTriggerHitEnabled = isTriggerHitEnabled; }
    [[nodiscard]] bool IsTriggerHitEnabled() const { return m_isTriggerHitEnabled; }

private:
    /// @brief 当たった結果（LateUpdate で問い合わせた物。次の LateUpdate で入れ替える）。
    struct Hit final {
        Engine::Vector3 m_point;
        Engine::Vector3 m_normal;
        float m_distance = 0.0f;
        Engine::GameObjectHandle m_gameObject;
    };

    /// @brief マウスの位置と同じ GameObject の CameraComponent の行列からレイを作り、Scene の Collider に当てる。
    void LateUpdate(float deltaTime) override;

#if ENGINE_DEBUG_TOOLS
    /// @brief 当たった物の名前と距離の文を出す（「Trigger にも当てる」の欄は欄の表 Describe が出す。エンジン化の E1）。
    void OnDebugGui(Engine::IDebugGui& gui) override;

    /// @brief 当たった点の小さな球と法線の線（当たらなければ、終点の別の色の小さな球）を積む。
    /// @note  レイの線は描かない（そのフレームのカメラから撃つので、いつも視線に重なって画面の 1 点になる）。
    void OnDebugDraw(Engine::DebugDraw& draw) const override;
#endif

    bool m_isTriggerHitEnabled = false;
    std::optional<Engine::Ray> m_ray; ///< 今のフレームのレイ（作れなければ空。画面の大きさが 0 のときや、カメラが無いとき）
    std::optional<Hit> m_hit;         ///< 今のフレームの当たり（当たらなければ空）
};
