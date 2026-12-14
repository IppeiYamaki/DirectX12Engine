#pragma once

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"

/// @brief 操作 Hop（C キーとパッドの B。GameMain が登録する）で、付けた物を跳ねさせて 1 回転させる見本（コルーチンと Tween。DemoScene の 1 つ目のマーカーに付ける）。
/// @note  上がる（OutQuad）→ 止まる（時間の倍率あり）→ 回る（InOutCubic）→ 止まる（倍率なし）→ 下りて弾む（OutBounce）、の順に動き、
///        元の位置と向きに戻る。動きの 3 つは Tween で、どれも子のコルーチンとして終わるまで待つ。
///        動いている途中で Hop を押すと、元の位置と向きに戻してから初めから動く（RestartCoroutine で前の流れを止める）。
///        倍率あり・なしの違いは、Debug 構成の「デバッグ」の窓の「時間」の見出しで、時間の倍率を変えると見える。
///        Hop を押すまで何もしない（物を動かさない）。操作の持ち手は OnStart で GameActions.h の名前から引く（FW12-INP-001）。
class HopSequence final : public Engine::Component {
private:
    void OnStart() override;
    void Update(float deltaTime) override;

    /// @brief 跳ねて回る流れ（1 回分）。
    Engine::Coroutine Hop();

    /// @brief 休みの姿勢から、上へ height（m）だけ上げ、Y の周りに angle（ラジアン）だけ回した所に置く。
    void Place(float height, float angle);

    Engine::Vector3 m_restPosition;    ///< OnStart の時の位置（休みの姿勢）
    Engine::Quaternion m_restRotation; ///< OnStart の時の回転（休みの姿勢）
    Engine::CoroutineHandle m_hop;     ///< 動いている流れ（止めて始め直すため）
    Engine::InputActionId m_hopAction; ///< 操作 Hop の持ち手
};
