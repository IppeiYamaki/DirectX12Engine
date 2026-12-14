#include "Game/Components/HopSequence.h"

#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/Reflection/ComponentRegistration.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/Tween.h"
#include "Engine/Utility/Math/Ease.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Game/GameActions.h"

namespace {
    constexpr float kHopHeight = 0.4f;    ///< 上がる高さ（m）
    constexpr float kRiseSeconds = 0.25f; ///< 上がる時間（秒。倍率あり）
    constexpr float kPauseSeconds = 0.5f; ///< 止まる時間（秒。1 回目は倍率あり、2 回目は倍率なし）
    constexpr float kSpinSeconds = 0.75f; ///< 1 回転の時間（秒。倍率あり）
    constexpr float kFallSeconds = 0.4f;  ///< 下りて弾む時間（秒。倍率あり）
} // namespace

void HopSequence::OnStart() {
    m_restPosition = GetTransform().GetLocalPosition();
    m_restRotation = GetTransform().GetLocalRotation();
    // 操作の持ち手（登録は GameMain::RegisterInputActions。名前は GameActions.h）
    m_hopAction = GameActions::Find(GetInputActions(), GameActions::kHop);
}

void HopSequence::Update([[maybe_unused]] float deltaTime) {
    if (!GetInputActions().IsPressed(m_hopAction)) {
        return;
    }
    // 動いている途中なら、休みの姿勢に戻し、前の流れを止めてから始め直す（前の流れの Tween が残って、位置を書き合わない）
    Place(0.0f, 0.0f);
    RestartCoroutine(m_hop, Hop());
}

Engine::Coroutine HopSequence::Hop() {
    // 1. 上がる（勢いよく上がり、緩やかに止まる。Tween は子のコルーチンで、終えたフレームにそのまま続く）
    co_await Engine::Tween(kRiseSeconds, Engine::Ease::OutQuad, [this](float t) { Place(kHopHeight * t, 0.0f); });
    // 2. 止まる（倍率あり。倍率 0 の間は進まない）
    co_await Engine::WaitForSeconds(kPauseSeconds);
    // 3. 1 回転する（ゆっくり回り始めて速くなり、ゆっくり止まる）
    co_await Engine::Tween(kSpinSeconds, Engine::Ease::InOutCubic, [this](float t) { Place(kHopHeight, 2.0f * Engine::Math::kPi * t); });
    // 4. 止まる（倍率なし。倍率 0 でも進む）
    co_await Engine::WaitForSecondsRealtime(kPauseSeconds);
    // 5. 下りる（元の高さで弾んで止まる。最後は 1 を渡すので、休みの姿勢に戻る）
    co_await Engine::Tween(kFallSeconds, Engine::Ease::OutBounce, [this](float t) { Place(kHopHeight * (1.0f - t), 0.0f); });
}

void HopSequence::Place(float height, float angle) {
    Engine::Transform& transform = GetTransform();
    transform.SetLocalPosition(m_restPosition + Engine::Vector3::Up() * height);
    // 「休みの姿勢の後に Y の周りの回転」の順に重ねると、ワールドの上の軸の周りに回る
    transform.SetLocalRotation((m_restRotation * Engine::Quaternion::FromAxisAngle(Engine::Vector3::Up(), angle)).Normalized());
}

// 欄は無い（実行時の値だけ）。名前から足せるように登録だけする（エンジン化の E1）
ENGINE_REGISTER_COMPONENT(HopSequence, "Game");
