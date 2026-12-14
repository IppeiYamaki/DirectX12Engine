#pragma once

#include <cstdint>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Scene/Reflection/TypeBuilderFwd.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Utility/Math/Vector3.h"

/// @brief たくさんの光の見本（9e5a）: 決まった箱の中に、小さな色の点光源を、決まった数だけ置いて、ゆっくり回す（点光源とスポットの数の上限が無く、
///        画素ごとに、届く光だけを回す（光の箱。README の「たくさんの光（クラスター）」）ことを見せる）。
/// @note  光は、自分の GameObject の子の GameObject（名前は ManyLight0000 から。LightComponent の点光源）で、最初に動いたとき（OnStart）に作る。
///        位置、色、回り方は、光の番号から決まった式で決める（乱数は使わない。数を増やしても、前からある光は変わらない）。箱の底の近くに多く置く
///        （高さは、0〜1 の値の 3 乗で決める。地面のすぐ上に箱を置くと、地面に色の丸が並ぶ）。光は、自分の場所の周りを、水平の小さな円で回る。
///        Debug の範囲の線は出さない（LightComponent::SetDebugLinesEnabled(false)。数が多いと、デバッグの線の上限を超えるため）。
///        DemoScene では、操作 ToggleManyLights（I）で、この GameObject を止める・動かす（既定は止めたまま。止めている間は、子の光も集められない）。
///        Debug 構成のインスペクターで、数（64〜4,096 個）、届く範囲、強さ、動かすか、光を置く箱の 2 つの角を変えられる（欄の表。エンジン化の E1）。
class ManyLightsSample final : public Engine::Component {
public:
    /// @brief 置ける光の数の下限と上限（上限は、1 つの視点で使える数 Engine::kMaxVisiblePunctualLights と同じ 4,096。.cpp の static_assert が留める。
    ///        場面にほかの点光源とスポットがあると、合わせた数が上限を超える。DemoScene は 2 個あるので、4,096 個にして全部が 1 つの視点に入ると、
    ///        上限を超えた Warn が 1 回出て、遠い 2 個が外れる）。
    static constexpr std::uint32_t kMinLightCount = 1;
    static constexpr std::uint32_t kMaxLightCount = 4096;
    /// @brief 光の数の既定（既定のコンストラクタで作ったとき）。
    static constexpr std::uint32_t kDefaultLightCount = 1024;

    /// @param areaMin    光を置く箱の角（自分の GameObject から見た位置。SetAreaMin）
    /// @param areaMax    光を置く箱の、もう 1 つの角（SetAreaMax）
    /// @param lightCount 光の数（kMinLightCount〜kMaxLightCount。範囲の外はアサートで、範囲に収める）
    ManyLightsSample(const Engine::Vector3& areaMin, const Engine::Vector3& areaMax, std::uint32_t lightCount);

    /// @brief 既定の値（箱は原点の 1 点、光は kDefaultLightCount 個）で作る。箱は SetArea で入れる（エンジン化の E0 ②。データの Scene から作るため）。
    ManyLightsSample() = default;

    /// @brief 欄の表（数、届く範囲、強さ、動かすか、箱の 2 つの角。インスペクター、コードとしてコピー、保存に使う。エンジン化の E1）。
    static void Describe(Engine::TypeBuilder<ManyLightsSample>& t);

    /// @brief 光を置く箱の 2 つの角（自分の GameObject から見た位置。成分ごとに、2 つの角の値の間に置く。どちらの角が大きくてもよい。高さは、
    ///        areaMin の y の側に多く置く）。動き始めた後なら、今ある光の場所を、新しい箱で決め直す。SetArea は、2 つを一度に置く。
    void SetArea(const Engine::Vector3& areaMin, const Engine::Vector3& areaMax);
    void SetAreaMin(const Engine::Vector3& areaMin);
    void SetAreaMax(const Engine::Vector3& areaMax);
    [[nodiscard]] const Engine::Vector3& GetAreaMin() const { return m_areaMin; }
    [[nodiscard]] const Engine::Vector3& GetAreaMax() const { return m_areaMax; }

    /// @brief 光の数を置く（kMinLightCount〜kMaxLightCount。範囲の外はアサートで、変えない）。動き始めた後なら、その場で、足りない光を作り、余った光の破棄を予約する。
    void SetLightCount(std::uint32_t lightCount);
    [[nodiscard]] std::uint32_t GetLightCount() const { return m_lightCount; }

    /// @brief 光 1 個の届く範囲（m。0 より大きい有限の値。ほかはアサートで、変えない。既定 0.35）。
    void SetLightRange(float range);
    [[nodiscard]] float GetLightRange() const { return m_lightRange; }

    /// @brief 光 1 個の強さ（0 以上の有限の値。ほかはアサートで、変えない。既定 1.5）。
    void SetLightIntensity(float intensity);
    [[nodiscard]] float GetLightIntensity() const { return m_lightIntensity; }

    /// @brief 光を回すか（既定 true。false の間は、今の位置で止まる）。
    void SetMoving(bool isMoving) { m_isMoving = isMoving; }
    [[nodiscard]] bool IsMoving() const { return m_isMoving; }

private:
    /// @brief 光 1 個の、番号から決まる値。
    struct LightSeed {
        Engine::Vector3 m_center;   ///< 回る円の中心（自分の GameObject から見た位置）
        float m_orbitRadius = 0.0f; ///< 回る円の半径（m）
        float m_orbitSpeed = 0.0f;  ///< 回る速さ（ラジアン毎秒。負は逆回り）
        float m_orbitPhase = 0.0f;  ///< 時間 0 のときの角度（ラジアン）
    };

    void OnStart() override;
    void Update(float deltaTime) override;

    /// @brief 動き始めた後なら、今ある光の場所を、今の箱で決め直す（箱を変えたとき）。
    void ReplaceLights();

    /// @brief 光の GameObject の数を m_lightCount に合わせる（足りない分を作り、余った分の破棄を予約する）。
    void ResizeLights();

    /// @brief 番号 index の光の、番号から決まる値（箱の中の場所と回り方）。
    [[nodiscard]] LightSeed MakeSeed(std::uint32_t index) const;

    /// @brief seed の光の、時間 m_time の位置（自分の GameObject から見た位置）。
    [[nodiscard]] Engine::Vector3 ComputePosition(const LightSeed& seed) const;

    Engine::Vector3 m_areaMin;
    Engine::Vector3 m_areaMax;
    std::uint32_t m_lightCount = kDefaultLightCount;
    float m_lightRange = 0.35f;
    float m_lightIntensity = 1.5f;
    bool m_isMoving = true;
    bool m_hasStarted = false;                      ///< OnStart が済んだか（済むまでは、SetLightCount は数を覚えるだけ）
    float m_time = 0.0f;                            ///< 回した時間（秒。m_isMoving の間だけ進む）
    std::vector<Engine::GameObjectHandle> m_lights; ///< 作った光の GameObject（番号の順。インスペクターで消された物は Resolve が nullptr を返すので飛ばす）
    std::vector<LightSeed> m_seeds;                 ///< 光ごとの、番号から決まる値（m_lights と同じ並び）
};
