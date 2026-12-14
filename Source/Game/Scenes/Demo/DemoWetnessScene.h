#pragma once

#include <cstddef>
#include <vector>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「濡れ」（作品 1 の 3。濡れの仕組み wt0〜wt5）。石の台の上に、布・木・石・金属・肌の 5 つの物を並べ、同じ物を乾いた状態と濡れた状態で比べる。
/// @note  物はどれも Wetness の Component を持ち、流れ（頂点の水）を付ける。雨のときは、天気の雨で濡れ、表を伝う筋と水滴が出る。
///        樹皮・土・石の絵と石の形は、桜とたき火の Scene の材料を借りる（初めて開くと数十秒かかる。作れなければ色だけの材質）。
///        数字のキー: 1 乾き ⇄ 濡れ（雨なし）、2 雨 off ⇄ on（乾いた所から雨で濡れていき、筋と水滴が流れる）、3 濡れの 5 段の列（0〜1）を出す ⇄ 消す。
class DemoWetnessScene final : public PhotoScene {
public:
    explicit DemoWetnessScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;
    void ApplyState();

    std::vector<Engine::GameObjectHandle> m_wetObjects; ///< 濡らす物（台と 5 つの物）
    Engine::GameObjectHandle m_levelRow;                ///< 濡れの 5 段の列の親
    bool m_isWet = false;
    bool m_isRaining = false;
    bool m_isLevelRowVisible = false;
};
