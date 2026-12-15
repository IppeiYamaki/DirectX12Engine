#pragma once

#include <cstddef>

#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「パストレースの部屋」（作品 1 のパストレース。照り返しの分かる箱の部屋）。手前の開いた箱の部屋（白い床・天井・奥の壁、赤い左の壁、
///        緑の右の壁）に、白い背の高い箱と低い箱、低い箱の上に磨いた金属の球。天井の近くの点光源（影を落とす）と、天井の発光の板で照らす。空なし、ごく弱い環境光。
///        ラスターの絵（照り返しが無く、影の中は暗い）と、パストレースの絵（壁の赤と緑が床と箱に移り、板が面の光になる）を、同じカメラで撮り比べる。
/// @note  数字のキー: 1 通常 ⇄ パストレース（RenderSystem の設定なので、PhotoController が当て、出るときに戻す。Debug と Development だけ。使えない GPU では
///        通常のまま）。C で、カメラを正面・寄りの 2 か所に替える。パストレースは、Game の窓の帯のサンプルの数が目標に届いてから撮る。
class DemoPathTraceRoomScene final : public PhotoScene {
public:
    explicit DemoPathTraceRoomScene(const PhotoContext& context);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    [[nodiscard]] bool UsesSky() const override { return false; }

    bool m_isPathTraced = false; ///< パストレースで描くか（1 のキー）
};
