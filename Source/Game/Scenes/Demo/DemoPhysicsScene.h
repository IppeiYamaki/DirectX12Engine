#pragma once

#include <cstddef>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「物理の傾きと転がり」（写真 14）。傾いた板の上に、立方体・細長い箱・立てたカプセル・球を載せ、床に箱を 5 段積み、球を落とす。
/// @note  再生すると、まっすぐに置いた立方体は板に落ちて沿うように傾いて止まり、細長い箱とカプセルは倒れ、球とカプセルは転がり落ちる。積んだ箱は崩れずに眠り、球は跳ねる。
///        数字のキー: 1 置き直す（全部を最初の位置と向きに戻し、速度を 0 にする）、2 摩擦（0.5 ⇄ 0.1。0.1 では立方体も滑る）、
///        3 回転を止める（on にすると、どの軸にも回らず、まっすぐのまま載る。比べ用）、4 跳ね返り（落とす球。0.6 ⇄ 0）。
///        カプセルの形の Mesh は撮影の材料に無いので、円柱と 2 つの球を子にして見た目を作る（当たり判定は親の Collider のカプセル）。
class DemoPhysicsScene final : public PhotoScene {
public:
    explicit DemoPhysicsScene(const PhotoContext& context);

private:
    /// @brief 物理で動かす物 1 つ（置き直すための最初の姿勢）。
    struct Body final {
        Engine::GameObjectHandle m_handle;
        Engine::Vector3 m_position;
        Engine::Quaternion m_rotation;
        bool m_isBall = false; ///< 落とす球（跳ね返りのキーで変える）
    };

    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 物理で動かす物を足す（Collider と Rigidbody は呼ぶ側が付けた後）。
    void AddBody(Engine::GameObjectHandle handle, bool isBall = false);

    /// @brief 全部を最初の位置と向きに戻し、速度を 0 にする。
    void ResetBodies();

    /// @brief 今の摩擦・回転の止め・跳ね返りを当てる。
    void ApplyState();

    std::vector<Body> m_bodies;
    std::vector<Engine::GameObjectHandle> m_statics; ///< 摩擦を変える静的な物（床と板）
    bool m_isLowFriction = false;
    bool m_isRotationFrozen = false;
    bool m_isBouncy = true;
};
