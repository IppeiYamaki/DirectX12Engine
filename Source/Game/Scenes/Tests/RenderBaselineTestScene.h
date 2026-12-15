#pragma once

#include <memory>
#include <string>

#include "Engine/Scene/Scene.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"

struct RenderBaselineTerrainOptions;

namespace Engine {
    class GameObject;
    struct Model;
} // namespace Engine

/// @brief 要件「描画の基準の絵（描画の見比べの基準を撮る場面）」のテストの Scene（FW12-SCN-001）。DemoScene の既定の配置を、描画に要る物だけ移した物。
/// @note  視点と描画の設定は、見せ方（TestContext::m_variant。起動の引数 --scene-variant=<名前> か、回帰テストの組の variant）で選ぶ。空なら main。
///        main は DemoScene の既定の視点（(0, 2.5, -5) から原点を見る）で、回る立方体、奥の Marker 2 つ、格子とガラスの箱、トゥーンの球と PMX の球、
///        PMX の人形、輪郭線の見本の形、火の粉と煙、点の光とスポットの光、影の地面を置く。main_* は main と同じ物を、描画の設定だけ替えて写す
///        （main_rt レイの影、main_ao 遮蔽、main_filmic・main_shoulder 出口の曲線、main_taa TAA、main_plain ブルームとディザなし）。
///        main の物は main 系の見せ方のときだけ置く。ほかの見せ方は、DemoScene で最初は止めていた見本を、その見せ方のときだけ置く（RenderBaselineViews.h）:
///        - pbr・pbr_ibl: PBR の見本（粗さ × 金属の球の列、濡れの列、出っ張りの板、発光の縞の球、glTF の PBR の箱）を列の正面から。pbr_ibl は空からの環境の光 on。
///        - lights: たくさんの光の見本（点光源 1,024 個）と、光を受ける影の地面を main の視点から。
///        - dark: 暗い部屋と懐中電灯を main の視点から（カメラの自動の露出と夜の青み）。
///        - misc: 溶ける見本の球、glTF の箱と親子、UI の 9 スライスと入れ子（絵と字だけ）、計算の熱の板を main の視点から。
///        次の見せ方は、DemoScene を書き換えて撮っていた差分（LT12 の tests/patches/shot12_*.patch）の代わり。main の物に、差分が足した物・カメラ・設定だけを入れる:
///        - terrain: 地形の見本（64 m 四方の丘と小川、水面と滝、石と低木、川霧、斜面の野火、滝つぼの水しぶき。RenderBaselineTerrainView.h）を main の視点から。
///          terrain_stream 小川の淵へ寄る、terrain_fall 滝の正面へ寄る、terrain_spray 滝つぼの下流から滝つぼを見る、terrain_nowildfire 野火なし、
///          terrain_nearfire 原点の近くに燃える点の列を足す。
///        - sky_day・sky_dusk・sky_night: 空を見上げ、空の太陽を高さ 55°・3°・-30°（方位 200°）にし、月を出す（平行光源は替えない）。
///          sky_high: 高さ 12 km から地平線の方を見る（空の太陽 20°）。sky_haze・sky_nohaze: 霞の距離の倍率を 100・0 にする。
///        - sky_tod0〜sky_tod4: 少し上を見て、時刻の見本の段 0〜4（既定・朝・昼・夕方・夜）にする。
///        - sky_cloud_day35・day70・day95・dusk35・night70: 少し上を見て、段 2・2・2・3・4 で雲の量 0.35・0.7・0.95・0.35・0.7。
///          sky_cloud_default35（段 0）と sky_cloud_ground35（段 2）は main の視点で雲の量 0.35。
///        - evening・night: main の視点で時刻の見本の段 3（夕方）・4（夜）。heightfog: 高さの霧。
///        - weather_rain・weather_snow: 雨・雪と風。weather_area: カメラの右前の円の中だけの雨。weather_lightning: 雨と、1.4 秒に雷を 1 回（main の視点）。
///        この場面の決まり:
///        - 物理で動く物（Rigidbody）を置かない（物理の歩みで絵が揺れないように）。
///        - 動く物は、固定の時刻で決まる物だけにする（Spinner、モーション、BoneSwing、種の決まった粒。操作で動かす物と、操作で切り替える物を置かない）。
///        - GPU の粒は決まった順で生む（OnLoad で WeatherSystem::SetDeterministicGpuParticles(true)。枠を取る順で重なる順が揺れないように。濡れの仕組みの滴は出ない）。
///        - 置く物か見せ方の中身を変えたら、描画の基準の絵を撮り直す。
class RenderBaselineTestScene final : public Engine::Scene {
public:
    /// @param context 材料（借用。形の Mesh、Lit と Toon のシェーダー）と見せ方の名前
    explicit RenderBaselineTestScene(const TestContext& context);

#if ENGINE_DEBUG_TOOLS
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif

protected:
    void OnLoad() override;

    /// @brief 雷雨の見せ方（weather_lightning）のときだけ、決まった時刻に雷を 1 回落とす。
    void OnUpdate(float deltaTime) override;

private:
    /// @brief main の視点の物を全部置く（カメラと太陽は除く）。
    /// @param terrain 地形の視点の選び（nullptr なら地形を置かない。置くときは DemoScene と同じく、粒の見本の前に置く）
    void CreateMainObjects(const RenderBaselineTerrainOptions* terrain);

    /// @brief 回る親の立方体（Checker）と、その周りを回る子の立方体を置く。
    void CreateSpinningCubes();

    /// @brief 奥の Marker 2 つ（左は止めたままカメラへ向け、右は回して鼻を光らせる）を置く。
    void CreateMarkers();

    /// @brief 格子の箱（切り抜き、両面、回る）を置く。
    void CreateLatticeCube();

    /// @brief ガラスの箱の赤と青を、回る空の親の下に置く。
    void CreateGlassPair();

    /// @brief ガラスの箱を 1 つ置く。
    void CreateGlassBox(Engine::GameObject& parent, std::string name, const Engine::Vector3& localPosition, const Engine::Vector4& color);

    /// @brief トゥーンの球 3 つ（Lit、Add のスフィアと輪郭線、Multiply のスフィアとリムと反射）と PMX の球を置く。
    void CreateBalls();

    /// @brief PMX の人形（ポーズ、BoneSwing、モーション）を置く。
    void CreatePmxDoll();

    /// @brief 輪郭線の見本の形（球・トーラス・円柱）を置く。
    void CreateShapeSamples();

    /// @brief 火の粉と煙を置く。
    void CreateParticles();

    /// @brief 点の光とスポットの光を置く。
    void CreatePunctualLights();

    /// @brief 読んだモデルを 1 つの物として置く。
    Engine::GameObject& CreateModelObject(std::string name, const Engine::Vector3& position, Engine::Model model);

    TestContext m_context;
    bool m_isLightningPending = false;         ///< まだ雷を落としていない（雷雨の見せ方のときだけ true で始める）
    float m_lightningTimer = 0.0f;             ///< 雷を落とすまでの秒
    Engine::Vector3 m_lightningCameraPosition; ///< 雷の落ちる点を決めるカメラの位置
};
