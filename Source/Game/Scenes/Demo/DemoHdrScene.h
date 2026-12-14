#pragma once

#include <cstddef>

#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「線形の色と HDR」（写真 7）。とても明るい物（強い発光の球、日なたの白い板、金属の球に映る太陽）と、暗い所（屋根の下の箱）を
///        1 枚に入れ、露出は固定のまま、出口の曲線（トーンマップ）だけを替える。
/// @note  数字のキー: 1 切るだけ、2 肩、3 S 字（出口の曲線を選ぶ。入ったときは S 字）、4 ブルーム（on / off）。
///        切るだけでは 1 を超えた所が白く飛び、肩と S 字では明るい物の色と形が残る。暗い所は、S 字で少し沈む。
class DemoHdrScene final : public PhotoScene {
public:
    explicit DemoHdrScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 今の出口の曲線とブルームをカメラに当て、状態の文に出す（showStatus が false なら当てるだけ）。
    void ApplyState(bool showStatus);

    std::size_t m_modeIndex = 2; ///< 出口の曲線（0 切るだけ、1 肩、2 S 字）
    bool m_isBloomOn = true;     ///< ブルームを掛けるか
};
