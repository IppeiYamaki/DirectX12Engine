#pragma once

#include <array>
#include <cstddef>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「ゲーム側のシェーダー」（写真 11）。Game のシェーダーの見本（溶ける。Assets/Shaders/DissolvePS.hlsl と DissolveSample）を、球・トーラス・
///        箱の 3 つに付け、溶け方の段（閾値）をずらして、溶け始め・半ば・ほぼ溶けた形を同時に見せる。縁の色は 1 を超えるので、ブルームでにじむ。
/// @note  数字のキー: 1 溶けるシェーダー ⇄ 元の Lit（同じ物を、Game のシェーダーと標準のシェーダーで撮り比べる）、2 回す・止める。
///        縁が光る時に、Debug の一番上の帯の一時停止と 1 フレーム進めるで止めて撮る。
class DemoDissolveScene final : public PhotoScene {
public:
    explicit DemoDissolveScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 今の溶ける on / off と、回す・止めるを、3 つの物に当てる。
    void ApplyState();

    std::array<Engine::GameObjectHandle, 3> m_objects; ///< 溶ける見本の 3 つの物（DissolveSample と Spinner を付けてある）
    bool m_isDissolveOn = true;                        ///< 溶けるシェーダーで描くか（false は元の Lit）
    bool m_isSpinning = true;                          ///< 回すか
};
