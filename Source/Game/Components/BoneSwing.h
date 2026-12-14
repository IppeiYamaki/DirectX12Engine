#pragma once

#include <string>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"
#include "Engine/Utility/Math/Vector3.h"

/// @brief 同じ GameObject の Animator の骨を、時間で揺らす（Game 側の Component から骨のポーズを置く例）。
/// @note  Update で時間を足し、骨ごとに「軸の周りに 振れ幅 × sin(2π × 時間 / 周期)」の回転を Engine::Animator::SetBoneRotation で置く
///        （Animator は Update のたびに FindComponent で探し、骨は名前で探す。無い Animator と無い骨は何もしない）。
///        時間は Update の deltaTime（Time の倍率を掛けたもの）を足していくので、倍率 0 で止めると、揺らす骨はその時の角度のまま止まる（起動から倍率 0 なら、時間が 0 のままなので休みの姿勢）。
///        揺らす骨は、ほかのコードで置いた回転を毎フレーム上書きする。1 つの GameObject に 2 つ付けることは考えていない。
class BoneSwing final : public Engine::Component {
public:
    /// @brief 揺らす骨 1 本。
    struct Swing {
        std::string m_boneName;   ///< 骨の日本語の名前（UTF-8）
        Engine::Vector3 m_axis;   ///< 回す軸（骨の親の空間。このフレームワークの軸。正規化しなくてよい）
        float m_amplitude = 0.0f; ///< 振れ幅（ラジアン。片側の角度）

        /// @brief 欄の表（骨の名前、軸、振れ幅。揺らす骨の配列の欄の中身。エンジン化の E1）。
        static void Describe(Engine::StructBuilder<Swing>& t);
    };

    /// @param swings 揺らす骨
    /// @param period 1 往復の秒数（0 より大きい有限の値）
    BoneSwing(std::vector<Swing> swings, float period);

    /// @brief 既定の値（揺らす骨なし、周期 1 秒）で作る。値はセッターで入れる（エンジン化の E0 ②）。
    BoneSwing() = default;

    /// @brief 欄の表（振れ幅の倍率、周期、揺らす骨。インスペクター、コードとしてコピー、保存に使う。エンジン化の E1）。
    static void Describe(Engine::TypeBuilder<BoneSwing>& t);

    /// @brief 揺らす骨の一覧を替える（往復の時間は今のまま続ける）。
    void SetSwings(std::vector<Swing> swings) { m_swings = std::move(swings); }
    [[nodiscard]] const std::vector<Swing>& GetSwings() const { return m_swings; }

    /// @brief 1 往復の秒数（0 より大きい有限の値。それ以外はアサートし、変えない）。
    void SetPeriod(float period);
    [[nodiscard]] float GetPeriod() const { return m_period; }

    /// @brief 全部の骨の振れ幅に掛ける倍率（0 以上の有限の値。それ以外はアサートし、変えない。0 なら休みの姿勢）。
    void SetAmplitudeScale(float amplitudeScale);
    [[nodiscard]] float GetAmplitudeScale() const { return m_amplitudeScale; }

private:
    void Update(float deltaTime) override;

    std::vector<Swing> m_swings;
    float m_period = 1.0f;
    float m_amplitudeScale = 1.0f;
    float m_time = 0.0f; ///< 1 往復の中の時間（秒。0 以上、周期より小さい）
};
