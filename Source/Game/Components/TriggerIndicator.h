#pragma once

#include <memory>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    struct CollisionInfo;
    class Material;
} // namespace Engine

/// @brief Trigger に何かが重なっている間だけ、Material の色を変える（Trigger のコールバックの確認用）。
/// @note  同じ GameObject の Collider を Trigger にして使う。重なっている相手の数を数えるので、複数が同時に重なってもよい。
///        無効になったら数を 0 に戻して元の色にする（無効の間に終わった重なりの Exit は届かないため）。
///        有効に戻ったときにまだ重なっていれば、次の固定ステップで Enter がもう一度来るので、また数え始める。
class TriggerIndicator final : public Engine::Component {
public:
    /// @param material    色を変える Material（同じ GameObject の MeshRenderer に渡したもの。nullptr にしない）
    /// @param idleColor   何も重なっていないときの色
    /// @param activeColor 何かが重なっているときの色
    TriggerIndicator(std::shared_ptr<Engine::Material> material, const Engine::Vector4& idleColor, const Engine::Vector4& activeColor);

    /// @brief 既定の値（Material なし、待機は白、重なりは橙）で作る。値はセッターで入れる（エンジン化の E0 ②）。Material が無い間は色を変えない。
    TriggerIndicator() = default;

    /// @brief 欄の表（待機と重なりの色、重なりの数（読むだけ）。インスペクター、コードとしてコピー、保存に使う。エンジン化の E1）。
    ///        Material は資産の欄（エンジン化の E2 ③）。
    static void Describe(Engine::TypeBuilder<TriggerIndicator>& t);

    /// @brief 色を変える Material（同じ GameObject の MeshRenderer に渡したもの）。替えたら今の状態の色を入れる。
    void SetMaterial(std::shared_ptr<Engine::Material> material);
    [[nodiscard]] const std::shared_ptr<Engine::Material>& GetMaterial() const { return m_material; }

    void SetIdleColor(const Engine::Vector4& idleColor);
    [[nodiscard]] const Engine::Vector4& GetIdleColor() const { return m_idleColor; }

    void SetActiveColor(const Engine::Vector4& activeColor);
    [[nodiscard]] const Engine::Vector4& GetActiveColor() const { return m_activeColor; }

    /// @brief 重なっている相手の数（重なりの始まりと終わりで数える。無効になると 0 に戻る）。
    [[nodiscard]] int GetOverlapCount() const { return m_overlapCount; }

private:
    void OnDisable() override;
    void OnTriggerEnter(const Engine::CollisionInfo& info) override;
    void OnTriggerExit(const Engine::CollisionInfo& info) override;

    /// @brief 今の状態（重なりの数）の色を Material に入れる（Material が無ければ何もしない）。
    void ApplyColor();

    std::shared_ptr<Engine::Material> m_material;
    Engine::Vector4 m_idleColor{ 1.0f, 1.0f, 1.0f, 1.0f };
    Engine::Vector4 m_activeColor{ 1.0f, 0.5f, 0.1f, 1.0f };
    int m_overlapCount = 0;
};
