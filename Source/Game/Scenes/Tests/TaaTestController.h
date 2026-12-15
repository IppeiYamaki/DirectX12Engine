#pragma once

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"

/// @brief TaaTestScene の、縁の取り方を切り替えるキー（1 MSAA、2 TAA、3 なし、4 ジッターの並び 8 と 16）。
/// @note  同じ Scene の "MainCamera" の CameraComponent を替え、同じ GameObject の TestSceneHelp の文に今の値を書く。動くのは再生の間だけ（Update）。
class TaaTestController final : public Engine::Component {
public:
    /// @brief 欄の表（欄は無い。登録だけ。FW12-ARC-008）。
    static void Describe(Engine::TypeBuilder<TaaTestController>& t);

    void OnStart() override;
    void Update(float deltaTime) override;

private:
    /// @brief 今の値を、同じ GameObject の TestSceneHelp の文に書く。
    void WriteHelp();
};
