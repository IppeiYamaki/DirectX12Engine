#pragma once

#include <cstddef>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「レイトレーシングの AO」（写真 5）。部屋の角（床と 2 枚の壁）、角に積んだ箱、床に立つ柱。
/// @note  数字のキー: 1 遮蔽（AO。on / off。入ったときは on）、2 太陽（消すと、環境光と AO の濃淡だけになる。AO だけの白黒に近い絵）。
///        AO は環境光に掛かるので、直接の光（太陽）は弱め、環境光を明るめにして、角と接する所の暗さが見えるようにする。AO の的そのものの白黒は、Debug の
///        途中の的の窓の AmbientOcclusionBlurred で見る。DXR の専用のパイプラインを使えない GPU では、今の形どおり Warn が 1 回出て絵は変わらない。
class DemoAoScene final : public PhotoScene {
public:
    explicit DemoAoScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 今の AO と太陽の on / off を当てる。
    void ApplyState();

    Engine::GameObjectHandle m_sun; ///< 強さを 0 にして消す平行光源（環境光は残す）
    bool m_isAoOn = true;           ///< 遮蔽（AO）を掛けるか
    bool m_isSunOn = true;          ///< 太陽の直接の光を当てるか
};
