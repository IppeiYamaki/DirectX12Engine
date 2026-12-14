#pragma once

#include <cstddef>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「UI」（写真 9）。9 スライス（①）、入れ子（②）、アンカーと基準の解像度（③）を、デモの題名や説明の板なしで画面に重ねる。
/// @note  背景は、暗い青灰の床と、空に近い色で薄く塗った遠い柱だけの軽い場面（FW12 に被写界深度も霧も無いので、色でぼけて見せる）。
///        ボタンは通常・指が乗った・押している、の 3 つの見た目を並べて置く（マウスでは押さない。いつでも同じ絵が撮れる）。
///        数字のキー: 1 見せる物（全部 → ① だけ → ② だけ → ③ だけ。① と ② は、1 つだけのときに画面の真ん中に大きく出す）、
///        2 入れ子の親（元 → 回す 15° → 縮める 0.7 倍 → 透明 0.4 → 元。子が一緒に変わる）、3 ① の枠の倍率（1 → 2 → 0.5 → 1 をまとめて掛ける）、
///        4 基準の解像度（1920 × 1080 ⇄ 1280 × 720。窓の大きさは変えずに、UI の大きさだけが変わる）。
class DemoUiScene final : public PhotoScene {
public:
    explicit DemoUiScene(const PhotoContext& context);

private:
    /// @brief ① の 9 スライスの板 1 枚（見せ方に合わせて置き直すための、元の置き方）。
    struct SlicePanel final {
        Engine::GameObjectHandle m_handle;
        Engine::Vector2 m_position;  ///< ① の真ん中からの位置（基準の解像度の画素）
        Engine::Vector2 m_size;      ///< 大きさ
        float m_borderScale = 1.0f;  ///< 枠の倍率（キー 3 の倍率を掛ける前）
        bool m_shouldDrawCenter = true;
    };

    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 背景（床と遠い柱と太陽）を組む。
    void BuildBackground();

    /// @brief ① 9 スライスの板を作る。
    void BuildSliceGroup();

    /// @brief ② 入れ子の親と子を作る。
    void BuildNestedGroup();

    /// @brief ③ 四隅と真ん中に付けた UI を作る。
    void BuildAnchorGroup();

    /// @brief 今の見せる物・入れ子の状態・枠の倍率で、置き方を当てる。
    void ApplyLayout();

    /// @brief 今の状態を Debug の窓に出す文にする。
    void UpdateStatus();

    std::vector<SlicePanel> m_slicePanels;
    Engine::GameObjectHandle m_nestedParent;
    std::vector<Engine::GameObjectHandle> m_anchorObjects; ///< ③ の画面に付けた物（四隅と真ん中）
    std::size_t m_showMode = 0;                            ///< 0 全部、1 ① だけ、2 ② だけ、3 ③ だけ
    std::size_t m_nestedState = 0;                         ///< 0 元、1 回す、2 縮める、3 透明
    std::size_t m_borderScaleIndex = 0;                    ///< 0 倍率 1、1 倍率 2、2 倍率 0.5
    bool m_isSmallReference = false;                       ///< 基準の解像度が 1280 × 720 か（false なら 1920 × 1080）
};
