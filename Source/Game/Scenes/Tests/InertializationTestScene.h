#pragma once

#include <memory>

#include "Engine/Scene/Scene.h"

namespace Engine {
    class Shader;
} // namespace Engine

/// @brief 要件「モーションの遷移の慣性化」（Backlog 21。Animator::InertializeMotion）のテストの Scene（FW12-SCN-001）。
/// @note  PmxDoll を左右に 2 体並べ、どちらにも MotionSwitcher（PmxDollWave と「なし」。秒数 0.5）を付ける。左の人形（InertializationCrossFade）は
///        切り替えの形が「混ぜ」、右の人形（InertializationInertialize）は「慣性化」。Debug のインスペクターの MotionSwitcher で、それぞれを切り替えて比べる
///        （欄の「切り替えの形」で、どちらの人形も形を替えられる）。手元の素材の物は置かない（FW12-AST-001。レーンの手の確かめの写しだけが、差分で足す）。
class InertializationTestScene final : public Engine::Scene {
public:
    /// @param toonShader 人形の材質に使う、標準の Toon のシェーダー（共有する）
    explicit InertializationTestScene(std::shared_ptr<Engine::Shader> toonShader);

private:
    void OnLoad() override;

#if ENGINE_DEBUG_TOOLS
    /// @brief □（停止）で作り直す InertializationTestScene（8c-2b）。
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

    /// @brief PmxDoll を 1 体置き、PmxDollWave を再生して、MotionSwitcher（切り替えの形 isInertial）を付ける。
    void CreateDoll(const char* name, float x, bool isInertial);

    std::shared_ptr<Engine::Shader> m_toonShader; ///< 標準の Toon のシェーダー（共有する）
};
