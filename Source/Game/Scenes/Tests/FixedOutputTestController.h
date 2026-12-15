#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"

/// @brief FixedOutputTestScene の、固定の出力を入り切りするキー（1）と、マウスの位置の印を動かす部品。
/// @note  同じ Scene の "MainCamera" の CameraComponent と "PointerMark" の UiImage を替え、同じ GameObject の TestSceneHelp の文に、今の画面の大きさと窓の大きさと
///        マウスの位置（出力の画素）を書く。動くのは再生の間だけ（Update）。
class FixedOutputTestController final : public Engine::Component {
public:
    /// @brief 欄の表（欄は無い。登録だけ。FW12-ARC-008）。
    static void Describe(Engine::TypeBuilder<FixedOutputTestController>& t);

    void OnStart() override;
    void Update(float deltaTime) override;

private:
    /// @brief 今の値を、同じ GameObject の TestSceneHelp の文に書く（変わったときだけ）。
    void WriteHelp();

    int m_lastMouseX = -1000000; ///< 前に書いたマウスの位置（出力の画素。変わったときだけ文を作り直す）
    int m_lastMouseY = -1000000;
    int m_lastViewportWidth = 0; ///< 前に書いた画面の大きさ
    int m_lastViewportHeight = 0;
    int m_lastWindowWidth = 0; ///< 前に書いた窓の大きさ
    int m_lastWindowHeight = 0;
};
