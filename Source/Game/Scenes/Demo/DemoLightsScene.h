#pragma once

#include <cstddef>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「たくさんの光」（作品 1 の 6。光のクラスター 9e5a）。柱の並ぶ暗い広間の床の近くに、小さな色の点光源を数千個置き、数を切り替えて比べる。
/// @note  光は ManyLightsSample（Game の Component）が子の GameObject として作り、ゆっくり回す。1 つの視点で使える点光源とスポットの上限（4,096）を超えないように、
///        この Scene にはほかの点光源とスポットを置かない（広間の明かりは、ごく弱い平行光源と環境光だけ）。
///        数字のキー: 1 光の数（0 → 256 → 1,024 → 4,096 → 0）、2 光を回す ⇄ 止める。
class DemoLightsScene final : public PhotoScene {
public:
    explicit DemoLightsScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void ApplyState();

    Engine::GameObjectHandle m_lights; ///< ManyLightsSample を付けた物（光の数 0 のときは止める）
    std::size_t m_countIndex = 3;      ///< 光の数の段（既定は 4,096）
    bool m_isMoving = true;            ///< 光を回すか
};
