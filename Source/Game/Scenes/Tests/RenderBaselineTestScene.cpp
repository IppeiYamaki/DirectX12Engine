#include "Game/Scenes/Tests/RenderBaselineTestScene.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Animation/ModelMorphs.h"
#include "Engine/Graphics/Animation/ModelPhysics.h"
#include "Engine/Graphics/Animation/ModelSkeleton.h"
#include "Engine/Graphics/Animation/MotionClip.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Render/AntiAliasingMode.h"
#include "Engine/Render/ShadowTechnique.h"
#include "Engine/Render/ToneMappingMode.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/ParticleEmitter.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/WeatherSystem.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/BoneSwing.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Scenes/Tests/RenderBaselineTerrainView.h"
#include "Game/Scenes/Tests/RenderBaselineViews.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"

namespace {
    // 値は DemoScene の既定の配置と同じ（DemoScene.cpp の定数と OnLoad の値。DemoScene を消した後は、ここが基準の絵の値の正になる）

    /// @brief 空の太陽と月の向きを、平行光源と別に決める値（shot12_sky_a4*.patch。角は度。平行光源の向きは変えない）。
    struct SkySunOverride {
        float m_sunElevation;
        float m_sunAzimuth;
        bool m_isMoonEnabled = false;
        float m_moonElevation = 0.0f;
        float m_moonAzimuth = 0.0f;
    };

    /// @brief 見せ方 1 つ（名前と視点と、既定から替える描画の設定）。
    struct BaselineVariant {
        std::string_view m_name;                                        ///< 見せ方の名前（--scene-variant と回帰の組の variant に書く）
        RenderBaselineView m_view = RenderBaselineView::Main;           ///< 視点（置く物とカメラ。RenderBaselineViews.h）
        bool m_isSunShadowRayTraced = false;                            ///< 太陽の影をレイトレースの影にする（shot12_rt.patch と同じ）
        bool m_isAmbientOcclusionEnabled = false;                       ///< 遮蔽（AO）を on にする（shot12_ao.patch と同じ）
        std::optional<Engine::ToneMappingMode> m_toneMappingMode;       ///< 出口の曲線（無ければ既定。shot12_tonemap_*.patch と同じ）
        std::optional<Engine::AntiAliasingMode> m_antiAliasingMode;     ///< 縁の取り方（無ければ既定。shot12_taa.patch と同じ）
        bool m_isBloomAndDitherEnabled = true;                          ///< ブルームとディザ（false で両方切る。shot12_plain.patch と同じ）
        bool m_isEnvironmentLightingEnabled = false;                    ///< 空から作る環境の光（DemoScene の既定は off。shot12_ibl.patch が on）
        std::optional<RenderBaselineCamera> m_camera;                   ///< カメラの位置と見る点（無ければ視点の既定。差分がカメラを替えた見せ方）
        bool m_isSprayCamera = false;                                   ///< 滝つぼの下流から滝つぼを見るカメラ（shot12_spraycam.patch。高さは地形から決める）
        bool m_hasWildfire = true;                                      ///< 地形の視点で斜面の野火を置く（shot12_nowildfire.patch が外す）
        bool m_hasNearFire = false;                                     ///< 地形の視点で原点の近くに燃える点の列を置く（shot12_nearfire.patch）
        std::optional<SkySunOverride> m_skySun;                         ///< 空の太陽と月の向き（shot12_sky_a4*.patch）
        std::optional<float> m_hazeDistanceScale;                       ///< 空の霞の距離の倍率（shot12_sky_a5_*.patch）
        std::optional<float> m_cloudCoverage;                           ///< 雲の量（shot12_sky_b_*.patch）
        std::uint8_t m_timeOfDayStage = 0;                              ///< 時刻の見本の段（0 既定、1 朝、2 昼、3 夕方、4 夜。CycleTimeOfDay を n 回呼んだ後の値）
        RenderBaselineWeather m_weather = RenderBaselineWeather::Clear; ///< 天気（shot12_heightfog・rain・snow・rainarea・lightning.patch）
    };

    /// @brief main の視点のカメラの位置（Marker の 1 つ目と人形の前は、この位置へ向ける）。
    constexpr Engine::Vector3 kCameraPosition = kRenderBaselineMainCameraPosition;
    /// @brief 差分が替えたカメラ（位置と見る点）。
    /// - 地形の小川の淵を近くから（shot12_water_stream）、滝を正面の近くから（shot12_waterfall）
    constexpr RenderBaselineCamera kStreamCamera{ Engine::Vector3(9.0f, 1.0f, 16.0f), Engine::Vector3(14.0f, -2.2f, 30.0f) };
    constexpr RenderBaselineCamera kWaterfallCamera{ Engine::Vector3(11.5f, -0.6f, 24.5f), Engine::Vector3(13.2f, -1.6f, 34.0f) };
    /// - 空を見上げる（shot12_sky_a4_*）、高さ 12 km から地平線の方を見る（shot12_sky_a4b_high）
    constexpr RenderBaselineCamera kSkyUpCamera{ kCameraPosition, kCameraPosition + Engine::Vector3(-0.302f, 0.469f, -0.830f) * 10.0f };
    constexpr Engine::Vector3 kSkyHighPosition = kCameraPosition + Engine::Vector3(0.0f, 12000.0f, 0.0f);
    constexpr RenderBaselineCamera kSkyHighCamera{ kSkyHighPosition, kSkyHighPosition + Engine::Vector3(-0.342f, 0.05f, -0.940f) * 10.0f };
    /// - 空が半分ほど写るように少し上を見る（shot12_sky_a6_tod*・shot12_sky_b_* の多く）
    constexpr RenderBaselineCamera kTimeOfDayCamera{ kCameraPosition, Engine::Vector3(0.0f, 3.5f, 0.0f) };
    /// @brief 空の太陽と月（shot12_sky_a4_day・dusk・night は太陽の高さだけが違う。a4b_high は月を出さない）。
    constexpr SkySunOverride kSkyDay{ 55.0f, 200.0f, true, 34.0f, 200.0f };
    constexpr SkySunOverride kSkyDusk{ 3.0f, 200.0f, true, 34.0f, 200.0f };
    constexpr SkySunOverride kSkyNight{ -30.0f, 200.0f, true, 34.0f, 200.0f };
    constexpr SkySunOverride kSkyHigh{ 20.0f, 200.0f };

    /// @brief 見せ方の表（先頭が既定の main）。足したら、描画の基準の絵も撮る。名前は変えない（回帰の組と基準の絵が名前で引く）。
    /// @note  main と pbr・lights・dark・misc の 12 個の後は、DemoScene を書き換えて撮っていた差分（LT12 の tests/patches/shot12_*.patch）の代わり。
    ///        DemoScene の既定の物（main の物）に、差分が足した物・替えたカメラ・設定だけを入れる。
    constexpr auto kVariants = std::to_array<BaselineVariant>({
        { .m_name = "main" },
        { .m_name = "main_rt", .m_isSunShadowRayTraced = true },
        { .m_name = "main_ao", .m_isAmbientOcclusionEnabled = true },
        { .m_name = "main_filmic", .m_toneMappingMode = Engine::ToneMappingMode::Filmic },
        { .m_name = "main_shoulder", .m_toneMappingMode = Engine::ToneMappingMode::Shoulder },
        { .m_name = "main_taa", .m_antiAliasingMode = Engine::AntiAliasingMode::Taa },
        { .m_name = "main_plain", .m_isBloomAndDitherEnabled = false },
        { .m_name = "pbr", .m_view = RenderBaselineView::Pbr },
        { .m_name = "pbr_ibl", .m_view = RenderBaselineView::Pbr, .m_isEnvironmentLightingEnabled = true },
        { .m_name = "lights", .m_view = RenderBaselineView::Lights },
        { .m_name = "dark", .m_view = RenderBaselineView::Dark },
        { .m_name = "misc", .m_view = RenderBaselineView::Misc },
        // 地形の見本（shot12_terrain.patch と、それに重ねた差分）
        { .m_name = "terrain", .m_view = RenderBaselineView::Terrain },
        { .m_name = "terrain_stream", .m_view = RenderBaselineView::Terrain, .m_camera = kStreamCamera },
        { .m_name = "terrain_fall", .m_view = RenderBaselineView::Terrain, .m_camera = kWaterfallCamera },
        { .m_name = "terrain_spray", .m_view = RenderBaselineView::Terrain, .m_isSprayCamera = true },
        { .m_name = "terrain_nowildfire", .m_view = RenderBaselineView::Terrain, .m_hasWildfire = false },
        { .m_name = "terrain_nearfire", .m_view = RenderBaselineView::Terrain, .m_hasNearFire = true },
        // 空（shot12_sky_a4*・a5_*.patch）
        { .m_name = "sky_day", .m_camera = kSkyUpCamera, .m_skySun = kSkyDay },
        { .m_name = "sky_dusk", .m_camera = kSkyUpCamera, .m_skySun = kSkyDusk },
        { .m_name = "sky_night", .m_camera = kSkyUpCamera, .m_skySun = kSkyNight },
        { .m_name = "sky_high", .m_camera = kSkyHighCamera, .m_skySun = kSkyHigh },
        { .m_name = "sky_haze", .m_hazeDistanceScale = 100.0f },
        { .m_name = "sky_nohaze", .m_hazeDistanceScale = 0.0f },
        // 時刻の見本（shot12_sky_a6_tod*.patch）
        { .m_name = "sky_tod0", .m_camera = kTimeOfDayCamera },
        { .m_name = "sky_tod1", .m_camera = kTimeOfDayCamera, .m_timeOfDayStage = 1 },
        { .m_name = "sky_tod2", .m_camera = kTimeOfDayCamera, .m_timeOfDayStage = 2 },
        { .m_name = "sky_tod3", .m_camera = kTimeOfDayCamera, .m_timeOfDayStage = 3 },
        { .m_name = "sky_tod4", .m_camera = kTimeOfDayCamera, .m_timeOfDayStage = 4 },
        // 雲（shot12_sky_b_*.patch。default35 と ground35 は既定のカメラ）
        { .m_name = "sky_cloud_day35", .m_camera = kTimeOfDayCamera, .m_cloudCoverage = 0.35f, .m_timeOfDayStage = 2 },
        { .m_name = "sky_cloud_day70", .m_camera = kTimeOfDayCamera, .m_cloudCoverage = 0.7f, .m_timeOfDayStage = 2 },
        { .m_name = "sky_cloud_day95", .m_camera = kTimeOfDayCamera, .m_cloudCoverage = 0.95f, .m_timeOfDayStage = 2 },
        { .m_name = "sky_cloud_default35", .m_cloudCoverage = 0.35f },
        { .m_name = "sky_cloud_dusk35", .m_camera = kTimeOfDayCamera, .m_cloudCoverage = 0.35f, .m_timeOfDayStage = 3 },
        { .m_name = "sky_cloud_ground35", .m_cloudCoverage = 0.35f, .m_timeOfDayStage = 2 },
        { .m_name = "sky_cloud_night70", .m_camera = kTimeOfDayCamera, .m_cloudCoverage = 0.7f, .m_timeOfDayStage = 4 },
        // 時刻と霧（shot12_evening・night・heightfog.patch。既定のカメラ）
        { .m_name = "evening", .m_timeOfDayStage = 3 },
        { .m_name = "night", .m_timeOfDayStage = 4 },
        { .m_name = "heightfog", .m_weather = RenderBaselineWeather::HeightFog },
        // 天気（shot12_rain・snow・rainarea・lightning.patch。既定のカメラ）
        { .m_name = "weather_rain", .m_weather = RenderBaselineWeather::Rain },
        { .m_name = "weather_snow", .m_weather = RenderBaselineWeather::Snow },
        { .m_name = "weather_area", .m_weather = RenderBaselineWeather::RainArea },
        { .m_name = "weather_lightning", .m_weather = RenderBaselineWeather::Thunderstorm },
    });

    /// @brief 背景の色（空を付けるので、空を止めたときだけ見える）と、空の地面の色。
    constexpr Engine::Vector4 kClearColor(0.62f, 0.66f, 0.72f, 1.0f);
    constexpr Engine::Vector3 kSkyGroundColor(0.55f, 0.58f, 0.63f);
    /// @brief ブルームの閾値と強さ。
    constexpr float kBloomThreshold = 1.0f;
    constexpr float kBloomIntensity = 0.3f;
    /// @brief 太陽の向き（光の進む向き）。
    constexpr Engine::Vector3 kSunDirection(0.5f, -1.0f, 0.3f);

    /// @brief 回る親の立方体の色と回す速さ、子の立方体の位置・大きさ・色・回す速さ。
    constexpr Engine::Vector4 kParentCubeColor(1.0f, 0.55f, 0.2f, 1.0f);
    constexpr float kParentCubeSpinDegrees = 45.0f;
    constexpr Engine::Vector3 kChildCubePosition(1.8f, 0.0f, 0.0f);
    constexpr float kChildCubeSize = 0.4f;
    constexpr Engine::Vector4 kChildCubeColor(0.25f, 0.6f, 1.0f, 1.0f);
    constexpr float kChildCubeSpinDegrees = 180.0f;

    /// @brief Marker の位置、モデル、回る Marker の鼻の色と発光の強さと回す速さ。
    constexpr Engine::Vector3 kMarkerPosition(-1.5f, -1.5f, 2.2f);
    constexpr Engine::Vector3 kSpinningMarkerPosition(1.5f, -1.5f, 2.2f);
    constexpr std::string_view kMarkerModelPath = "Models/Marker/Marker.obj";
    constexpr Engine::Vector4 kSpinningMarkerNoseColor(0.2f, 0.45f, 1.0f, 1.0f);
    constexpr float kSpinningMarkerNoseEmission = 1.0f;
    constexpr float kSpinningMarkerSpinDegrees = 30.0f;

    /// @brief テクスチャ。
    constexpr std::string_view kCheckerTexturePath = "Textures/Checker.png";
    constexpr std::string_view kLatticeTexturePath = "Textures/Lattice.png";
    constexpr std::string_view kToonRampTexturePath = "Textures/ToonRamp.png";
    constexpr std::string_view kSphereRimTexturePath = "Textures/SphereRim.png";
    constexpr std::string_view kSphereSoftTexturePath = "Textures/SphereSoft.png";

    /// @brief 格子の箱の位置・色・回す速さ。
    constexpr Engine::Vector3 kLatticeCubePosition(-2.1f, 1.1f, 1.8f);
    constexpr Engine::Vector4 kLatticeCubeColor(0.3f, 0.85f, 0.75f, 1.0f);
    constexpr float kLatticeCubeSpinDegrees = 30.0f;

    /// @brief ガラスの箱の組の位置・回す速さ、箱の親からの位置・大きさ・色。
    constexpr Engine::Vector3 kGlassPairPosition(2.1f, 1.1f, 1.8f);
    constexpr float kGlassPairSpinDegrees = 30.0f;
    constexpr Engine::Vector3 kGlassBoxOffset(0.25f, 0.0f, 0.35f);
    constexpr float kGlassBoxSize = 0.5f;
    constexpr Engine::Vector4 kGlassRedColor(1.0f, 0.2f, 0.15f, 0.4f);
    constexpr Engine::Vector4 kGlassBlueColor(0.15f, 0.4f, 1.0f, 0.4f);

    /// @brief トゥーンの球のモデルと位置（左の Lit の球は CreateRenderBaselineLitBall が置く）。
    constexpr std::string_view kToonBallModelPath = kRenderBaselineBallModelPath;
    constexpr Engine::Vector3 kToonBallPosition(0.25f, -2.2f, -1.0f);
    constexpr Engine::Vector3 kToonBallSoftPosition(1.4f, -2.2f, -1.0f);
    /// @brief Add の球の色（Lit の球と同じ）・輪郭線。
    constexpr Engine::Vector4 kToonBallColor = kRenderBaselineBallColor;
    constexpr Engine::Vector4 kToonBallOutlineColor(0.05f, 0.04f, 0.04f, 1.0f);
    constexpr float kToonBallOutlineSize = 1.5f;
    /// @brief Multiply の球の色・輪郭線・反射・リム。
    constexpr Engine::Vector4 kToonBallSoftColor(0.55f, 0.8f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kToonBallSoftOutlineColor(0.05f, 0.08f, 0.3f, 1.0f);
    constexpr float kToonBallSoftOutlineSize = 2.5f;
    constexpr Engine::Vector3 kToonBallSoftSpecularColor(0.5f, 0.5f, 0.5f);
    constexpr float kToonBallSoftSpecularPower = 40.0f;
    constexpr float kToonBallSoftSpecularSoftness = 0.0f;
    constexpr Engine::Vector3 kToonBallSoftRimColor(0.6f, 0.7f, 0.8f);
    constexpr float kToonBallSoftRimPower = 3.0f;
    constexpr float kToonBallSoftRimSoftness = 0.5f;

    /// @brief PMX の球のモデルと位置。
    constexpr std::string_view kPmxBallModelPath = "Models/PmxBall/PmxBall.pmx";
    constexpr Engine::Vector3 kPmxBallPosition(-2.7f, -2.2f, -1.0f);

    /// @brief PMX の人形のモデル・モーション・位置。
    constexpr std::string_view kPmxDollModelPath = "Models/PmxDoll/PmxDoll.pmx";
    constexpr std::string_view kPmxDollMotionPath = "Models/PmxDoll/PmxDollWave.vmd";
    constexpr Engine::Vector3 kPmxDollPosition(-1.7f, -2.0f, -0.2f);
    /// @brief 人形のコードのポーズ（左腕を上げる Z の周りの度、右ひざを曲げる X の周りの度）。
    constexpr float kPmxDollLeftArmRaiseDegrees = -60.0f;
    constexpr float kPmxDollRightKneeBendDegrees = 60.0f;
    /// @brief 人形の BoneSwing の 1 往復の秒数と振れ幅（片側の度）。
    constexpr float kPmxDollSwingPeriod = 2.0f;
    constexpr float kPmxDollRightArmSwingDegrees = 30.0f;
    constexpr float kPmxDollHeadSwingDegrees = 30.0f;
    constexpr float kPmxDollLeftLegSwingDegrees = 25.0f;

    /// @brief 地面の面の高さ（影の地面と、形の見本の置き場）。
    constexpr float kGroundY = kRenderBaselineGroundY;

    /// @brief 形の見本の大きさ（DemoScene の DemoMeshes の大きさ。PhotoKit の大きさ 1 の形を、Transform の大きさでこの大きさにする）。
    /// @note  トーラスは輪と管の比が DemoMeshes（0.25 と 0.08）と PhotoKit（0.5 と 0.2）で違い、同じ大きさにはできない。輪の半径を合わせ（0.5 倍）、
    ///        管の半径は 0.1 になる（DemoScene より少し太い）。
    constexpr float kSampleSphereRadius = 0.25f;
    constexpr float kSampleCylinderRadius = 0.2f;
    constexpr float kSampleCylinderHeight = 0.5f;
    constexpr float kSampleTorusScale = 0.5f;
    constexpr float kSampleTorusMinorRadius = 0.2f * kSampleTorusScale;
    /// @brief 形の見本の位置（地面の上に置く）。
    constexpr Engine::Vector3 kSampleSpherePosition(-0.8f, kGroundY + kSampleSphereRadius, 0.45f);
    constexpr Engine::Vector3 kSampleTorusPosition(0.0f, kGroundY + kSampleTorusMinorRadius, 0.65f);
    constexpr Engine::Vector3 kSampleCylinderPosition(0.8f, kGroundY + kSampleCylinderHeight * 0.5f, 0.45f);
    /// @brief 形の見本の色、円柱の輪郭線、トーラスを回す速さ。
    constexpr Engine::Vector4 kSampleSphereColor(0.6f, 0.85f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kSampleCylinderColor(1.0f, 0.85f, 0.4f, 1.0f);
    constexpr Engine::Vector4 kSampleCylinderOutlineColor(0.05f, 0.04f, 0.04f, 1.0f);
    constexpr float kSampleCylinderOutlineSize = 1.5f;
    constexpr Engine::Vector4 kSampleTorusColor(0.95f, 0.65f, 0.9f, 1.0f);
    constexpr float kSampleTorusSpinDegrees = 30.0f;

    /// @brief 火花と煙の出す所と色（粒の乱数は ParticleEmitter の既定の種 1。DemoScene と同じ）。
    constexpr Engine::Vector3 kSparksPosition(-0.6f, 1.0f, 2.5f);
    constexpr Engine::Vector3 kSmokePosition(0.6f, 0.8f, 2.5f);
    constexpr Engine::Vector4 kSparksStartColor(1.0f, 0.3f, 0.0f, 0.8f);
    constexpr Engine::Vector4 kSparksEndColor(1.0f, 0.35f, 0.0f, 0.0f);
    constexpr Engine::Vector4 kSmokeStartColor(0.3f, 0.3f, 0.33f, 0.5f);
    constexpr Engine::Vector4 kSmokeEndColor(0.45f, 0.45f, 0.48f, 0.0f);

    /// @brief 点の光（止めたまま。DemoScene の操作 Move で動かす部分は無い）。
    constexpr Engine::Vector3 kPointLightPosition(0.3f, -1.4f, -2.0f);
    constexpr Engine::Vector3 kPointLightColor(1.0f, 0.6f, 0.25f);
    constexpr float kPointLightIntensity = 0.133f;
    constexpr float kPointLightRange = 3.0f;
    /// @brief スポットの光。
    constexpr Engine::Vector3 kSpotLightPosition(-0.6f, -0.5f, 0.6f);
    constexpr Engine::Vector3 kSpotLightTarget(-0.6f, kGroundY, 0.8f);
    constexpr Engine::Vector3 kSpotLightColor(0.7f, 0.8f, 1.0f);
    constexpr float kSpotLightIntensity = 8.35f;
    constexpr float kSpotLightRange = 8.0f;
    constexpr float kSpotLightAngleDegrees = 40.0f;
    constexpr float kSpotLightInnerAngleDegrees = 25.0f;

    /// @brief 見せ方の名前を「, 」でつないだ文（ログと説明の文に出す）。
    [[nodiscard]] std::string JoinVariantNames() {
        std::string names;
        for (const BaselineVariant& variant : kVariants) {
            if (!names.empty()) {
                names += ", ";
            }
            names += variant.m_name;
        }
        return names;
    }

    /// @brief 名前の見せ方を引く（空なら main。知らない名前なら Error を 1 行出して main）。
    [[nodiscard]] const BaselineVariant& FindVariant(std::string_view name) {
        if (name.empty()) {
            return kVariants.front();
        }
        const auto found = std::ranges::find(kVariants, name, &BaselineVariant::m_name);
        if (found != kVariants.end()) {
            return *found;
        }
        ENGINE_LOG_ERROR(std::format("failed: RenderBaselineTestScene does not know the variant \"{}\"; it shows {} (known variants: {}).", name,
            kVariants.front().m_name, JoinVariantNames()));
        return kVariants.front();
    }

    /// @brief ASCII の文を wstring にする（見せ方の名前を説明の文に入れる。名前は ASCII だけ）。
    [[nodiscard]] std::wstring ToWideAscii(std::string_view text) { return std::wstring(text.begin(), text.end()); }

    /// @brief 形の物を 1 つ置く（単色か、テクスチャを掛けた Material）。
    Engine::GameObject& CreateShape(Engine::Scene& scene, const char* name, std::shared_ptr<Engine::Mesh> mesh, std::shared_ptr<Engine::Material> material,
        const Engine::Vector3& position, const Engine::Vector3& scale) {
        Engine::GameObject& object = scene.CreateObject(name);
        object.GetTransform().SetLocalPosition(position);
        object.GetTransform().SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(std::move(mesh));
        renderer.SetMaterial(std::move(material));
        return object;
    }
} // namespace

RenderBaselineTestScene::RenderBaselineTestScene(const TestContext& context) : m_context(context) {
    ENGINE_ASSERT(context.m_kit != nullptr, "RenderBaselineTestScene needs a kit.");
}

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> RenderBaselineTestScene::CreateFreshCopy() const { return std::make_unique<RenderBaselineTestScene>(m_context); }
#endif

void RenderBaselineTestScene::OnLoad() {
    const BaselineVariant& variant = FindVariant(m_context.m_variant);
    // GPU の粒（天気・火の粉・水しぶき・滝）の枠を決まった順に使う（空きの列の取り合いの順で、粒の重なる順が撮るたびに変わらないように）
    GetWeather().SetDeterministicGpuParticles(true);

    // カメラ（DemoScene の MainCamera と同じ背景・ブルーム・空・ディザ。置き場所は視点か見せ方で、描画の設定は見せ方で替える）
    const PhotoKit& kit = *m_context.m_kit;
    RenderBaselineCamera view = variant.m_camera.value_or(GetRenderBaselineCamera(variant.m_view));
    if (variant.m_isSprayCamera) {
        // 地形の材料を作れなければ、視点の既定のカメラのまま（Warn は地形を置く所が出す）
        view = TryGetRenderBaselineSprayCamera(kit).value_or(view);
    }
    Engine::GameObject& camera = CreateObject("MainCamera");
    camera.GetTransform().SetLocalPosition(view.m_position);
    camera.GetTransform().LookAt(view.m_target);
    Engine::CameraComponent& cameraComponent = camera.AddComponent<Engine::CameraComponent>();
    cameraComponent.SetClearColor(kClearColor);
    cameraComponent.SetBloomEnabled(variant.m_isBloomAndDitherEnabled);
    cameraComponent.SetBloomThreshold(kBloomThreshold);
    cameraComponent.SetBloomIntensity(kBloomIntensity);
    cameraComponent.SetDitherEnabled(variant.m_isBloomAndDitherEnabled);
    if (variant.m_isAmbientOcclusionEnabled) {
        cameraComponent.SetAmbientOcclusionEnabled(true);
    }
    if (variant.m_toneMappingMode) {
        cameraComponent.SetToneMappingMode(*variant.m_toneMappingMode);
    }
    if (variant.m_antiAliasingMode) {
        cameraComponent.SetAntiAliasingMode(*variant.m_antiAliasingMode);
    }
    Engine::SkyComponent& sky = camera.AddComponent<Engine::SkyComponent>();
    sky.SetGroundColor(kSkyGroundColor);
    sky.SetEnvironmentLightingEnabled(variant.m_isEnvironmentLightingEnabled);
    if (variant.m_skySun) {
        sky.SetSunDirectionOverrideEnabled(true);
        sky.SetSunElevation(variant.m_skySun->m_sunElevation);
        sky.SetSunAzimuth(variant.m_skySun->m_sunAzimuth);
        if (variant.m_skySun->m_isMoonEnabled) {
            sky.SetMoonEnabled(true);
            sky.SetMoonElevation(variant.m_skySun->m_moonElevation);
            sky.SetMoonAzimuth(variant.m_skySun->m_moonAzimuth);
        }
    }
    if (variant.m_hazeDistanceScale) {
        sky.SetHazeDistanceScale(*variant.m_hazeDistanceScale);
    }

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSunDirection, Engine::Vector3::Up()));
    Engine::LightComponent& sunLight = sun.AddComponent<Engine::LightComponent>();
    if (variant.m_isSunShadowRayTraced) {
        sunLight.SetShadowTechnique(Engine::ShadowTechnique::RayTraced);
    }
    // 時刻の見本の段と雲の量（DemoScene の差分は OnLoad の終わりで入れていた。太陽と空だけを替えるので、ここで入れても同じ）
    ApplyRenderBaselineTimeOfDay(sun, camera, variant.m_timeOfDayStage);
    if (variant.m_cloudCoverage) {
        sky.SetCloudCoverage(*variant.m_cloudCoverage);
    }
    // 天気（雷雨の雷は OnUpdate が決まった時刻に 1 回落とす）
    ApplyRenderBaselineWeather(*this, variant.m_weather, view.m_position);
    if (variant.m_weather == RenderBaselineWeather::Thunderstorm) {
        m_isLightningPending = true;
        m_lightningTimer = kRenderBaselineLightningDelay;
        m_lightningCameraPosition = view.m_position;
    }

    // 視点の物（DemoScene で最初は止めていた見本は、その視点のときだけ置く）
    const RenderBaselineTerrainOptions terrainOptions{ .m_hasWildfire = variant.m_hasWildfire, .m_hasNearFire = variant.m_hasNearFire };
    switch (variant.m_view) {
    case RenderBaselineView::Main:
        CreateMainObjects(nullptr);
        break;
    case RenderBaselineView::Terrain:
        CreateMainObjects(&terrainOptions);
        break;
    case RenderBaselineView::Pbr:
        CreateRenderBaselinePbrView(*this, kit);
        break;
    case RenderBaselineView::Lights:
        CreateRenderBaselineLightsView(*this, kit);
        break;
    case RenderBaselineView::Dark:
        CreateRenderBaselineDarkView(*this, kit, camera);
        break;
    case RenderBaselineView::Misc:
        CreateRenderBaselineMiscView(*this, kit);
        break;
    }

    // 説明の文（キーの切り替えは無い。見せ方は起動の引数か回帰の組で選ぶ）
    Engine::GameObject& panel = CreateObject("TestSceneHelp");
    panel.AddComponent<TestSceneHelp>(std::wstring(L"RenderBaselineTestScene（描画の基準の場面）\n今の見せ方: ") + ToWideAscii(variant.m_name) +
        L"\n見せ方は起動の引数 --scene-variant=<名前> か回帰の組の variant で選ぶ\n使える名前: " + ToWideAscii(JoinVariantNames()));
}

void RenderBaselineTestScene::OnUpdate(float deltaTime) {
    // DemoScene の雷雨の段と同じく、残りの秒から毎フレームの秒を引き、0 以下になったフレームで落とす（2 回目からの雷は落とさない）
    if (!m_isLightningPending) {
        return;
    }
    m_lightningTimer -= deltaTime;
    if (m_lightningTimer > 0.0f) {
        return;
    }
    m_isLightningPending = false;
    GetWeather().TriggerLightning(GetRenderBaselineLightningGroundPoint(m_lightningCameraPosition));
}

void RenderBaselineTestScene::CreateMainObjects(const RenderBaselineTerrainOptions* terrain) {
    CreateSpinningCubes();
    CreateMarkers();
    CreateLatticeCube();
    CreateGlassPair();
    CreateBalls();
    CreatePmxDoll();
    if (terrain != nullptr) {
        CreateRenderBaselineTerrainView(*this, *m_context.m_kit, *terrain);
    }
    CreateParticles();
    CreateRenderBaselineShadowGround(*this, *m_context.m_kit);
    CreateShapeSamples();
    CreatePunctualLights();
}

void RenderBaselineTestScene::CreateSpinningCubes() {
    const PhotoKit& kit = *m_context.m_kit;
    // 親: Checker のテクスチャ（回るので、テクスチャの向きとミップが見える）。DemoScene の Collider（Trigger）は付けない
    auto parentMaterial = std::make_shared<Engine::Material>(kit.m_litShader, kParentCubeColor);
    parentMaterial->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kCheckerTexturePath));
    Engine::GameObject& parent =
        CreateShape(*this, "ParentCube", kit.m_meshes.m_cube, std::move(parentMaterial), Engine::Vector3::Zero(), Engine::Vector3(1.0f, 1.0f, 1.0f));
    parent.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kParentCubeSpinDegrees));

    // 子: 親の周りを回りながら、自分も横の軸で回る
    Engine::GameObject& child = CreateObject("ChildCube");
    Engine::Transform& transform = child.GetTransform();
    transform.SetParent(&parent.GetTransform(), false);
    transform.SetLocalPosition(kChildCubePosition);
    transform.SetLocalScale(Engine::Vector3(kChildCubeSize, kChildCubeSize, kChildCubeSize));
    Engine::MeshRenderer& renderer = child.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(kit.m_meshes.m_cube);
    renderer.SetMaterial(std::make_shared<Engine::Material>(kit.m_litShader, kChildCubeColor));
    child.AddComponent<Spinner>(Engine::Vector3::Right(), Engine::Math::ToRadians(kChildCubeSpinDegrees));
}

void RenderBaselineTestScene::CreateMarkers() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 左: .mtl の色のまま止め、前（鼻。モデルの +Z）をカメラの位置へ向ける（同じ高さの点を向くので傾かない。DemoScene の HopSequence は付けない）
    Engine::GameObject& marker = CreateModelObject("Marker", kMarkerPosition, assets.LoadModel(kMarkerModelPath, m_context.m_kit->m_litShader));
    marker.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, kMarkerPosition.y, kCameraPosition.z));
    // 右: 鼻の色を替えて光らせ（ブルームの暈）、回して横と後ろの面も見せる
    Engine::Model spinningModel = assets.LoadModel(kMarkerModelPath, m_context.m_kit->m_litShader);
    if (Engine::Material* nose = spinningModel.FindMaterial("Nose")) {
        nose->SetBaseColor(kSpinningMarkerNoseColor);
        nose->SetEmissionStrength(kSpinningMarkerNoseEmission);
    }
    Engine::GameObject& spinning = CreateModelObject("SpinningMarker", kSpinningMarkerPosition, std::move(spinningModel));
    spinning.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kSpinningMarkerSpinDegrees));
}

void RenderBaselineTestScene::CreateLatticeCube() {
    const PhotoKit& kit = *m_context.m_kit;
    // 穴（アルファ 0）の画素を捨て、裏の面も描く。回して、穴の向こうの奥の面の内側を見せる
    auto material = std::make_shared<Engine::Material>(kit.m_litShader, kLatticeCubeColor);
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kLatticeTexturePath));
    material->SetAlphaMode(Engine::AlphaMode::Cutout);
    material->SetDoubleSided(true);
    Engine::GameObject& lattice =
        CreateShape(*this, "LatticeCube", kit.m_meshes.m_cube, std::move(material), kLatticeCubePosition, Engine::Vector3(1.0f, 1.0f, 1.0f));
    lattice.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kLatticeCubeSpinDegrees));
}

void RenderBaselineTestScene::CreateGlassPair() {
    // 空の親を回し、2 つの透ける箱のカメラから見た前後を入れ替える（透明の物は遠い順に描く）
    Engine::GameObject& glassPair = CreateObject("GlassPair");
    glassPair.GetTransform().SetLocalPosition(kGlassPairPosition);
    glassPair.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kGlassPairSpinDegrees));
    CreateGlassBox(glassPair, "RedGlass", kGlassBoxOffset, kGlassRedColor);
    CreateGlassBox(glassPair, "BlueGlass", -kGlassBoxOffset, kGlassBlueColor);
}

void RenderBaselineTestScene::CreateGlassBox(Engine::GameObject& parent, std::string name, const Engine::Vector3& localPosition, const Engine::Vector4& color) {
    Engine::GameObject& box = CreateObject(std::move(name));
    Engine::Transform& transform = box.GetTransform();
    transform.SetParent(&parent.GetTransform(), false);
    transform.SetLocalPosition(localPosition);
    transform.SetLocalScale(Engine::Vector3(kGlassBoxSize, kGlassBoxSize, kGlassBoxSize));
    Engine::MeshRenderer& renderer = box.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_context.m_kit->m_meshes.m_cube);
    // A が 1 未満なので透明の列に積まれる
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_context.m_kit->m_litShader, color));
}

void RenderBaselineTestScene::CreateBalls() {
    const PhotoKit& kit = *m_context.m_kit;
    Engine::AssetManager& assets = GetServices().GetAssetManager();

    // 左: 比べるための Lit の球（溶ける見本 DissolveSample は付けない。溶ける絵は misc の見せ方）
    CreateRenderBaselineLitBall(*this, kit);

    // 真ん中: Toon の球（Add のスフィアで縁の光、輪郭線）
    const std::shared_ptr<Engine::Texture> toonRamp = assets.LoadTexture(kToonRampTexturePath);
    Engine::Model toonModel = assets.LoadModel(kToonBallModelPath, kit.m_toonShader);
    if (Engine::Material* body = toonModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallColor);
        body->SetToonTexture(toonRamp);
        body->SetSphereTexture(assets.LoadTexture(kSphereRimTexturePath));
        body->SetSphereMode(Engine::SphereMode::Add);
        body->SetOutlineEnabled(true);
        body->SetOutlineColor(kToonBallOutlineColor);
        body->SetOutlineSize(kToonBallOutlineSize);
    }
    CreateModelObject("ToonBall", kToonBallPosition, std::move(toonModel));

    // 右: Toon の球（Multiply のスフィアでやわらかい陰、輪郭線、段の付いた反射、リム）
    Engine::Model softModel = assets.LoadModel(kToonBallModelPath, kit.m_toonShader);
    if (Engine::Material* body = softModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallSoftColor);
        body->SetToonTexture(toonRamp);
        body->SetSphereTexture(assets.LoadTexture(kSphereSoftTexturePath));
        body->SetSphereMode(Engine::SphereMode::Multiply);
        body->SetOutlineEnabled(true);
        body->SetOutlineColor(kToonBallSoftOutlineColor);
        body->SetOutlineSize(kToonBallSoftOutlineSize);
        body->SetSpecularEnabled(true);
        body->SetSpecularColor(kToonBallSoftSpecularColor);
        body->SetSpecularPower(kToonBallSoftSpecularPower);
        body->SetSpecularSoftness(kToonBallSoftSpecularSoftness);
        body->SetRimEnabled(true);
        body->SetRimColor(kToonBallSoftRimColor);
        body->SetRimPower(kToonBallSoftRimPower);
        body->SetRimSoftness(kToonBallSoftRimSoftness);
    }
    CreateModelObject("ToonBallSoft", kToonBallSoftPosition, std::move(softModel));

    // PMX の球（.pmx の材質の値のまま）
    CreateModelObject("PmxBall", kPmxBallPosition, assets.LoadModel(kPmxBallModelPath, kit.m_toonShader));
}

void RenderBaselineTestScene::CreatePmxDoll() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    Engine::Model model = assets.LoadModel(kPmxDollModelPath, m_context.m_kit->m_toonShader);
    // 輪郭線を、同じ位置の頂点の法線を平均した向きで押し出す（箱の形の手足の角で、殻が割れないように）
    for (const std::shared_ptr<Engine::Material>& material : model.m_materials) {
        if (material != nullptr) {
            material->SetOutlineAveragedNormalsEnabled(true);
        }
    }
    std::shared_ptr<const Engine::ModelSkeleton> skeleton = model.m_mesh != nullptr ? model.m_mesh->FindSkeleton() : nullptr;
    std::shared_ptr<const Engine::ModelMorphs> morphs = model.m_mesh != nullptr ? model.m_mesh->FindMorphs() : nullptr;
    std::shared_ptr<const Engine::ModelPhysics> physics = model.m_mesh != nullptr ? model.m_mesh->FindPhysics() : nullptr;
    Engine::GameObject& doll = CreateModelObject("PmxDoll", kPmxDollPosition, std::move(model));
    // モデルの前（+Z）を、カメラの位置へ向ける（同じ高さの点を向くので傾かない）
    doll.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, kPmxDollPosition.y, kCameraPosition.z));
    Engine::Animator& animator = doll.AddComponent<Engine::Animator>();
    animator.SetSkeleton(std::move(skeleton));
    animator.SetMorphs(std::move(morphs));
    animator.SetPhysics(std::move(physics));
    // 脚は FK のポーズで動かすので、足ＩＫ は解かない（SetSkeleton が IK を全部 on に戻すので、その後に書く）
    for (const std::string_view ikName : { "左足ＩＫ", "右足ＩＫ" }) {
        if (const std::optional<std::uint32_t> ik = animator.TryGetBoneIndex(ikName)) {
            animator.SetIkEnabled(*ik, false);
        }
    }
    // コードの静かなポーズ（左腕を上げ、右ひざを曲げる）
    if (const std::optional<std::uint32_t> leftArm = animator.TryGetBoneIndex("左腕")) {
        animator.SetBoneRotation(*leftArm, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kPmxDollLeftArmRaiseDegrees)));
    }
    if (const std::optional<std::uint32_t> rightKnee = animator.TryGetBoneIndex("右ひざ")) {
        animator.SetBoneRotation(*rightKnee, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kPmxDollRightKneeBendDegrees)));
    }
    // ほかの骨は時間で揺らす（右腕を上下、頭を左右、左足を前後）
    std::vector<BoneSwing::Swing> swings = {
        { "右腕", Engine::Vector3::Forward(), Engine::Math::ToRadians(kPmxDollRightArmSwingDegrees) },
        { "頭", Engine::Vector3::Up(), Engine::Math::ToRadians(kPmxDollHeadSwingDegrees) },
        { "左足", Engine::Vector3::Right(), Engine::Math::ToRadians(kPmxDollLeftLegSwingDegrees) },
    };
    doll.AddComponent<BoneSwing>(std::move(swings), kPmxDollSwingPeriod);
    // モーション（キーのある骨とモーフは、モーションの値で置き換わる。DemoScene の MotionSwitcher は、操作で切り替える物なので付けない）
    animator.SetMotion(assets.LoadMotion(kPmxDollMotionPath));
    animator.SetMotionLooping(true);
    animator.PlayMotion();
}

void RenderBaselineTestScene::CreateShapeSamples() {
    const PhotoKit& kit = *m_context.m_kit;
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const std::shared_ptr<Engine::Texture> checker = assets.LoadTexture(kCheckerTexturePath);

    // 球: 市松で UV の向きが分かる（直径 1 の球を、半径 kSampleSphereRadius にする）
    auto sphereMaterial = std::make_shared<Engine::Material>(kit.m_litShader, kSampleSphereColor);
    sphereMaterial->SetBaseColorTexture(checker);
    const float sphereScale = kSampleSphereRadius * 2.0f;
    CreateShape(*this, "SampleSphere", kit.m_meshes.m_sphere, std::move(sphereMaterial), kSampleSpherePosition,
        Engine::Vector3(sphereScale, sphereScale, sphereScale));

    // 円柱: Toon と輪郭線（平均した法線で押し出すので、蓋の縁でも殻が割れない。直径 1・高さ 1 の円柱を、半径と高さに合わせる）
    auto cylinderMaterial = std::make_shared<Engine::Material>(kit.m_toonShader, kSampleCylinderColor);
    cylinderMaterial->SetToonTexture(assets.LoadTexture(kToonRampTexturePath));
    cylinderMaterial->SetOutlineEnabled(true);
    cylinderMaterial->SetOutlineColor(kSampleCylinderOutlineColor);
    cylinderMaterial->SetOutlineSize(kSampleCylinderOutlineSize);
    cylinderMaterial->SetOutlineAveragedNormalsEnabled(true);
    const float cylinderDiameter = kSampleCylinderRadius * 2.0f;
    CreateShape(*this, "SampleCylinder", kit.m_meshes.m_cylinder, std::move(cylinderMaterial), kSampleCylinderPosition,
        Engine::Vector3(cylinderDiameter, kSampleCylinderHeight, cylinderDiameter));

    // トーラス: ゆっくり回し、u の継ぎ目と市松の流れを見せる
    auto torusMaterial = std::make_shared<Engine::Material>(kit.m_litShader, kSampleTorusColor);
    torusMaterial->SetBaseColorTexture(checker);
    Engine::GameObject& torus = CreateShape(*this, "SampleTorus", kit.m_meshes.m_torus, std::move(torusMaterial), kSampleTorusPosition,
        Engine::Vector3(kSampleTorusScale, kSampleTorusScale, kSampleTorusScale));
    torus.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kSampleTorusSpinDegrees));
}

void RenderBaselineTestScene::CreateParticles() {
    // 火花: 上へ細く噴き、重力で落ちながら小さく暗くなる（加算）
    Engine::GameObject& sparks = CreateObject("Sparks");
    sparks.GetTransform().SetLocalPosition(kSparksPosition);
    Engine::ParticleEmitter& sparksEmitter = sparks.AddComponent<Engine::ParticleEmitter>();
    sparksEmitter.SetEmissionRate(60.0f);
    sparksEmitter.SetLifetime(0.6f, 1.0f);
    sparksEmitter.SetSpeed(2.0f, 3.0f);
    sparksEmitter.SetConeAngle(Engine::Math::ToRadians(20.0f));
    sparksEmitter.SetSpawnRadius(0.02f);
    sparksEmitter.SetAcceleration(Engine::Vector3(0.0f, -9.8f, 0.0f));
    sparksEmitter.SetDamping(0.5f);
    sparksEmitter.SetStartSize(0.08f);
    sparksEmitter.SetEndSize(0.02f);
    sparksEmitter.SetStartColor(kSparksStartColor);
    sparksEmitter.SetEndColor(kSparksEndColor);
    sparksEmitter.SetMaxParticles(200);

    // 煙: ゆっくり昇りながら大きくなり、薄れて消える（アルファ）
    Engine::GameObject& smoke = CreateObject("Smoke");
    smoke.GetTransform().SetLocalPosition(kSmokePosition);
    Engine::ParticleEmitter& smokeEmitter = smoke.AddComponent<Engine::ParticleEmitter>();
    smokeEmitter.SetEmissionRate(8.0f);
    smokeEmitter.SetLifetime(2.5f, 3.5f);
    smokeEmitter.SetSpeed(0.3f, 0.5f);
    smokeEmitter.SetConeAngle(Engine::Math::ToRadians(15.0f));
    smokeEmitter.SetSpawnRadius(0.1f);
    smokeEmitter.SetAcceleration(Engine::Vector3(0.0f, 0.1f, 0.0f));
    smokeEmitter.SetStartSize(0.25f);
    smokeEmitter.SetEndSize(0.8f);
    smokeEmitter.SetStartColor(kSmokeStartColor);
    smokeEmitter.SetEndColor(kSmokeEndColor);
    smokeEmitter.SetBlendMode(Engine::ParticleBlendMode::AlphaBlend);
    smokeEmitter.SetMaxParticles(64);
}

void RenderBaselineTestScene::CreatePunctualLights() {
    // 点の光（止めたまま）
    Engine::GameObject& pointObject = CreateObject("PointLight");
    pointObject.GetTransform().SetLocalPosition(kPointLightPosition);
    Engine::LightComponent& point = pointObject.AddComponent<Engine::LightComponent>();
    point.SetType(Engine::LightType::Point);
    point.SetColor(kPointLightColor);
    point.SetIntensity(kPointLightIntensity);
    point.SetRange(kPointLightRange);

    // スポット: 前（+Z）の向きの円錐を、照らす先へ向ける（ほぼ真下なので、上の向きの手がかりは +Z）
    Engine::GameObject& spotObject = CreateObject("SpotLight");
    spotObject.GetTransform().SetLocalPosition(kSpotLightPosition);
    spotObject.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kSpotLightTarget - kSpotLightPosition, Engine::Vector3(0.0f, 0.0f, 1.0f)));
    Engine::LightComponent& spot = spotObject.AddComponent<Engine::LightComponent>();
    spot.SetType(Engine::LightType::Spot);
    spot.SetColor(kSpotLightColor);
    spot.SetIntensity(kSpotLightIntensity);
    spot.SetRange(kSpotLightRange);
    spot.SetSpotAngle(Engine::Math::ToRadians(kSpotLightAngleDegrees));
    spot.SetSpotInnerAngle(Engine::Math::ToRadians(kSpotLightInnerAngleDegrees));
}

Engine::GameObject& RenderBaselineTestScene::CreateModelObject(std::string name, const Engine::Vector3& position, Engine::Model model) {
    Engine::GameObject& object = CreateObject(std::move(name));
    object.GetTransform().SetLocalPosition(position);
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(model.m_mesh));
    renderer.SetMaterials(std::move(model.m_materials));
    return object;
}
