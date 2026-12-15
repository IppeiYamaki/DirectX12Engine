#include "Game/Scenes/Tests/RenderBaselineViews.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Graphics/Font.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/ShaderDesc.h"
#include "Engine/Graphics/Texture.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/Components/Wetness.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Scene/UiNineSlice.h"
#include "Engine/Scene/UiTextLayout.h"
#include "Engine/Scene/WeatherSystem.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Game/Components/ComputeSelfCheck.h"
#include "Game/Components/DissolveSample.h"
#include "Game/Components/HeatGridSample.h"
#include "Game/Components/ManyLightsSample.h"
#include "Game/Components/Spinner.h"
#include "Game/Photo/PhotoKit.h"

namespace {
    // 値は DemoScene の同じ見本と同じ（DemoScene.cpp の定数。DemoScene を消した後は、ここが基準の絵の値の正になる）。
    // 球は DemoScene の DemoMeshes の球（半径 0.25）に掛けていた倍率を、PhotoKit の直径 1 の球に合わせて半分にする（kDemoSphereToPhotoScale）。

    /// @brief DemoMeshes の球（半径 0.25）の倍率を、PhotoKit の球（直径 1）の倍率に直す係数。
    constexpr float kDemoSphereToPhotoScale = 0.5f;

    /// @brief pbr の視点のカメラ（球の列の正面。左の出っ張りの板から右の発光の球までが入る高さと遠さ）。
    constexpr RenderBaselineCamera kPbrCamera{ Engine::Vector3(0.0f, 1.25f, -3.4f), Engine::Vector3(0.0f, 1.25f, 0.5f) };

    /// @brief Lit の球の位置と反射（main の手前の左。misc の溶ける見本も同じ所）。
    constexpr Engine::Vector3 kLitBallPosition(-0.9f, -2.2f, -1.0f);
    constexpr Engine::Vector3 kLitBallSpecularColor(0.3f, 0.3f, 0.3f);
    constexpr float kLitBallSpecularPower = 40.0f;
    constexpr float kLitBallSpecularSoftness = 1.0f;

    /// @brief 影の地面の位置・大きさ・色。
    constexpr Engine::Vector3 kShadowGroundPosition(1.25f, kRenderBaselineGroundY, 0.5f);
    constexpr Engine::Vector3 kShadowGroundScale(6.5f, 1.0f, 5.0f);
    constexpr Engine::Vector4 kShadowGroundColor(0.45f, 0.47f, 0.5f, 1.0f);

    /// @brief PBR の球の列（上の段が金属、下の段が金属でない物。左から粗さが大きくなる）。
    constexpr std::array<float, 5> kPbrSampleRoughnesses = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
    constexpr float kPbrSampleSphereScale = 0.8f; ///< DemoMeshes の球に掛けていた倍率（半径 0.2）
    constexpr float kPbrSampleSpacing = 0.5f;
    constexpr Engine::Vector3 kPbrSampleLowerRowCenter(0.0f, 1.5f, 0.5f);
    constexpr float kPbrSampleRowHeight = 0.45f;
    constexpr Engine::Vector4 kPbrSampleMetalColor(1.0f, 0.86f, 0.57f, 1.0f);
    constexpr Engine::Vector4 kPbrSampleDielectricColor(0.25f, 0.45f, 0.85f, 1.0f);
    /// @brief 濡れの列（金属でない段の下。左から濡れ 0〜1）と、両の端の外の Lit と Toon の球（濡れ 1）。DemoScene のシャワー（回る球と濡らす箱と流れ）は、
    ///        2 回撮った絵が違った（固定の時刻で決まらない）ので置かない。
    constexpr std::array<float, 5> kWetSampleWetnesses = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
    constexpr float kWetSampleRoughness = 0.75f;
    constexpr Engine::Vector4 kWetSampleLitColor(0.75f, 0.45f, 0.3f, 1.0f);
    constexpr Engine::Vector4 kWetSampleToonColor(0.9f, 0.6f, 0.65f, 1.0f);
    /// @brief 材質の違う濡れの見本（濡れの列の下。左から布、木、石、金属、肌。濡れ 1 で乾かない）。
    struct WetMaterialSample final {
        const char* m_name;
        Engine::Vector4 m_color;
        float m_roughness;
        float m_metallic;
        Engine::MaterialWetnessResponse m_response;
    };
    constexpr std::array<WetMaterialSample, 5> kWetMaterialSamples = { {
        { "WetCloth", Engine::Vector4(0.7f, 0.25f, 0.25f, 1.0f), 0.9f, 0.0f, { 1.0f, 0.45f, 0.0f, 1.0f } },
        { "WetWood", Engine::Vector4(0.6f, 0.42f, 0.25f, 1.0f), 0.7f, 0.0f, { 0.75f, 0.3f, 0.2f, 1.0f } },
        { "WetStone", Engine::Vector4(0.55f, 0.55f, 0.52f, 1.0f), 0.8f, 0.0f, { 0.5f, 0.2f, 0.8f, 1.0f } },
        { "WetMetal", Engine::Vector4(0.8f, 0.8f, 0.82f, 1.0f), 0.5f, 1.0f, { 0.0f, 0.08f, 0.0f, 1.0f } },
        { "WetSkin", Engine::Vector4(0.9f, 0.72f, 0.62f, 1.0f), 0.6f, 0.0f, { 0.2f, 0.2f, 0.0f, 1.0f } },
    } };
    /// @brief 出っ張りの板（法線マップ、金属と粗さ、遮蔽のデータの絵）。
    constexpr Engine::Vector3 kPbrBoardPosition(-3.0f, 1.3f, 0.5f);
    constexpr float kPbrBoardSize = 1.1f;
    constexpr float kPbrBoardTiltDegrees = -63.4f;
    constexpr Engine::Vector4 kPbrBoardColor(0.8f, 0.8f, 0.82f, 1.0f);
    constexpr std::string_view kPbrBumpNormalTexturePath = "Textures/PbrBumpNormal.png";
    constexpr std::string_view kPbrBumpMetallicRoughnessTexturePath = "Textures/PbrBumpMetallicRoughness.png";
    constexpr std::string_view kPbrBumpOcclusionTexturePath = "Textures/PbrBumpOcclusion.png";
    /// @brief 発光の縞の球。
    constexpr Engine::Vector3 kPbrEmissivePosition(3.0f, 1.5f, 0.5f);
    constexpr float kPbrEmissiveScale = 1.4f; ///< DemoMeshes の球に掛けていた倍率（半径 0.35）
    constexpr Engine::Vector4 kPbrEmissiveBaseColor(0.1f, 0.1f, 0.12f, 1.0f);
    constexpr Engine::Vector3 kPbrEmissiveColor(1.0f, 0.55f, 0.2f);
    constexpr float kPbrEmissiveStrength = 3.0f;
    constexpr float kPbrEmissiveRoughness = 0.4f;
    constexpr std::string_view kPbrEmissiveTexturePath = "Textures/PbrEmissiveStripes.png";
    /// @brief glTF の PBR の箱（材質の値は .glb から入る。回す）。
    constexpr std::string_view kGltfPbrModelPath = "Models/GltfPbr/GltfPbr.glb";
    constexpr Engine::Vector3 kGltfPbrPosition(-3.0f, 0.3f, 0.5f);
    constexpr float kGltfPbrScale = 0.4f;
    constexpr float kGltfPbrSpinDegrees = 20.0f;

    /// @brief たくさんの光を置く箱（影の地面の 8 cm 上から、main の回る親の立方体の少し上まで）と数。
    constexpr Engine::Vector3 kManyLightsAreaMin(-2.4f, -2.67f, -2.3f);
    constexpr Engine::Vector3 kManyLightsAreaMax(4.9f, 0.6f, 3.3f);
    constexpr std::uint32_t kManyLightsCount = 1024;

    /// @brief 暗い部屋（カメラを囲む部屋の内側の範囲、壁の厚さと色）、床の上の箱、懐中電灯、夜の青みの強さ。
    constexpr Engine::Vector3 kDarkRoomMin(-2.0f, 0.0f, -6.5f);
    constexpr Engine::Vector3 kDarkRoomMax(2.0f, 3.5f, -2.0f);
    constexpr float kDarkRoomWallThickness = 0.1f;
    constexpr Engine::Vector4 kDarkRoomWallColor(0.6f, 0.6f, 0.6f, 1.0f);
    constexpr Engine::Vector3 kDarkRoomBoxPosition(0.5f, 0.4f, -3.0f);
    constexpr float kDarkRoomBoxSize = 0.8f;
    constexpr Engine::Vector4 kDarkRoomBoxColor(0.9f, 0.5f, 0.2f, 1.0f);
    constexpr Engine::Vector3 kFlashlightPosition(0.25f, 2.3f, -5.0f);
    constexpr Engine::Vector3 kFlashlightTarget(0.5f, 0.4f, -3.0f);
    constexpr Engine::Vector3 kFlashlightColor(1.0f, 0.9f, 0.75f);
    constexpr float kFlashlightIntensity = 1.5f;
    constexpr float kFlashlightRange = 8.0f;
    constexpr float kFlashlightAngleDegrees = 30.0f;
    constexpr float kFlashlightInnerAngleDegrees = 18.0f;
    constexpr float kDarkRoomNightTintStrength = 0.8f;

    /// @brief 溶けるシェーダー（Game のシェーダーの見本。Lit の頂点シェーダーと、Assets/Shaders の溶ける PS）。
    constexpr std::string_view kDissolveVertexShaderPath = "EngineAssets/Shaders/LitVS.hlsl";
    constexpr std::string_view kDissolveSkinnedVertexShaderPath = "EngineAssets/Shaders/LitSkinnedVS.hlsl";
    constexpr std::string_view kDissolvePixelShaderPath = "DissolvePS.hlsl";
    constexpr std::string_view kDissolveRayTracedShadowPixelShaderPath = "DissolveRtShadowPS.hlsl";

    /// @brief glTF の箱と親子の 2 つの物（材質の値は .glb と .gltf から入る）。
    constexpr std::string_view kGltfCrateModelPath = "Models/GltfCrate/GltfCrate.glb";
    constexpr std::string_view kGltfPairModelPath = "Models/GltfPair/GltfPair.gltf";
    constexpr float kGltfSampleScale = 0.7f;
    constexpr Engine::Vector3 kGltfCratePosition(2.05f, 0.0f, 2.2f);
    constexpr float kGltfCrateSpinDegrees = 30.0f;
    constexpr Engine::Vector3 kGltfPairPosition(3.25f, -0.25f, 2.2f);

    /// @brief UI の 9 スライスと入れ子（値は基準の解像度の画素で、y は上向き）。枠の絵と、その 9 スライスの枠の幅。
    constexpr std::string_view kUiFrameTexturePath = "Textures/Ui/PanelFrame.png";
    constexpr float kUiFrameBorder = 16.0f;
    /// @brief パネル（右の真ん中から）と題名。
    constexpr Engine::Vector2 kUiSamplePanelPosition(-24.0f, -40.0f);
    constexpr Engine::Vector2 kUiSamplePanelSize(360.0f, 280.0f);
    constexpr Engine::Vector4 kUiSamplePanelColor(0.55f, 0.7f, 0.95f, 0.95f);
    constexpr float kUiSampleTitleTop = -12.0f;
    constexpr float kUiSampleTitleInset = 32.0f;
    constexpr float kUiSampleTitleHeight = 32.0f;
    constexpr float kUiSampleTitleFontSize = 22.0f;
    /// @brief 入れ子の四角（DemoScene では回って薄くなる。ここでは止めたまま）。
    constexpr Engine::Vector2 kUiInnerAnchor(0.5f, 153.0f / 280.0f);
    constexpr Engine::Vector2 kUiInnerSize(140.0f, 60.0f);
    constexpr Engine::Vector4 kUiInnerColor(0.5f, 0.95f, 0.65f, 1.0f);
    constexpr float kUiInnerBorderScale = 0.75f;
    constexpr float kUiInnerFontSize = 20.0f;
    /// @brief ボタンの形（DemoScene では押すと入れ子の四角を出し入れする。ここでは絵と字だけ）。
    constexpr Engine::Vector2 kUiSampleButtonPosition(0.0f, 18.0f);
    constexpr Engine::Vector2 kUiSampleButtonSize(220.0f, 52.0f);
    constexpr Engine::Vector4 kUiSampleButtonColor(1.0f, 0.68f, 0.3f, 1.0f);
    constexpr float kUiSampleButtonBorderScale = 0.75f;
    constexpr float kUiSampleButtonFontSize = 20.0f;

    /// @brief 計算の熱の板（色は PS が格子の値から決める）。
    constexpr Engine::Vector3 kHeatPlatePosition(2.2f, -0.9f, 0.0f);
    constexpr float kHeatPlateSize = 1.3f;
    constexpr float kHeatPlateTiltDegrees = -63.4f;
    constexpr std::string_view kHeatGridVertexShaderPath = "EngineAssets/Shaders/LitVS.hlsl";
    constexpr std::string_view kHeatGridPixelShaderPath = "HeatGridPS.hlsl";

    /// @brief 時刻の見本の 1 段（DemoScene の kTimeOfDayStages と同じ値。角は度で、方位は 0 が +Z、90 が +X）。昼の段は平行光源 = 太陽、夜の段は平行光源 = 月にして、
    ///        空には地平線の下の太陽の向きを渡す。
    struct TimeOfDayStage {
        float m_lightElevation;       ///< 平行光源の元（昼は太陽、夜は月）の高さの角
        float m_lightAzimuth;         ///< 同じ方位の角
        Engine::Vector3 m_lightColor; ///< 平行光源の色
        float m_lightIntensity;       ///< 平行光源の強さ
        float m_ambientScale;         ///< 環境光の色に掛ける倍率（既定の色に対して）
        bool m_isNight;               ///< 夜の段（平行光源を月にし、月を出す）
        float m_sunElevation;         ///< 夜の段の空の太陽の高さの角
        float m_sunAzimuth;           ///< 夜の段の空の太陽の方位の角
    };
    /// @brief 段 1〜4（朝・昼・夕方・夜）。段 0 は既定で、表に持たない。
    constexpr std::array<TimeOfDayStage, 4> kTimeOfDayStages = { {
        { 20.0f, 60.0f, Engine::Vector3(1.0f, 0.8f, 0.62f), 0.9f, 0.7f, false, 0.0f, 0.0f },    // 朝
        { 60.0f, 200.0f, Engine::Vector3(1.0f, 0.97f, 0.92f), 1.0f, 1.0f, false, 0.0f, 0.0f },  // 昼
        { 3.0f, 315.0f, Engine::Vector3(1.0f, 0.52f, 0.26f), 0.7f, 0.5f, false, 0.0f, 0.0f },   // 夕方
        { 35.0f, 20.0f, Engine::Vector3(0.6f, 0.7f, 1.0f), 0.2f, 0.25f, true, -25.0f, 150.0f }, // 夜（平行光源 = 月）
    } };

    /// @brief 天気の値（DemoScene の撮影の差分と天気の見本と同じ）: 風の向き、雨と雪の風の強さ（m/秒）、高さの霧（濃さ、基準の高さ、上への落ち方）、
    ///        雨雲の下の円（カメラからのずれ、半径、縁の幅）。
    constexpr Engine::Vector3 kWeatherWindDirection(1.0f, 0.0f, 0.3f);
    constexpr float kRainWind = 2.0f;
    constexpr float kSnowWind = 1.0f;
    constexpr float kHeightFogDensity = 0.03f;
    constexpr float kHeightFogBaseHeight = -2.0f;
    constexpr float kHeightFogFalloff = 0.15f;
    constexpr Engine::Vector3 kRainAreaOffset(6.0f, 0.0f, 8.0f);
    constexpr float kRainAreaRadius = 7.0f;
    constexpr float kRainAreaEdge = 2.0f;
    /// @brief 雷: DemoScene の雷の乱数の最初の状態と、距離の幅（m）、地面の高さ、向き（ラジアン。shot12_lightning.patch がカメラの前方の少し左に決めた値）。
    constexpr std::uint32_t kLightningRandomSeed = 12345u;
    constexpr float kLightningMinDistance = 60.0f;
    constexpr float kLightningMaxDistance = 120.0f;
    constexpr float kLightningGroundHeight = 0.0f;
    constexpr float kLightningAngle = 1.75f;

    /// @brief 高さの角と方位の角（度）から、その天体へ向かう単位ベクトルを作る（方位 0 が +Z、90 が +X）。
    [[nodiscard]] Engine::Vector3 DirectionFromAngles(float elevationDegrees, float azimuthDegrees) {
        const float elevation = Engine::Math::ToRadians(elevationDegrees);
        const float azimuth = Engine::Math::ToRadians(azimuthDegrees);
        return Engine::Vector3(std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth));
    }

    /// @brief 読んだモデルを 1 つの物として置く。
    Engine::GameObject& CreateModelObject(Engine::Scene& scene, std::string name, const Engine::Vector3& position, Engine::Model model) {
        Engine::GameObject& object = scene.CreateObject(std::move(name));
        object.GetTransform().SetLocalPosition(position);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(std::move(model.m_mesh));
        renderer.SetMaterials(std::move(model.m_materials));
        return object;
    }

    /// @brief 形の物を 1 つ置く（parent があれば、その子にする。位置は親から見た位置）。
    Engine::GameObject& CreateMeshObject(Engine::Scene& scene, std::string name, Engine::GameObject* parent, std::shared_ptr<Engine::Mesh> mesh,
        std::shared_ptr<Engine::Material> material, const Engine::Vector3& position, const Engine::Vector3& scale) {
        Engine::GameObject& object = scene.CreateObject(std::move(name));
        Engine::Transform& transform = object.GetTransform();
        if (parent != nullptr) {
            transform.SetParent(&parent->GetTransform(), false);
        }
        transform.SetLocalPosition(position);
        transform.SetLocalScale(scale);
        Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(std::move(mesh));
        renderer.SetMaterial(std::move(material));
        return object;
    }

    /// @brief 濡れを持つ球を置く（乾かない、雨に当たらない）。
    void CreateWetSphere(Engine::Scene& scene, const PhotoKit& kit, std::string name, const Engine::Vector3& position, std::shared_ptr<Engine::Material> material,
        float wetness) {
        const float scale = kPbrSampleSphereScale * kDemoSphereToPhotoScale;
        Engine::GameObject& sphere =
            CreateMeshObject(scene, std::move(name), nullptr, kit.m_meshes.m_sphere, std::move(material), position, Engine::Vector3(scale, scale, scale));
        Engine::Wetness& wet = sphere.AddComponent<Engine::Wetness>();
        wet.SetWetness(wetness);
        wet.SetDryingEnabled(false);
        wet.SetRainExposure(0.0f);
    }

    /// @brief 列の column 番目の x（真ん中が 0）。
    [[nodiscard]] float ColumnX(std::size_t column, std::size_t count) {
        return (static_cast<float>(column) - static_cast<float>(count - 1) * 0.5f) * kPbrSampleSpacing;
    }

    /// @brief UI の字を、親の四角いっぱいに真ん中の揃えで置く。
    void CreateCenteredUiText(Engine::Scene& scene, const PhotoKit& kit, Engine::GameObject& parent, std::string name, float fontSize, const wchar_t* text) {
        Engine::GameObject& object = scene.CreateObject(std::move(name));
        object.GetTransform().SetParent(&parent.GetTransform(), false);
        Engine::UiText& uiText = object.AddComponent<Engine::UiText>();
        uiText.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(1.0f, 1.0f));
        uiText.SetSizeDelta(Engine::Vector2(0.0f, 0.0f));
        uiText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
        uiText.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
        uiText.SetWrapEnabled(false);
        uiText.SetFont(kit.m_uiFont);
        uiText.SetFontSize(fontSize);
        uiText.SetText(text);
    }

    /// @brief 溶ける見本の球（main の Lit の球に、溶ける見本を最初から on で付ける。DemoScene の shot12_dissolve.patch の絵）。
    void CreateDissolveSample(Engine::Scene& scene, const PhotoKit& kit) {
        Engine::GameObject& ball = CreateRenderBaselineLitBall(scene, kit);
        Engine::ShaderDesc desc;
        desc.m_vertexShader = kDissolveVertexShaderPath;
        desc.m_pixelShader = kDissolvePixelShaderPath;
        desc.m_skinnedVertexShader = kDissolveSkinnedVertexShaderPath;
        desc.m_rayTracedShadowPixelShader = kDissolveRayTracedShadowPixelShaderPath;
        // 読めなければ（Error は LoadShader が出す）、Lit の球のまま
        if (std::shared_ptr<Engine::Shader> shader = scene.GetServices().GetAssetManager().LoadShader(desc)) {
            ball.AddComponent<DissolveSample>(std::move(shader), true);
        }
    }

    /// @brief glTF の箱（回す）と親子の 2 つの物。
    void CreateGltfSamples(Engine::Scene& scene, const PhotoKit& kit) {
        Engine::AssetManager& assets = scene.GetServices().GetAssetManager();
        const Engine::Vector3 scale(kGltfSampleScale, kGltfSampleScale, kGltfSampleScale);
        Engine::GameObject& crate = CreateModelObject(scene, "GltfCrate", kGltfCratePosition, assets.LoadModel(kGltfCrateModelPath, kit.m_litShader));
        crate.GetTransform().SetLocalScale(scale);
        crate.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kGltfCrateSpinDegrees));
        Engine::GameObject& pair = CreateModelObject(scene, "GltfPair", kGltfPairPosition, assets.LoadModel(kGltfPairModelPath, kit.m_litShader));
        pair.GetTransform().SetLocalScale(scale);
    }

    /// @brief UI の 9 スライスと入れ子（パネル、題名、入れ子の四角と字、ボタンの形と字。動きと押す口は無い）。
    void CreateUiSamples(Engine::Scene& scene, const PhotoKit& kit) {
        const std::shared_ptr<Engine::Texture> frameTexture = scene.GetServices().GetAssetManager().LoadTexture(kUiFrameTexturePath);
        Engine::UiNineSlice slice;
        slice.m_left = kUiFrameBorder;
        slice.m_top = kUiFrameBorder;
        slice.m_right = kUiFrameBorder;
        slice.m_bottom = kUiFrameBorder;

        // パネル: 右の真ん中に、枠の絵を 9 スライスで伸ばす
        Engine::GameObject& panel = scene.CreateObject("UiSamplePanel");
        Engine::UiImage& panelImage = panel.AddComponent<Engine::UiImage>();
        panelImage.SetTexture(frameTexture);
        panelImage.SetNineSlice(slice);
        panelImage.SetAnchors(Engine::Vector2(1.0f, 0.5f), Engine::Vector2(1.0f, 0.5f));
        panelImage.SetPivot(Engine::Vector2(1.0f, 0.5f));
        panelImage.SetAnchoredPosition(kUiSamplePanelPosition);
        panelImage.SetSizeDelta(kUiSamplePanelSize);
        panelImage.SetColor(kUiSamplePanelColor);

        // 題名: パネルの上の辺に沿って伸びる字
        Engine::GameObject& title = scene.CreateObject("UiSampleTitle");
        title.GetTransform().SetParent(&panel.GetTransform(), false);
        Engine::UiText& titleText = title.AddComponent<Engine::UiText>();
        titleText.SetAnchors(Engine::Vector2(0.0f, 1.0f), Engine::Vector2(1.0f, 1.0f));
        titleText.SetPivot(Engine::Vector2(0.5f, 1.0f));
        titleText.SetAnchoredPosition(Engine::Vector2(0.0f, kUiSampleTitleTop));
        titleText.SetSizeDelta(Engine::Vector2(-kUiSampleTitleInset, kUiSampleTitleHeight));
        titleText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
        titleText.SetWrapEnabled(false);
        titleText.SetFont(kit.m_uiFont);
        titleText.SetFontSize(kUiSampleTitleFontSize);
        titleText.SetText(L"9 スライスと入れ子");

        // 入れ子の四角と字（止めたまま）
        slice.m_borderScale = kUiInnerBorderScale;
        Engine::GameObject& inner = scene.CreateObject("UiSampleInner");
        inner.GetTransform().SetParent(&panel.GetTransform(), false);
        Engine::UiImage& innerImage = inner.AddComponent<Engine::UiImage>();
        innerImage.SetTexture(frameTexture);
        innerImage.SetNineSlice(slice);
        innerImage.SetAnchors(kUiInnerAnchor, kUiInnerAnchor);
        innerImage.SetSizeDelta(kUiInnerSize);
        innerImage.SetColor(kUiInnerColor);
        CreateCenteredUiText(scene, kit, inner, "UiSampleInnerLabel", kUiInnerFontSize, L"入れ子の子");

        // ボタンの形と字（押す口は無い）
        slice.m_borderScale = kUiSampleButtonBorderScale;
        Engine::GameObject& button = scene.CreateObject("UiSampleButton");
        button.GetTransform().SetParent(&panel.GetTransform(), false);
        Engine::UiImage& buttonImage = button.AddComponent<Engine::UiImage>();
        buttonImage.SetTexture(frameTexture);
        buttonImage.SetNineSlice(slice);
        buttonImage.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
        buttonImage.SetPivot(Engine::Vector2(0.5f, 0.0f));
        buttonImage.SetAnchoredPosition(kUiSampleButtonPosition);
        buttonImage.SetSizeDelta(kUiSampleButtonSize);
        buttonImage.SetColor(kUiSampleButtonColor);
        CreateCenteredUiText(scene, kit, button, "UiSampleButtonLabel", kUiSampleButtonFontSize, L"ボタンの形");
    }

    /// @brief 計算の熱の板（HeatGridSample が毎フレーム格子を計算する）と、計算の自己確かめ（描かない）。
    void CreateComputeSamples(Engine::Scene& scene, const PhotoKit& kit) {
        scene.CreateObject("ComputeSelfCheck").AddComponent<ComputeSelfCheck>();
        Engine::ShaderDesc desc;
        desc.m_vertexShader = kHeatGridVertexShaderPath;
        desc.m_pixelShader = kHeatGridPixelShaderPath;
        // 読めなければ（Error は LoadShader が出す）、板を置かない
        std::shared_ptr<Engine::Shader> shader = scene.GetServices().GetAssetManager().LoadShader(desc);
        if (shader == nullptr) {
            return;
        }
        // 色は PS が格子の値から決める（基本色は使わない）。裏から見ても格子が見えるように両面にする
        auto material = std::make_shared<Engine::Material>(std::move(shader), Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
        material->SetDoubleSided(true);
        Engine::GameObject& plate = CreateMeshObject(scene, "HeatGridPlate", nullptr, kit.m_meshes.m_plane, material, kHeatPlatePosition,
            Engine::Vector3(kHeatPlateSize, 1.0f, kHeatPlateSize));
        plate.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kHeatPlateTiltDegrees)));
        plate.AddComponent<HeatGridSample>(std::move(material));
    }
} // namespace

RenderBaselineCamera GetRenderBaselineCamera(RenderBaselineView view) {
    // lights・dark・misc は、DemoScene の差分（shot12_lights・darkroom・dissolve・gltf・ui・compute.patch）と同じく main の視点で写す
    if (view == RenderBaselineView::Pbr) {
        return kPbrCamera;
    }
    return RenderBaselineCamera{ kRenderBaselineMainCameraPosition, Engine::Vector3::Zero() };
}

Engine::GameObject& CreateRenderBaselineLitBall(Engine::Scene& scene, const PhotoKit& kit) {
    // やわらかい反射（.mtl に無いので、コードで入れる）
    Engine::Model model = scene.GetServices().GetAssetManager().LoadModel(kRenderBaselineBallModelPath, kit.m_litShader);
    if (Engine::Material* body = model.FindMaterial("Body")) {
        body->SetBaseColor(kRenderBaselineBallColor);
        body->SetSpecularEnabled(true);
        body->SetSpecularColor(kLitBallSpecularColor);
        body->SetSpecularPower(kLitBallSpecularPower);
        body->SetSpecularSoftness(kLitBallSpecularSoftness);
    }
    return CreateModelObject(scene, "LitBall", kLitBallPosition, std::move(model));
}

void CreateRenderBaselineShadowGround(Engine::Scene& scene, const PhotoKit& kit) {
    // 片面なので下からは見えない
    Engine::GameObject& ground = CreateMeshObject(scene, "ShadowGround", nullptr, kit.m_meshes.m_plane,
        std::make_shared<Engine::Material>(kit.m_litShader, kShadowGroundColor), kShadowGroundPosition, kShadowGroundScale);
    ground.GetComponent<Engine::MeshRenderer>().SetShadowCastingEnabled(false);
}

void CreateRenderBaselinePbrView(Engine::Scene& scene, const PhotoKit& kit) {
    Engine::AssetManager& assets = scene.GetServices().GetAssetManager();
    const float sphereScale = kPbrSampleSphereScale * kDemoSphereToPhotoScale;
    const Engine::Vector3 sphereScales(sphereScale, sphereScale, sphereScale);

    // 粗さ × 金属の球の列（上の段が金属、下の段が金属でない物）。テクスチャは貼らず、Material の値だけで変える
    for (std::size_t row = 0; row < 2; ++row) {
        const bool isMetal = row == 1;
        for (std::size_t column = 0; column < kPbrSampleRoughnesses.size(); ++column) {
            auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, isMetal ? kPbrSampleMetalColor : kPbrSampleDielectricColor);
            material->SetMetallic(isMetal ? 1.0f : 0.0f);
            material->SetRoughness(kPbrSampleRoughnesses[column]);
            const Engine::Vector3 position =
                kPbrSampleLowerRowCenter + Engine::Vector3(ColumnX(column, kPbrSampleRoughnesses.size()), isMetal ? kPbrSampleRowHeight : 0.0f, 0.0f);
            CreateMeshObject(scene, std::format("PbrSphere{}{}", isMetal ? "Metal" : "Dielectric", column), nullptr, kit.m_meshes.m_sphere, std::move(material),
                position, sphereScales);
        }
    }

    // 濡れの列（左から濡れ 0〜1）と、その両の端の外の Lit と Toon の球（濡れ 1）
    const Engine::Vector3 wetRowCenter = kPbrSampleLowerRowCenter - Engine::Vector3(0.0f, kPbrSampleRowHeight, 0.0f);
    for (std::size_t column = 0; column < kWetSampleWetnesses.size(); ++column) {
        auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, kPbrSampleDielectricColor);
        material->SetRoughness(kWetSampleRoughness);
        CreateWetSphere(scene, kit, std::format("WetSphere{}", column), wetRowCenter + Engine::Vector3(ColumnX(column, kWetSampleWetnesses.size()), 0.0f, 0.0f),
            std::move(material), kWetSampleWetnesses[column]);
    }
    const float wetEdgeX = (static_cast<float>(kWetSampleWetnesses.size() - 1) * 0.5f + 1.0f) * kPbrSampleSpacing;
    CreateWetSphere(scene, kit, "WetLitSphere", wetRowCenter - Engine::Vector3(wetEdgeX, 0.0f, 0.0f),
        std::make_shared<Engine::Material>(kit.m_litShader, kWetSampleLitColor), 1.0f);
    CreateWetSphere(scene, kit, "WetToonSphere", wetRowCenter + Engine::Vector3(wetEdgeX, 0.0f, 0.0f),
        std::make_shared<Engine::Material>(kit.m_toonShader, kWetSampleToonColor), 1.0f);

    // 材質の違う濡れの見本（濡れの列の下）
    for (std::size_t column = 0; column < kWetMaterialSamples.size(); ++column) {
        const WetMaterialSample& sample = kWetMaterialSamples[column];
        auto material = std::make_shared<Engine::Material>(kit.m_pbrShader, sample.m_color);
        material->SetRoughness(sample.m_roughness);
        material->SetMetallic(sample.m_metallic);
        material->SetWetnessResponse(sample.m_response);
        CreateWetSphere(scene, kit, sample.m_name,
            wetRowCenter + Engine::Vector3(ColumnX(column, kWetMaterialSamples.size()), -kPbrSampleRowHeight, 0.0f), std::move(material), 1.0f);
    }

    // 出っ張りの板: 法線マップ、金属と粗さ（G が粗さ、B が金属）、遮蔽（R）のデータの絵を貼る
    auto boardMaterial = std::make_shared<Engine::Material>(kit.m_pbrShader, kPbrBoardColor);
    boardMaterial->SetNormalTexture(assets.LoadTexture(kPbrBumpNormalTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetMetallicRoughnessTexture(assets.LoadTexture(kPbrBumpMetallicRoughnessTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetOcclusionTexture(assets.LoadTexture(kPbrBumpOcclusionTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetMetallic(1.0f);
    boardMaterial->SetRoughness(1.0f);
    Engine::GameObject& board = CreateMeshObject(scene, "PbrBumpBoard", nullptr, kit.m_meshes.m_plane, std::move(boardMaterial), kPbrBoardPosition,
        Engine::Vector3(kPbrBoardSize, 1.0f, kPbrBoardSize));
    board.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kPbrBoardTiltDegrees)));

    // 発光の縞の球: 発光の色 × 縞のテクスチャ × 発光の強さを足す
    auto emissiveMaterial = std::make_shared<Engine::Material>(kit.m_pbrShader, kPbrEmissiveBaseColor);
    emissiveMaterial->SetRoughness(kPbrEmissiveRoughness);
    emissiveMaterial->SetEmissiveColor(kPbrEmissiveColor);
    emissiveMaterial->SetEmissiveTexture(assets.LoadTexture(kPbrEmissiveTexturePath));
    emissiveMaterial->SetEmissionStrength(kPbrEmissiveStrength);
    const float emissiveScale = kPbrEmissiveScale * kDemoSphereToPhotoScale;
    CreateMeshObject(scene, "PbrEmissiveSphere", nullptr, kit.m_meshes.m_sphere, std::move(emissiveMaterial), kPbrEmissivePosition,
        Engine::Vector3(emissiveScale, emissiveScale, emissiveScale));

    // glTF の PBR の箱（材質の値は .glb から入る。回して、面ごとの凹凸の向きを見せる）
    Engine::GameObject& gltfPbr = CreateModelObject(scene, "GltfPbr", kGltfPbrPosition, assets.LoadModel(kGltfPbrModelPath, kit.m_pbrShader));
    gltfPbr.GetTransform().SetLocalScale(Engine::Vector3(kGltfPbrScale, kGltfPbrScale, kGltfPbrScale));
    gltfPbr.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kGltfPbrSpinDegrees));
}

void CreateRenderBaselineLightsView(Engine::Scene& scene, const PhotoKit& kit) {
    // 光を受ける影の地面と、小さな色の点光源 1,024 個（位置と色は番号から決まり、時刻で小さな円を回る）
    CreateRenderBaselineShadowGround(scene, kit);
    scene.CreateObject("ManyLights").AddComponent<ManyLightsSample>(kManyLightsAreaMin, kManyLightsAreaMax, kManyLightsCount);
}

void CreateRenderBaselineDarkView(Engine::Scene& scene, const PhotoKit& kit, Engine::GameObject& camera) {
    // 6 枚の壁（床、天井、左右、前後）。立方体の外側の面が、部屋の内側を向く。窓が無いので、太陽の光は壁の影になる
    const Engine::Vector3 center = (kDarkRoomMin + kDarkRoomMax) * 0.5f;
    const Engine::Vector3 size = kDarkRoomMax - kDarkRoomMin;
    const float half = kDarkRoomWallThickness * 0.5f;
    const auto addBox = [&scene, &kit](std::string name, const Engine::Vector3& position, const Engine::Vector3& scale, const Engine::Vector4& color) {
        CreateMeshObject(scene, std::move(name), nullptr, kit.m_meshes.m_cube, std::make_shared<Engine::Material>(kit.m_litShader, color), position, scale);
    };
    addBox("DarkRoomFloor", Engine::Vector3(center.x, kDarkRoomMin.y - half, center.z), Engine::Vector3(size.x, kDarkRoomWallThickness, size.z), kDarkRoomWallColor);
    addBox("DarkRoomCeiling", Engine::Vector3(center.x, kDarkRoomMax.y + half, center.z), Engine::Vector3(size.x, kDarkRoomWallThickness, size.z), kDarkRoomWallColor);
    addBox("DarkRoomWallLeft", Engine::Vector3(kDarkRoomMin.x - half, center.y, center.z), Engine::Vector3(kDarkRoomWallThickness, size.y, size.z), kDarkRoomWallColor);
    addBox("DarkRoomWallRight", Engine::Vector3(kDarkRoomMax.x + half, center.y, center.z), Engine::Vector3(kDarkRoomWallThickness, size.y, size.z), kDarkRoomWallColor);
    addBox("DarkRoomWallBack", Engine::Vector3(center.x, center.y, kDarkRoomMin.z - half), Engine::Vector3(size.x, size.y, kDarkRoomWallThickness), kDarkRoomWallColor);
    addBox("DarkRoomWallFront", Engine::Vector3(center.x, center.y, kDarkRoomMax.z + half), Engine::Vector3(size.x, size.y, kDarkRoomWallThickness), kDarkRoomWallColor);
    addBox("DarkRoomBox", kDarkRoomBoxPosition, Engine::Vector3(kDarkRoomBoxSize, kDarkRoomBoxSize, kDarkRoomBoxSize), kDarkRoomBoxColor);

    // 懐中電灯（スポット。影は落とさない）を、床の上の箱へ向ける
    Engine::GameObject& flashlight = scene.CreateObject("Flashlight");
    flashlight.GetTransform().SetLocalPosition(kFlashlightPosition);
    flashlight.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kFlashlightTarget - kFlashlightPosition, Engine::Vector3::Up()));
    Engine::LightComponent& light = flashlight.AddComponent<Engine::LightComponent>();
    light.SetType(Engine::LightType::Spot);
    light.SetColor(kFlashlightColor);
    light.SetIntensity(kFlashlightIntensity);
    light.SetRange(kFlashlightRange);
    light.SetSpotAngle(Engine::Math::ToRadians(kFlashlightAngleDegrees));
    light.SetSpotInnerAngle(Engine::Math::ToRadians(kFlashlightInnerAngleDegrees));

    // カメラの自動の露出（最初のフレームですぐ合わせるので、絵は時間で変わらない）と夜の青み
    Engine::CameraComponent& cameraComponent = camera.GetComponent<Engine::CameraComponent>();
    cameraComponent.SetAutoExposureEnabled(true);
    cameraComponent.SetNightTintStrength(kDarkRoomNightTintStrength);
}

void CreateRenderBaselineMiscView(Engine::Scene& scene, const PhotoKit& kit) {
    // 4 つの見本は、DemoScene と同じ所に置く（どれも main の視点で写していたので、1 つの視点に並ぶ）
    CreateDissolveSample(scene, kit);
    CreateGltfSamples(scene, kit);
    CreateComputeSamples(scene, kit);
    CreateUiSamples(scene, kit);
}

void ApplyRenderBaselineTimeOfDay(Engine::GameObject& sun, Engine::GameObject& camera, std::uint8_t stage) {
    Engine::LightComponent* light = sun.FindComponent<Engine::LightComponent>();
    Engine::SkyComponent* sky = camera.FindComponent<Engine::SkyComponent>();
    if (stage == 0 || stage > kTimeOfDayStages.size() || light == nullptr || sky == nullptr) {
        return;
    }
    // 段を順に進めても、最後の段の値だけが残る（環境光は、既定の色に段の倍率を掛ける）
    const TimeOfDayStage& values = kTimeOfDayStages[stage - 1];
    const Engine::Vector3 toLight = DirectionFromAngles(values.m_lightElevation, values.m_lightAzimuth);
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(toLight * -1.0f, Engine::Vector3::Up()));
    light->SetColor(values.m_lightColor);
    light->SetIntensity(values.m_lightIntensity);
    light->SetAmbientColor(light->GetAmbientColor() * values.m_ambientScale);
    sky->SetSunDirectionOverrideEnabled(values.m_isNight);
    sky->SetMoonEnabled(values.m_isNight);
    if (values.m_isNight) {
        sky->SetSunElevation(values.m_sunElevation);
        sky->SetSunAzimuth(values.m_sunAzimuth);
        sky->SetMoonElevation(values.m_lightElevation);
        sky->SetMoonAzimuth(values.m_lightAzimuth);
    }
}

void ApplyRenderBaselineWeather(Engine::Scene& scene, RenderBaselineWeather weather, const Engine::Vector3& cameraPosition) {
    Engine::WeatherSystem& weatherSystem = scene.GetWeather();
    switch (weather) {
    case RenderBaselineWeather::Clear:
        break;
    case RenderBaselineWeather::HeightFog:
        weatherSystem.SetFogDensity(kHeightFogDensity);
        weatherSystem.SetFogBaseHeight(kHeightFogBaseHeight);
        weatherSystem.SetFogHeightFalloff(kHeightFogFalloff);
        break;
    case RenderBaselineWeather::Rain:
        weatherSystem.SetRainIntensity(1.0f);
        weatherSystem.SetWind(kWeatherWindDirection, kRainWind);
        break;
    case RenderBaselineWeather::Snow:
        weatherSystem.SetSnowIntensity(1.0f);
        weatherSystem.SetWind(kWeatherWindDirection, kSnowWind);
        break;
    case RenderBaselineWeather::RainArea: {
        // DemoScene の天気の見本は、段を替えるときに風の強さを 0 にしてから入れる（向きは残る）
        weatherSystem.SetWind(kWeatherWindDirection, 0.0f);
        Engine::WeatherArea area;
        area.m_center = cameraPosition + kRainAreaOffset;
        area.m_radius = kRainAreaRadius;
        area.m_edgeWidth = kRainAreaEdge;
        weatherSystem.SetRainIntensity(1.0f);
        static_cast<void>(weatherSystem.AddArea(area));
        break;
    }
    case RenderBaselineWeather::Thunderstorm:
        // 差分は雨の強さだけを入れる（風は既定のまま）
        weatherSystem.SetRainIntensity(1.0f);
        break;
    }
}

Engine::Vector3 GetRenderBaselineLightningGroundPoint(const Engine::Vector3& cameraPosition) {
    // DemoScene の雷の乱数（LCG）の 1 つ目は向きに使い（差分は向きを決まった値にした）、2 つ目で距離を決める
    std::uint32_t state = kLightningRandomSeed;
    const auto next = [&state]() {
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / 16777216.0f;
    };
    static_cast<void>(next());
    const float distance = kLightningMinDistance + next() * (kLightningMaxDistance - kLightningMinDistance);
    return Engine::Vector3(cameraPosition.x + std::cos(kLightningAngle) * distance, kLightningGroundHeight, cameraPosition.z + std::sin(kLightningAngle) * distance);
}
