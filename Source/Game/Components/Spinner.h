#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"
#include "Engine/Utility/Math/Vector3.h"

#if ENGINE_DEBUG_TOOLS
namespace Engine {
    class DebugDraw;
} // namespace Engine
#endif

/// @brief GameObject を、自分の軸の周りに一定の速さで回し続ける。
/// @note  ENGINE_DEBUG_TOOLS のときは、回す軸を黄色い線で描く（Game 側の OnDebugDraw の例）。
class Spinner final : public Engine::Component {
public:
    /// @param axis  回す軸（GameObject のローカルの軸。正規化しなくてよい）
    /// @param speed 1 秒に回す角度（ラジアン）
    Spinner(const Engine::Vector3& axis, float speed);

    /// @brief 既定の値（軸は (0, 1, 0)、速さは 0。回らない）で作る。値はセッターで入れる（エンジン化の E0 ②。データの Scene から作るため）。
    Spinner() = default;

    /// @brief 欄の表（軸、速さ。インスペクター、コードとしてコピー、保存に使う。エンジン化の E1）。
    static void Describe(Engine::TypeBuilder<Spinner>& t);

    /// @brief 回す軸（GameObject のローカルの軸。正規化しなくてよい。0 なら回らない）。
    void SetAxis(const Engine::Vector3& axis) { m_axis = axis; }
    [[nodiscard]] const Engine::Vector3& GetAxis() const { return m_axis; }

    /// @brief 1 秒に回す角度（ラジアン）。
    void SetSpeed(float speed) { m_speed = speed; }
    [[nodiscard]] float GetSpeed() const { return m_speed; }

private:
    void Update(float deltaTime) override;

#if ENGINE_DEBUG_TOOLS
    /// @brief 回す軸（ワールドの向き）を、GameObject の位置から長さ 1 の線で積む。
    void OnDebugDraw(Engine::DebugDraw& draw) const override;
#endif

    Engine::Vector3 m_axis{ 0.0f, 1.0f, 0.0f };
    float m_speed = 0.0f;
};
