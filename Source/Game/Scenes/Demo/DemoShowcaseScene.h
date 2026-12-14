#pragma once

#include <cstddef>

#include "Engine/Scene/GameObjectHandle.h"
#include "Game/Photo/PhotoScene.h"

/// @brief 撮影用の Scene「全体」（写真 1。写真 2 の描画のパスの流れと、写真 13 のエディターも、この Scene を Debug の窓ごと撮る）。金属と粗さの違う球、
///        空を映す金属のトーラスの像、発光の柱と球、影を落とす柱の弧と積んだ箱、切り抜きの格子の箱、法線マップの板、遠くまで続く床、空を、1 枚に入れる。
/// @note  数字のキー: 1 遮蔽（AO）、2 影の付け方（シャドウマップ ⇄ レイの影）、3 ブルーム、4 出口の曲線（S 字 ⇄ 切るだけ）。入ったときは、AO on、
///        シャドウマップ、ブルーム on、S 字（途中の的の窓に AO の的を出すため、AO は on で始める。DXR を使えない GPU では、今の形どおり Warn が 1 回出て、
///        AO とレイの影は効かない）。C でカメラを 3 か所（正面の引き（人形の立つ台が真ん中）、高い所から、像の近く）に替える。
///        人形の置き場所を、真ん中の丸い台の上に 2 つ空けてある（DollSlot_XBot と DollSlot_VRoid。FBX と VRM の読み込みが入ったら置く）。
///        空からの環境の光（9e1c）は、main に入った後に on にする行を足す。
class DemoShowcaseScene final : public PhotoScene {
public:
    explicit DemoShowcaseScene(const PhotoContext& context);

private:
    void BuildScene() override;
    void OnVariantKey(std::size_t index) override;

    /// @brief 今の AO・影の付け方・ブルーム・出口の曲線を当てる。
    void ApplyState();

    /// @brief 床、丸い台、後ろの柱の弧を作る。
    void CreateStage();
    /// @brief 金属と粗さの違う球の並び（台座つき）を作る。
    void CreateMaterialSpheres();
    /// @brief 金属のトーラスの像、発光の柱と球、積んだ箱、格子の箱、法線マップの板を作る。
    void CreateProps();

    Engine::GameObjectHandle m_sun; ///< 影の付け方を替える平行光源
    bool m_isAoOn = true;           ///< 遮蔽（AO）を掛けるか
    bool m_isRayTraced = false;     ///< レイの影にするか（false はシャドウマップ）
    bool m_isBloomOn = true;        ///< ブルームを掛けるか
    bool m_isFilmic = true;         ///< 出口の曲線を S 字にするか（false は切るだけ）
};
