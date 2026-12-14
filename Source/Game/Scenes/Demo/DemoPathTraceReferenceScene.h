#pragma once

#include <cstddef>

#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「パストレースの見本」（パストレースの PT2〜。計画 plan_future/final_pathtrace.md の問 T22）。灰色の板の上に、拡散の球と、粗さの違う
///        金属の球 2 つ。太陽・点の光・スポットで照らし、空（環境の光とブルーム）なし、環境光 0、影なし、AO なし。ラスターの「光だけ」と、パストレースの
///        「光だけ（影なし）」を同じカメラで撮って、数で比べる場面（影と照り返しの無い直接光だけが写る）。
/// @note  数字のキー: 1 通常、2 光だけ（材質の値の表示。RenderSystem の設定なので、PhotoController が当て、出るときに戻す）。C で、カメラを全体・金属の球の 2 か所に替える。
class DemoPathTraceReferenceScene final : public PhotoScene {
public:
    explicit DemoPathTraceReferenceScene(const PhotoContext& context);

    [[nodiscard]] PhotoRenderOverrides GetRenderOverrides() const override;

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    [[nodiscard]] bool UsesSky() const override { return false; }

    std::size_t m_viewIndex = 0; ///< 表示（0 通常、1 光だけ）
};
