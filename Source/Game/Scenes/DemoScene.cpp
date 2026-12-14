#include "Game/Scenes/DemoScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Engine/Graphics/Font.h"
#include "Engine/Graphics/Material.h"
#include "Engine/Graphics/Mesh.h"
#include "Engine/Graphics/MeshPrimitives.h"
#include "Engine/Graphics/Procedural/RockGenerator.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Graphics/ShaderDesc.h"
#include "Engine/Graphics/Terrain/RiverPath.h"
#include "Engine/Graphics/Terrain/TerrainHeightField.h"
#include "Engine/Graphics/Terrain/TerrainLayers.h"
#include "Engine/Graphics/Water/WaterfallShape.h"
#include "Engine/Graphics/Terrain/TerrainMeshSet.h"
#include "Engine/Graphics/Terrain/TerrainRiverCarve.h"
#include "Engine/Graphics/Terrain/TerrainSurfaceMaps.h"
#include "Engine/Graphics/Terrain/TerrainTexelMap.h"
#include "Engine/Graphics/Vegetation/VegetationScatter.h"
#include "Engine/Graphics/VertexTypes.h"
#include "Engine/Platform/Audio/AudioSystem.h"
#include "Engine/Platform/InputActions.h"
#include "Engine/Platform/SaveStore.h"
#include "Engine/Scene/Components/Animator.h"
#include "Engine/Scene/Components/AudioListener.h"
#include "Engine/Scene/Components/AudioSource.h"
#include "Engine/Scene/Components/CameraComponent.h"
#include "Engine/Scene/Components/Collider.h"
#include "Engine/Scene/Components/FireLightComponent.h"
#include "Engine/Scene/Components/FogVolumeComponent.h"
#include "Engine/Scene/Components/LightComponent.h"
#include "Engine/Scene/Components/MeshRenderer.h"
#include "Engine/Scene/Components/ParticleEmitter.h"
#include "Engine/Scene/Components/Rigidbody.h"
#include "Engine/Scene/Components/SkyComponent.h"
#include "Engine/Scene/Components/TerrainComponent.h"
#include "Engine/Scene/Components/UiImage.h"
#include "Engine/Scene/Components/UiText.h"
#include "Engine/Scene/Components/VegetationComponent.h"
#include "Engine/Scene/Components/WaterSprayComponent.h"
#include "Engine/Scene/Components/Wetness.h"
#include "Engine/Scene/Components/WaterSurface.h"
#include "Engine/Scene/Components/Waterfall.h"
#include "Engine/Scene/Components/WetnessVolume.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/GameObject.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/FiniteChecks.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"
#include "Game/Components/BoneSwing.h"
#include "Game/Components/ComputeSelfCheck.h"
#include "Game/Components/DissolveSample.h"
#include "Game/Components/HeatGridSample.h"
#include "Game/Components/HopSequence.h"
#include "Game/Components/ManyLightsSample.h"
#include "Game/Components/MotionSwitcher.h"
#include "Game/Components/MouseRayProbe.h"
#include "Game/Components/Spinner.h"
#include "Game/Components/TriggerIndicator.h"
#include "Game/Components/UiSpinSample.h"
#include "Game/Components/UiToggleButton.h"
#include "Game/GameActions.h"
#include "Game/SceneFlow.h"

#if ENGINE_DEBUG_TOOLS
#include "Engine/Render/DebugDraw.h"
#endif

namespace {
    /// @brief 読み込んだときのカメラの位置（原点を見る）。Marker の 1 つ目と人形の前は、この位置へ向ける。
    /// @note  カメラは動かさない（場面を見回すのは、Debug の Scene の窓。8c-2b）。Marker と人形の向きも、読み込んだときに決めたまま変わらない。
    ///        物の置き方の注（画面のどこに見えるか、Debug 構成の窓に隠れないか）も、読み込んだときの視点（この位置から原点を見る）でのもの。
    ///        「Debug 構成の窓に隠れない」は、8c-1 の前（場面が窓全体に出て、ImGui の窓が重なっていた頃）に決めた置き場所の訳（8c-1 から、Debug の場面は Game の窓に出る）。
    constexpr Engine::Vector3 kCameraPosition(0.0f, 2.5f, -5.0f);

    /// @brief カメラの背景の色（明るい青みの灰色。黒に近い輪郭線と暗い色の物が、背景に埋もれないように）。MainCamera には空（SkyComponent）を
    ///        付けるので、背景には見えない（消す色としてだけ使う。空を止めると、この色の背景に戻る）。
    constexpr Engine::Vector4 kClearColor(0.62f, 0.66f, 0.72f, 1.0f);

    /// @brief MainCamera の空の地面の色（地平線より下の色）。読み込んだときの視点では、背景の大半がこの色になるので、背景の色（kClearColor）に近い
    ///        明るい青みの灰色にして、黒に近い輪郭線と暗い色の物が埋もれないようにする（SkyComponent の既定は暗い灰褐色）。
    constexpr Engine::Vector3 kSkyGroundColor(0.55f, 0.58f, 0.63f);
    /// @brief 起動したときに、空から作る環境の光を on にするか（9e1c。操作 ToggleEnvironmentLighting（L）で切り替える。LT12 の絵の確かめ（shot12_ibl.patch）が
    ///        true にして撮る）。
    constexpr bool kEnvironmentLightingStartEnabled = false;

    /// @brief MainCamera のブルームの閾値と強さ（火花と、白より明るい面（Toon の球のハイライトなど）がにじむ。煙は光らない）。
    constexpr float kBloomThreshold = 1.0f;
    constexpr float kBloomIntensity = 0.3f; ///< 9e1 で色を線形にして、1 を超える値が大きくなり、にじみが強くなったので、0.5 から下げた（Engine の既定 0.5 は変えない）

    /// @brief G キーで入れる、ポストの見本の値（ブルームの膝、彩度、粒、ガンマ。どれも、効いていることが絵で分かる大きさ）。
    constexpr float kSampleBloomSoftKnee = 0.5f;
    constexpr float kSampleSaturation = 0.5f;
    constexpr float kSampleFilmGrain = 0.03f;
    constexpr float kSampleOutputGamma = 1.2f;

    /// @brief 投げる立方体を置き直す位置。
    constexpr Engine::Vector3 kThrowStartPosition(-3.2f, -1.5f, 0.5f);

    /// @brief 投げ上げる速度。
    constexpr Engine::Vector3 kThrowVelocity(0.6f, 6.0f, 0.0f);

    /// @brief 物体がこれより下に落ちたら（画面の下の外に出たら）、元の位置に戻す（投げた立方体と、積み重ねる箱）。
    constexpr float kRespawnHeight = -6.5f;

    /// @brief Trigger の板の位置（投げた立方体が、上がるときと落ちるときの 2 回通る）。
    constexpr Engine::Vector3 kGatePosition(-2.9f, -0.5f, 0.5f);

    /// @brief Trigger の板の大きさ（標準の立方体のメッシュに掛ける）。
    constexpr Engine::Vector3 kGateScale(1.4f, 0.1f, 1.4f);

    /// @brief Trigger の板の、何も重なっていないときの色。
    constexpr Engine::Vector4 kGateIdleColor(0.45f, 0.45f, 0.5f, 1.0f);

    /// @brief Trigger の板の、何かが重なっているときの色。
    constexpr Engine::Vector4 kGateActiveColor(1.0f, 0.85f, 0.2f, 1.0f);

    /// @brief 右の床の位置と大きさ（上の面の高さは -1.5）。
    constexpr Engine::Vector3 kFloorPosition(2.9f, -1.6f, 0.5f);
    constexpr Engine::Vector3 kFloorScale(3.2f, 0.2f, 2.0f);

    /// @brief 積み重ねる箱の大きさ（辺の長さ）と、落とし始める位置（少しずつ横にずらす）。
    constexpr float kStackBoxSize = 0.5f;
    constexpr Engine::Vector3 kStackDropPositions[] = {
        { 3.4f, 0.0f, 0.5f },
        { 3.45f, 0.8f, 0.5f },
        { 3.35f, 1.6f, 0.5f },
    };

    /// @brief 傾けたカプセル（静的な Collider と、同じ半径と高さのカプセルの Mesh）の位置、傾き（Z 軸の周りの角度）、半径、高さ（両端の半球を含む）、色。
    constexpr Engine::Vector3 kCapsulePosition(0.0f, -1.3f, 0.5f);
    constexpr float kCapsuleTiltDegrees = 30.0f;
    constexpr float kCapsuleRadius = 0.3f;
    constexpr float kCapsuleHeight = 1.2f;
    constexpr Engine::Vector4 kCapsuleColor(0.55f, 0.75f, 0.55f, 1.0f);

    /// @brief 止めたまま前を、読み込んだときのカメラの位置へ向ける Marker の位置。
    /// @note  Marker は 2 つとも奥に置き、子の立方体の回る道（半径 1.8、y = 0）、投げる立方体の道、カプセル、右の床から離す。
    ///        モデルの底（y = 0）を、右の床の上の面と同じ高さにする。x は、読み込んだときの視点で、回る親の立方体に正面が隠れない所にする。
    constexpr Engine::Vector3 kMarkerPosition(-1.5f, -1.5f, 2.2f);

    /// @brief 回る Marker の位置。
    constexpr Engine::Vector3 kSpinningMarkerPosition(1.5f, -1.5f, 2.2f);

    /// @brief 市松模様のテクスチャ（親の立方体、積む箱、形の見本の球とトーラス、右上の UI のアイコンに貼る）。
    constexpr std::string_view kCheckerTexturePath = "Textures/Checker.png";

    /// @brief Marker のモデル（Assets からの相対パス。色とテクスチャは、隣の Marker.mtl から読む）。
    constexpr std::string_view kMarkerModelPath = "Models/Marker/Marker.obj";

    /// @brief 回る Marker の鼻の色（.mtl の橙の代わり）。
    constexpr Engine::Vector4 kSpinningMarkerNoseColor(0.2f, 0.45f, 1.0f, 1.0f);

    /// @brief 回る Marker の鼻の発光の強さ（発光の見本。Lit の物の、1 つの材質だけが光る）。
    /// @note  鼻の色 × 強さ を、光と影の後の色に足す。足した後の青が 1 を超えるので（足す色だけでは青がちょうど 1 で、光の分が乗る）、
    ///        MainCamera のブルーム（閾値 1）で鼻の周りに青い暈が出る。1.0 は、鼻が水色に明るくなっても形が残り、暈は鼻の周りに薄く出るだけで、
    ///        左奥の止まった Marker には届かない値（読み込んだときの視点で、鼻が見える向きに回った絵で決めた）。
    constexpr float kSpinningMarkerNoseEmission = 1.0f;

    /// @brief 格子の箱の位置。
    /// @note  左上の、何も通らない所に置く（子の立方体の回る道、投げる立方体の道、Marker より上）。
    ///        Debug 構成でも、読み込んだときの視点で、左の階層の窓と、上の真ん中のデバッグの窓に隠れない所にする。
    constexpr Engine::Vector3 kLatticeCubePosition(-2.1f, 1.1f, 1.8f);

    /// @brief 格子の箱の色（白の格子の Lattice.png に掛ける）。
    constexpr Engine::Vector4 kLatticeCubeColor(0.3f, 0.85f, 0.75f, 1.0f);

    /// @brief 格子の箱に貼るテクスチャ（Assets からの相対パス。穴はアルファ 0）。
    constexpr std::string_view kLatticeTexturePath = "Textures/Lattice.png";

    /// @brief ガラスの箱の組の位置（空の親。Y 軸の周りに回す）。
    /// @note  右上の、何も通らない所に置く（格子の箱と左右で向かい合う。回る Marker より上で、右の床に落とす箱の道より左）。
    ///        Debug 構成でも、読み込んだときの視点で、上の真ん中のデバッグの窓と、右のインスペクターの窓に隠れない所にする。
    constexpr Engine::Vector3 kGlassPairPosition(2.1f, 1.1f, 1.8f);

    /// @brief ガラスの箱の組を回す速さ（1 秒あたりの度）。
    constexpr float kGlassPairSpinDegrees = 30.0f;

    /// @brief 赤のガラスの箱の、親から見た位置（青の箱は、親を挟んだ逆の位置）。
    /// @note  回ると、カメラから見た 2 つの箱の前後が入れ替わる。斜めに置き、回り始め（時間を止めた画面）でも 2 つが重なって見えるようにする。
    constexpr Engine::Vector3 kGlassBoxOffset(0.25f, 0.0f, 0.35f);

    /// @brief ガラスの箱の大きさ（辺の長さ）。
    constexpr float kGlassBoxSize = 0.5f;

    /// @brief 赤と青のガラスの箱の色（A = 0.4。AlphaMode は Opaque のままで、A が 1 未満なので、透明のパスで後ろの色と混ぜて描く）。
    constexpr Engine::Vector4 kGlassRedColor(1.0f, 0.2f, 0.15f, 0.4f);
    constexpr Engine::Vector4 kGlassBlueColor(0.15f, 0.4f, 1.0f, 0.4f);

    /// @brief 球のモデル（Assets からの相対パス。半径 0.5 の UV 球で、隣の ToonBall.mtl の材質は白の Body が 1 つ）。
    constexpr std::string_view kToonBallModelPath = "Models/ToonBall/ToonBall.obj";

    /// @brief Lit の球、加算のスフィアの Toon の球、乗算のスフィアの Toon の球の位置（左から順に、横に並べる）。
    /// @note  手前の下の、何も通らない所に置く（投げる立方体の道より右、右の床より下で、カプセルと Marker より手前）。
    ///        Debug 構成でも、読み込んだときの視点で、左の階層の窓と、右のインスペクターの窓に隠れない所にする。
    constexpr Engine::Vector3 kLitBallPosition(-0.9f, -2.2f, -1.0f);
    constexpr Engine::Vector3 kToonBallPosition(0.25f, -2.2f, -1.0f);
    constexpr Engine::Vector3 kToonBallSoftPosition(1.4f, -2.2f, -1.0f);

    /// @brief Lit の球と、加算のスフィアの Toon の球の色（同じ色にして、陰の付き方を比べる）。
    constexpr Engine::Vector4 kToonBallColor(1.0f, 0.6f, 0.25f, 1.0f);

    /// @brief 乗算のスフィアの Toon の球の色（水色）。
    constexpr Engine::Vector4 kToonBallSoftColor(0.55f, 0.8f, 1.0f, 1.0f);

    /// @brief 加算のスフィアの Toon の球の輪郭線の色（黒に近い色）と太さ（Material::SetOutlineSize。1 で、近くではワールドで 4.6 mm）。
    constexpr Engine::Vector4 kToonBallOutlineColor(0.05f, 0.04f, 0.04f, 1.0f);
    constexpr float kToonBallOutlineSize = 1.5f;

    /// @brief 乗算のスフィアの Toon の球の輪郭線の色（紺）と太さ（加算の球より太くして、太さの違いを比べる）。
    constexpr Engine::Vector4 kToonBallSoftOutlineColor(0.05f, 0.08f, 0.3f, 1.0f);
    constexpr float kToonBallSoftOutlineSize = 2.5f;

    /// @brief 乗算のスフィアの Toon の球の、段の付いた反射（Material::SetSpecularEnabled。光の側の白い段）の色、強さ（大きいほど光る所が小さい）、
    ///        やわらかさ（0 で硬い段）。加算のスフィアの球には付けない（スフィアの足し算と二重に光るため）。
    constexpr Engine::Vector3 kToonBallSoftSpecularColor(0.5f, 0.5f, 0.5f);
    constexpr float kToonBallSoftSpecularPower = 40.0f;
    constexpr float kToonBallSoftSpecularSoftness = 0.0f;

    /// @brief 同じ球の N·V のリム（Material::SetRimEnabled。視線と平行に近い縁の光）の色、鋭さ（大きいほど縁が細い）、やわらかさ。
    constexpr Engine::Vector3 kToonBallSoftRimColor(0.6f, 0.7f, 0.8f);
    constexpr float kToonBallSoftRimPower = 3.0f;
    constexpr float kToonBallSoftRimSoftness = 0.5f;

    /// @brief Lit の球の、やわらかい反射（Lit でも効く見本）の色、強さ、やわらかさ（1 でなだらか）。
    constexpr Engine::Vector3 kLitBallSpecularColor(0.3f, 0.3f, 0.3f);
    constexpr float kLitBallSpecularPower = 40.0f;
    constexpr float kLitBallSpecularSoftness = 1.0f;

    /// @brief Game のシェーダーの見本（8h）: 左の Lit の球に付ける溶けるシェーダーの desc（VS は Engine の標準の LitVS とそのスキンの版を EngineAssets/Shaders/ の頭で指し、
    ///        PS は Assets/Shaders の物。レイの影の版も持つ）と、最初から見本を on にするか（既定 false で、既定の絵を変えない。絵を撮る差分（LT12 の shot12_dissolve.patch）が
    ///        true にする。操作 ToggleDissolve（T）で切り替える）。
    constexpr std::string_view kDissolveVertexShaderPath = "EngineAssets/Shaders/LitVS.hlsl";
    constexpr std::string_view kDissolveSkinnedVertexShaderPath = "EngineAssets/Shaders/LitSkinnedVS.hlsl";
    constexpr std::string_view kDissolvePixelShaderPath = "DissolvePS.hlsl";
    constexpr std::string_view kDissolveRayTracedShadowPixelShaderPath = "DissolveRtShadowPS.hlsl";
    constexpr bool kDissolveSampleStartsEnabled = false;

    /// @brief 2 つの Toon の球のトゥーン（縦のランプ。上半分が白、下半分が少し青い灰色）。
    constexpr std::string_view kToonRampTexturePath = "Textures/ToonRamp.png";

    /// @brief 加算のスフィア（真ん中は黒で、縁ほど明るく、左上ほど明るい縁の光）。
    constexpr std::string_view kSphereRimTexturePath = "Textures/SphereRim.png";

    /// @brief 乗算のスフィア（左上が白で、縁に向かって灰色になる、やわらかい陰）。
    constexpr std::string_view kSphereSoftTexturePath = "Textures/SphereSoft.png";

    /// @brief PMX の球のモデル（Assets からの相対パス。半径 0.5 の UV 球で、材質は上の半球の「本体」と下の半球の「下」の 2 つ。
    ///        トゥーンは ToonRamp.png、「本体」のスフィアは SphereRim.png（加算）で、どちらも .pmx のテクスチャの表が指す）。
    constexpr std::string_view kPmxBallModelPath = "Models/PmxBall/PmxBall.pmx";

    /// @brief PMX の球の位置。
    /// @note  3 つの球の並びの左の、何も通らない所に置く（画面で、投げる立方体が落ちる道より左。手前にあるので、近いと落ちる立方体を隠す）。
    ///        Debug 構成でも、読み込んだときの視点で、左の階層の窓に隠れない所にする。
    constexpr Engine::Vector3 kPmxBallPosition(-2.7f, -2.2f, -1.0f);

    /// @brief PMX の人形のモデル（Assets からの相対パス。高さ 1.2 m の箱と円柱の人形で、骨は 70 本（標準の名前の 28 本。脚の頂点は足D、ひざD、足首D に
    ///        だけ重みがあり、D 骨は回転の付与で足、ひざ、足首についてくる。後ろに、頭の左右の髪の房 2 本（3 段）と、ひざ丈のスカート（12 列 × 3 段）の
    ///        揺れものの骨 42 本）。材質は「体」「頭」「髪」「スカート」の 4 つで、値は .pmx から入る。剛体 51（頭、体、足、上腕は骨に付いて動き、房と
    ///        スカートは物理で動く）とジョイント 78 で、Animator に物理の表を渡して揺らす（房は頭の振りで、スカートは左足の振りに押されて揺れる）。
    ///        モーフは 4 つ（まばたき（頂点）、赤面（材質「頭」の加算）、青白い（材質「頭」の乗算）、にっこり（まばたきと赤面のグループ））で、
    ///        Animator にモーフの表を渡すが、コードでは重みを置かない（まばたきと赤面はモーションのキーで動き、ほかは 0。まばたきとにっこりは
    ///        同じ目の頂点を動かし、両方が強く効くと目の箱が裏返る））。
    constexpr std::string_view kPmxDollModelPath = "Models/PmxDoll/PmxDoll.pmx";

    /// @brief PMX の人形のモーション（Assets からの相対パス。自作の VMD で、長さは 120 フレーム（4 秒。ループで再生する）。動かすのはセンター（上下）、上半身（ひねり）、
    ///        首（かしげ）、左ひじ（上げた左腕の先で手を振る）、右ひじ、左ひざだけで、コードのポーズと BoneSwing の骨にはキーが無い。
    ///        どの骨も 0 フレームと最後のフレームは休みの姿勢）。モーフのキーは、まばたき（2 秒ごとに、43 フレームと 103 フレームで閉じる）と
    ///        赤面（0 から 60 フレームの 0.8 まで上がって 0 に戻る）だけで、どちらも 0 フレームと最後のフレームは 0。青白いとにっこりにはキーが無い。
    constexpr std::string_view kPmxDollMotionPath = "Models/PmxDoll/PmxDollWave.vmd";

    /// @brief 人形の MotionSwitcher の、混ぜる秒数（インスペクターの欄で変えられる）。
    constexpr float kPmxDollMotionFadeSeconds = 0.5f;

    /// @brief 音の見本のファイル（Assets からの相対。自作。作り方は Assets/README.md）。BGM は MP3（8g。Media Foundation で解く。頭と終わりの余りを切るので、
    ///        ループのつなぎ目に無音が入らない）、うなりと効果音は WAV。
    constexpr std::string_view kDemoBgmPath = "Sounds/DemoBgm.mp3";
    constexpr std::string_view kDemoHumPath = "Sounds/DemoHum.wav";
    constexpr std::string_view kDemoBeepPath = "Sounds/DemoBeep.wav";

    /// @brief PMX の人形の足元の位置。
    /// @note  PMX の球と Lit の球の上の空いている所に置く（左腕を上げても、左の床と Marker に届かない）。投げる立方体は人形の後ろを通り、子の立方体は、
    ///        回る道の手前の側で人形の頭と左腕の前を通る（時間を止めた画面では重ならない）。Debug 構成でも、読み込んだときの視点で、左の階層の窓と、上の真ん中の
    ///        デバッグの窓に隠れない所にする。
    constexpr Engine::Vector3 kPmxDollPosition(-1.7f, -2.0f, -0.2f);

    /// @brief glTF の見本のモデル（8f。Assets からの相対パス。どちらも Blender 4.5 で作り、glTF 2.0 で書き出した）。
    ///        GltfCrate.glb は 1 m の箱で、Checker.png を .glb に埋め込んである（横の 4 面は、外から見て暗いマスが左上）。GltfPair.gltf（と隣の GltfPair.bin）は、
    ///        Checker.png の親の箱（Y の周りに 30 度回し、高さを半分にしたノード）と、Lattice.png の子の板（1 m 四方の板のノード。親の上 1 m で、親の回転と大きさを受けて幅 1 m・高さ 0.5 m になる。切り抜き（MASK）と両面）で、
    ///        画像は外の ../../Textures/ の物を指す。
    constexpr std::string_view kGltfCrateModelPath = "Models/GltfCrate/GltfCrate.glb";
    constexpr std::string_view kGltfPairModelPath = "Models/GltfPair/GltfPair.gltf";

    /// @brief glTF の見本の大きさ（Transform の大きさ。2 つとも同じ倍率）、箱の位置と回す速さ（1 秒あたりの度）、親子の 2 つの物の位置（親の箱の真ん中）。
    /// @note  右上のガラスの箱の組の下の、何も通らない所に、左から箱、親子の 2 つの物の順に並べる（0.7 倍にして、箱は y が −0.35〜0.35、親子の物は
    ///        −0.43〜0.63）。子の立方体の回る道（半径 1.8、y = 0）、ガラスの箱（下の端 y = 0.85）、回る Marker（上の端 y = −0.9）、右の床に積む箱から離し、
    ///        回る箱の角も届かない。Debug 構成でも、読み込んだときの視点で、右のインスペクターの窓と上の左のデバッグの窓に隠れない所にする。
    constexpr float kGltfSampleScale = 0.7f;
    constexpr Engine::Vector3 kGltfCratePosition(2.05f, 0.0f, 2.2f);
    constexpr float kGltfCrateSpinDegrees = 30.0f;
    constexpr Engine::Vector3 kGltfPairPosition(3.25f, -0.25f, 2.2f);

    /// @brief 最初から glTF の見本を出すか（既定 false で、既定の絵を変えない。絵を撮る差分（LT12 の shot12_gltf.patch）が true にする。
    ///        操作 ToggleGltfSamples（M）で出す・消す）。
    constexpr bool kGltfSamplesStartActive = false;

    /// @brief 影を受ける地面（描くだけで、Collider は付けない）の中心と大きさと色。1 辺 1 の平面を伸ばす。面は y = -2.75（手前の球の下の端 -2.7 の
    ///        少し下）で、x は -2.0〜4.5、z は -2.0〜3.0（手前の球、人形、Marker、右の床の下）。
    /// @note  投げる立方体は、左（x が -2.4 ほど）で地面の高さを通って下へ落ちる（y = -6.5 で投げ直す）ので、地面の左の端を x = -2.0 にして、
    ///        立方体が地面を抜けて見えないようにする。左の PMX の球（x = -2.7）は、地面の外になる。
    constexpr Engine::Vector3 kShadowGroundPosition(1.25f, -2.75f, 0.5f);
    constexpr Engine::Vector3 kShadowGroundScale(6.5f, 1.0f, 5.0f);
    constexpr Engine::Vector4 kShadowGroundColor(0.45f, 0.47f, 0.5f, 1.0f);

    /// @brief 点光源の見本（橙の松明の光。影は落とさない）の位置、色、強さ、届く範囲（m）。手前の 3 つの球の少し上の前に置く。
    constexpr Engine::Vector3 kPointLightPosition(0.3f, -1.4f, -2.0f);
    constexpr Engine::Vector3 kPointLightColor(1.0f, 0.6f, 0.25f);
    constexpr float kPointLightIntensity = 0.133f; ///< 光の量の倍率（9e1 で線形の色にしたので、前の見た目の倍率 0.4 を sRGB の式で光の量に直した値。白い光の Toon は前と同じ見た目）
    constexpr float kPointLightRange = 3.0f;
    constexpr float kPointLightMoveSpeed = 2.0f; ///< 操作 Move で点光源を動かす速さ（m/s。倒し方が 1 のとき）

    /// @brief スポットの見本（青白い光。影は落とさない）の位置、照らす先、色、強さ、届く範囲（m）、外側と内側の全角（度）。
    ///        人形の右の、影の地面（ShadowGround）の上を照らす。
    constexpr Engine::Vector3 kSpotLightPosition(-0.6f, -0.5f, 0.6f);
    constexpr Engine::Vector3 kSpotLightTarget(-0.6f, -2.75f, 0.8f);
    constexpr Engine::Vector3 kSpotLightColor(0.7f, 0.8f, 1.0f);
    constexpr float kSpotLightIntensity = 8.35f; ///< 光の量の倍率（9e1 で線形の色にしたので、前の見た目の倍率 2.5 を sRGB の式で光の量に直した値。白い光の Toon は前と同じ見た目）
    constexpr float kSpotLightRange = 8.0f;
    constexpr float kSpotLightAngleDegrees = 40.0f;
    constexpr float kSpotLightInnerAngleDegrees = 25.0f;

    /// @brief たくさんの光の見本（9e5a。CreateManyLights）: 小さな色の点光源を置く箱と、数。箱は、影の地面（y = -2.75）の 8 cm 上から、回る親の立方体の少し上まで。
    ///        横と奥は、影の地面より少し広い。光は箱の底の近くに多いので、地面に色の丸が並ぶ（ManyLightsSample.h）。
    constexpr Engine::Vector3 kManyLightsAreaMin(-2.4f, -2.67f, -2.3f);
    constexpr Engine::Vector3 kManyLightsAreaMax(4.9f, 0.6f, 3.3f);
    constexpr std::uint32_t kManyLightsCount = 1024;

    /// @brief 最初からたくさんの光の見本を出すか（既定 false で、既定の絵を変えない。絵を撮る差分（LT12 の shot12_lights.patch）が true にする。
    ///        操作 ToggleManyLights（I）で出す・消す）。
    constexpr bool kManyLightsStartActive = false;

    /// @brief 暗い部屋の見本（9e5c。CreateDarkRoom）: カメラ（kCameraPosition）を囲む部屋の内側の範囲（m）と壁の厚さと色。窓が無いので、太陽の光は
    ///        壁の影になり、中は環境光と懐中電灯だけで照らされる。カメラの自動の露出が、暗い部屋を明るく見せ（出した最初のフレームですぐ合わせる）、
    ///        夜の青みが暗い所を青くする。
    constexpr Engine::Vector3 kDarkRoomMin(-2.0f, 0.0f, -6.5f);
    constexpr Engine::Vector3 kDarkRoomMax(2.0f, 3.5f, -2.0f);
    constexpr float kDarkRoomWallThickness = 0.1f;
    constexpr Engine::Vector4 kDarkRoomWallColor(0.6f, 0.6f, 0.6f, 1.0f);
    /// @brief 床の上の箱（懐中電灯が照らす物）の位置、大きさ、色。
    constexpr Engine::Vector3 kDarkRoomBoxPosition(0.5f, 0.4f, -3.0f);
    constexpr float kDarkRoomBoxSize = 0.8f;
    constexpr Engine::Vector4 kDarkRoomBoxColor(0.9f, 0.5f, 0.2f, 1.0f);
    /// @brief 懐中電灯（スポット）: カメラの少し右下に置き、床の上の箱へ向ける。
    constexpr Engine::Vector3 kFlashlightPosition(0.25f, 2.3f, -5.0f);
    constexpr Engine::Vector3 kFlashlightTarget(0.5f, 0.4f, -3.0f);
    constexpr Engine::Vector3 kFlashlightColor(1.0f, 0.9f, 0.75f);
    constexpr float kFlashlightIntensity = 1.5f; // 自動の露出が暗い部屋を明るくする（上限の 8 倍近く）ので、弱めにして、照らした箱が白く飛ばないようにする
    constexpr float kFlashlightRange = 8.0f;
    constexpr float kFlashlightAngleDegrees = 30.0f;
    constexpr float kFlashlightInnerAngleDegrees = 18.0f;
    /// @brief 部屋を出す間の、カメラの夜の青みの強さ（消すと 0 に戻す）。
    constexpr float kDarkRoomNightTintStrength = 0.8f;
    /// @brief 起動したときに部屋を出すか（false。撮る絵を変えない。操作 ToggleDarkRoom（N）で出す・消す。絵を撮る差分（LT12 の shot12_darkroom.patch）が
    ///        true にすると、起動したときからカメラの自動の露出と夜の青みも入る）。
    constexpr bool kDarkRoomStartActive = false;

    /// @brief PBR の見本（9e1b）。標準の Pbr シェーダーで描き、空の親 PbrSamples の子にして、操作 TogglePbrSamples（B）で出す・消す。
    /// @note  読み込んだときの視点で、上の帯（題名の下、格子の箱とガラスの箱の組の手前の空。左上の板と右上のアイコンの UI には重ならない）に、左から、出っ張りの板、
    ///        粗さ × 金属の球の列、発光の球の順に並べる。どれも z = 0.5（格子の箱とガラスの箱より手前）。
    ///        球の列: 形の見本の球（半径 0.25）を 0.8 倍（半径 0.2）にして、0.5 m おきに 5 つ × 2 段。上の段が金属（金色）、下の段が金属でない物（青）で、
    ///        左から粗さ 0、0.25、0.5、0.75、1（0 はシェーダーの下限 0.05 になる）。
    constexpr std::array<float, 5> kPbrSampleRoughnesses = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
    constexpr float kPbrSampleSphereScale = 0.8f;
    constexpr float kPbrSampleSpacing = 0.5f;
    constexpr Engine::Vector3 kPbrSampleLowerRowCenter(0.0f, 1.5f, 0.5f); ///< 下の段（金属でない物）の真ん中の球の中心。上の段は kPbrSampleRowHeight だけ上
    constexpr float kPbrSampleRowHeight = 0.45f;
    constexpr Engine::Vector4 kPbrSampleMetalColor(1.0f, 0.86f, 0.57f, 1.0f);       ///< 金属の段の基本色（金色。見た目の色。金属の正面の反射率になる）
    constexpr Engine::Vector4 kPbrSampleDielectricColor(0.25f, 0.45f, 0.85f, 1.0f); ///< 金属でない段の基本色（青。正面の反射率は 0.04）
    /// @brief 濡れの見本（濡れの仕組みの wt0）: 金属でない段の下に、同じ青の球を 5 つ並べ、左から濡れ 0、0.25、0.5、0.75、1 にする（粗さはどれも 0.75 の乾いた石の値。
    ///        Wetness の Component で濡らし、乾かないようにする）。列の両の端の外に、濡れ 1 の Lit の球（左）と Toon の球（右）を置く。
    constexpr std::array<float, 5> kWetSampleWetnesses = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
    constexpr float kWetSampleRoughness = 0.75f;
    constexpr Engine::Vector4 kWetSampleLitColor(0.75f, 0.45f, 0.3f, 1.0f);  ///< 濡れの見本の Lit の球の基本色（土の色。見た目の色）
    constexpr Engine::Vector4 kWetSampleToonColor(0.9f, 0.6f, 0.65f, 1.0f); ///< 濡れの見本の Toon の球の基本色（見た目の色）
    /// @brief 濡れの見本のシャワー（濡れの仕組みの wt1）: 濡れの列の右の下で、球が縦の円（半径 kShowerOrbitRadius）を回り、円の上の端で濡らす箱（シャワー）を通る。
    ///        通るたびに濡れ、箱の外では kShowerDryingTime 秒で乾くので、濡れと乾きの移り変わりが見える。
    constexpr Engine::Vector3 kShowerOrbitCenter(2.4f, 0.55f, 0.5f);
    constexpr float kShowerOrbitRadius = 0.35f;
    constexpr float kShowerOrbitDegrees = 45.0f;                     ///< 1 秒に回る角度
    constexpr Engine::Vector3 kShowerBoxSize(0.5f, 0.3f, 0.5f);       ///< 箱の大きさ（円の上の端を囲む）
    constexpr float kShowerWettingRate = 2.0f;                        ///< 箱の中の毎秒の濡れ（0.5 秒で濡れきる）
    constexpr float kShowerDryingTime = 4.0f;                         ///< 球が乾ききる秒
    constexpr Engine::Vector4 kShowerSphereColor(0.85f, 0.75f, 0.55f, 1.0f); ///< 回る球の基本色（砂の色。見た目の色）
    /// @brief 材質の違う濡れの見本（濡れの仕組みの wt5。問 W5-3 の A）: 濡れの列の下に、濡れの見え方の値が違う 5 つの Pbr の球（濡れ 1。乾かない）を並べる。
    ///        左から布（よく吸って暗くなる）、木、石（くぼみの水あり）、金属（暗くならず、つやだけ）、肌（少しだけ暗く、つやが出る）。値は自分で決めた値。
    struct WetMaterialSample final {
        const char* m_name;
        Engine::Vector4 m_color; ///< 基本色（見た目の色）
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
    /// @brief 流れの見本の人形（濡れの仕組みの wt5。問 W5-3 の A）: 手を振る PMX の人形の写しに流れを付け、濡らす箱（シャワー）の中に置く。
    ///        箱は体の全部を囲む（箱の濡らす速さは、物の原点（足もと）が箱の中にあるとき、全部の頂点に掛かる）。濡れた水が体を伝って下へ流れ、筋と水滴の
    ///        模様が出て、下の縁（あご・手・すそ）から滴が落ちる。動くスキンの体で追うかを見る。
    constexpr Engine::Vector3 kWetDollPosition(4.0f, -1.5f, 1.0f); ///< 右の床（kFloorPosition の箱。上の面が y = -1.5）の奥の端
    constexpr float kWetDollShowerMargin = 1.2f;                ///< 箱の大きさ（人形の休みの姿勢の境界の箱に掛ける倍率）
    constexpr float kWetDollShowerWettingRate = 1.5f;           ///< 箱の中の毎秒の濡れ
    /// @brief 出っ張りの板: 1 辺 1 の平面（上向き。絵の上が +Z）を、X の周りに回してカメラの側へ起こし、最初のカメラ（上から見下ろす）に正対させる
    ///        （-63.4 度で、法線が (0, 0.447, -0.894)、絵の上がほぼ上になる）。金属と粗さは、テクスチャの値をそのまま使う（Material の金属と粗さは 1）。
    constexpr Engine::Vector3 kPbrBoardPosition(-3.0f, 1.3f, 0.5f);
    constexpr float kPbrBoardSize = 1.1f;
    constexpr float kPbrBoardTiltDegrees = -63.4f;
    constexpr Engine::Vector4 kPbrBoardColor(0.8f, 0.8f, 0.82f, 1.0f);
    /// @brief 発光の球: 暗い基本色に、発光の色 × 縞のテクスチャ × 発光の強さを足す（ブルームでにじむ）。形の見本の球を 1.4 倍（半径 0.35）にする。
    constexpr Engine::Vector3 kPbrEmissivePosition(3.0f, 1.5f, 0.5f);
    constexpr float kPbrEmissiveScale = 1.4f;
    constexpr Engine::Vector4 kPbrEmissiveBaseColor(0.1f, 0.1f, 0.12f, 1.0f);
    constexpr Engine::Vector3 kPbrEmissiveColor(1.0f, 0.55f, 0.2f);
    constexpr float kPbrEmissiveStrength = 3.0f;
    constexpr float kPbrEmissiveRoughness = 0.4f;
    /// @brief PBR の見本のテクスチャ（自作。DirectX12_Framework_LocalTests の tests/tools/make_pbr_samples.py が、高さの式から作る）。
    ///        法線マップ、金属と粗さ、遮蔽はデータの絵（TextureColorSpace::Data で読む）、発光の縞は色の絵。
    constexpr std::string_view kPbrBumpNormalTexturePath = "Textures/PbrBumpNormal.png";
    constexpr std::string_view kPbrBumpMetallicRoughnessTexturePath = "Textures/PbrBumpMetallicRoughness.png";
    constexpr std::string_view kPbrBumpOcclusionTexturePath = "Textures/PbrBumpOcclusion.png";
    constexpr std::string_view kPbrEmissiveTexturePath = "Textures/PbrEmissiveStripes.png";
    /// @brief PBR の glTF の見本（9e1b の ④。Blender 4.5 で作った 1 m の箱。基本色 Checker.png、法線マップ、金属と粗さと遮蔽（書き出しが 1 つの画像にまとめた。
    ///        R が遮蔽、G が粗さ、B が金属）を .glb に埋め込んだ）。標準の Pbr シェーダーで LoadModel し、材質の値は glTF から入る（Game のコードで値を入れない）。
    ///        出っ張りの板の下に 0.4 倍で置き、Y の周りに回して、面ごとの法線マップの向きを見せる。
    constexpr std::string_view kGltfPbrModelPath = "Models/GltfPbr/GltfPbr.glb";
    constexpr Engine::Vector3 kGltfPbrPosition(-3.0f, 0.3f, 0.5f);
    constexpr float kGltfPbrScale = 0.4f;
    constexpr float kGltfPbrSpinDegrees = 20.0f;

    /// @brief 最初から PBR の見本を出すか（既定 false で、既定の絵を変えない。絵を撮る差分（LT12 の shot12_pbr.patch）が true にする。
    ///        操作 TogglePbrSamples（B）で出す・消す）。
    constexpr bool kPbrSamplesStartActive = false;

    /// @brief 計算の見本（9e4。CreateComputeSamples）の熱の広がりの板: 1 辺 1 の平面を、出っ張りの板と同じく X の周りに -63.4 度回して最初のカメラに正対させ、
    ///        右の床（上の面の高さ -1.5）の手前の左に、下の辺が床にほぼ触れるように立てる（読み込んだときの視点で、積む箱の左、glTF の見本の下。ほかの見本と重ならない）。
    ///        VS は Engine の標準の LitVS を EngineAssets/Shaders/ の頭で指し、PS は Assets/Shaders の物（格子を枡の番号で読み、色は格子の値から決める）。
    constexpr Engine::Vector3 kHeatPlatePosition(2.2f, -0.9f, 0.0f);
    constexpr float kHeatPlateSize = 1.3f;
    constexpr float kHeatPlateTiltDegrees = -63.4f;
    constexpr std::string_view kHeatGridVertexShaderPath = "EngineAssets/Shaders/LitVS.hlsl";
    constexpr std::string_view kHeatGridPixelShaderPath = "HeatGridPS.hlsl";

    /// @brief 最初から計算の見本の板を出すか（既定 false で、既定の絵を変えない。操作 ToggleComputeSamples（H）で出す・消す。自己確かめは、これに依らずいつも動く）。
    constexpr bool kComputeSamplesStartActive = false;

    /// @brief 地形の見本（9e2n の a②）。カメラの奥の 64 m 四方のなだらかな丘（1 m の枡で 65 × 65 の点、32 m の塊が 2 × 2）。手前の塊は段 0、
    ///        奥の塊は段 2 になるように、段を下げる距離を小さくしてある（ゲームの谷の既定は 48・96・192 m）。材質は標準の Terrain のシェーダー（層の塗り分け。
    ///        下の「地形の見本の層」）。右の列の塊には、川の線で彫った小川が通る（水面はまだ描かない。溝と落ち込みと淵の形だけ）。
    constexpr std::uint32_t kTerrainSampleSampleCount = 65;
    constexpr float kTerrainSampleCellSize = 1.0f;
    constexpr Engine::Vector3 kTerrainSamplePosition(-32.0f, -3.0f, 4.0f);
    constexpr std::array<float, Engine::kTerrainLodCount - 1> kTerrainSampleLodDistances{ 16.0f, 32.0f, 48.0f };
    constexpr Engine::Vector4 kTerrainSampleColor(0.36f, 0.45f, 0.24f, 1.0f);
    constexpr float kTerrainSampleRoughness = 0.95f;

    /// @brief 最初から地形の見本を出すか（既定 false で、既定の絵を変えない。操作 ToggleTerrainSample（J）で出す・消す）。
    constexpr bool kTerrainSampleStartActive = false;

    /// @brief 地形の見本の層（9e2n の a②）。層 0 草、1 土、2 岩、3 砂利（重みの絵 0 の R・G・B・A）。絵は自作（Assets/README.md）。土は絵を持たない層
    ///        （基本色だけ）、岩は三平面で貼る層（法線マップつき）。色の絵は既定の色の空間、法線マップと詰めた絵（R 遮蔽、G 粗さ、B 高さ）はデータの絵で読む。
    constexpr std::string_view kTerrainGrassBaseColorPath = "Textures/Terrain/Grass_BaseColor.png";
    constexpr std::string_view kTerrainGrassSurfacePath = "Textures/Terrain/Grass_Surface.png";
    constexpr std::string_view kTerrainRockBaseColorPath = "Textures/Terrain/Rock_BaseColor.png";
    constexpr std::string_view kTerrainRockNormalPath = "Textures/Terrain/Rock_Normal.png";
    constexpr std::string_view kTerrainRockSurfacePath = "Textures/Terrain/Rock_Surface.png";
    constexpr std::string_view kTerrainGravelBaseColorPath = "Textures/Terrain/Gravel_BaseColor.png";
    constexpr std::string_view kTerrainGravelSurfacePath = "Textures/Terrain/Gravel_Surface.png";
    constexpr Engine::Vector3 kTerrainDirtColor(0.44f, 0.34f, 0.24f);
    /// @brief 層の絵 1 枚ぶんの大きさ（m。草、土、岩、砂利）と、高さの混ぜの強さ。
    constexpr std::array<float, 4> kTerrainLayerTileSizes{ 3.0f, 3.0f, 4.0f, 1.5f };
    constexpr std::array<float, 4> kTerrainLayerHeightBlends{ 0.6f, 0.3f, 0.7f, 0.8f };
    constexpr float kTerrainDirtRoughness = 0.9f;
    /// @brief 重みを塗る決まり: 砂利は、水の中と、水際からこの幅まで（m。外へ向かって薄くなる）。
    constexpr float kTerrainGravelShoreWidth = 0.6f; // 岩 R3: 1.5 → 0.6（水際の砂利の帯を細く）
    /// @brief 土は、水際からこの幅までの帯（m。砂利の外）と、草地のまだら（ゆるい波の式が、この 2 つの値の間で濃くなる所）。
    constexpr float kTerrainDirtShoreWidth = 2.1f; // 岩 R3: 4.0 → 2.1（砂利の外の土の帯を 1.5 m に）
    constexpr float kTerrainDirtPatchStart = 0.72f;
    constexpr float kTerrainDirtPatchFull = 0.9f;
    /// @brief 岩は、急な所（法線の y が Start より小さい所から出て、Full で全部。約 20 度と約 37 度）。
    constexpr float kTerrainRockSlopeStart = 0.906f; // 岩 R3: 約 25 度（前は 0.94 の約 20 度。緩い斜面に岩が出すぎない）
    constexpr float kTerrainRockSlopeFull = 0.743f;  // 岩 R3: 約 42 度（前は 0.8 の約 37 度）
    /// @brief 地形の見本の遠景の色むらと近景の粒（岩 R3。TerrainComponent::SetColorVariation・SetGrain）。強さと大きさ（m）。
    constexpr float kTerrainColorVariation = 0.08f;
    constexpr float kTerrainColorVariationSize = 18.0f;
    constexpr float kTerrainGrain = 0.35f;
    constexpr float kTerrainGrainSize = 0.15f;
    /// @brief 重ね表示の見本（値を読むための色。光を受けない）: 草地の丸い印（地形のローカルの中心と半径（枡）。縁の 1 枡の黄の線だけで、中は塗らない。
    ///        中を青く塗ると池に見えるので、塗らない（2026-11-19。ユーザーの決め））。
    constexpr float kTerrainOverlayCenterX = 16.0f;
    constexpr float kTerrainOverlayCenterZ = 14.0f;
    constexpr float kTerrainOverlayRadius = 6.0f;
    constexpr Engine::TerrainTexel kTerrainOverlayRim{ 255, 215, 70, 210 };

    /// @brief 地形の見本の高さ（ローカルの x と z。奥ほど高い丘に、ゆるい波と細かい凸凹を足す。m）。
    [[nodiscard]] float TerrainSampleHeight(float x, float z) {
        const float depth = std::clamp(z / 64.0f, 0.0f, 1.0f);
        const float rise = depth * depth * (3.0f - 2.0f * depth);
        return 7.0f * rise * (0.65f + 0.35f * std::sin(x * 0.17f) * std::cos(z * 0.09f)) + 0.6f * std::sin(x * 0.41f + z * 0.27f);
    }

    /// @brief 地形の見本の小川の制御点（9e2n。地形のローカルの x と z。奥の上流から手前の下流へ。両端は地形の外に出して、線の端の丸みを見せない）。
    ///        水面の幅・中心の深さ・岸の幅（メートル）と、滝の印（その点のすぐ下流が落ち込みで、次の点が淵）。
    struct TerrainSampleStreamPoint final {
        float m_x;
        float m_z;
        float m_width;
        float m_depth;
        float m_bankWidth;
        bool m_isWaterfall;
    };
    constexpr std::array<TerrainSampleStreamPoint, 7> kTerrainSampleStream{ {
        { 50.0f, 68.0f, 2.5f, 0.35f, 3.0f, false },
        { 46.0f, 54.0f, 2.5f, 0.35f, 3.0f, false },
        { 54.0f, 42.0f, 3.0f, 0.4f, 3.5f, false },
        { 45.0f, 31.0f, 3.0f, 0.4f, 3.0f, true },
        { 46.0f, 25.0f, 6.0f, 0.9f, 3.0f, false },
        { 52.0f, 12.0f, 3.0f, 0.4f, 3.5f, false },
        { 48.0f, -4.0f, 3.0f, 0.4f, 3.5f, false },
    } };
    /// @brief 滝つぼの水しぶき（CreateStreamSpray。R の水しぶき）: しずくを下流へ飛ばす速さ（m/秒。上へは落差から Engine::ComputeFallSprayScale が決める）と、
    ///        滝の当たる線から下流と上流へ広げる奥行きの半分（m）。
    constexpr float kStreamSprayForwardSpeed = 1.5f;
    constexpr float kStreamSprayHalfDepth = 0.5f;
    /// @brief 滝つぼの水しぶきの、当たる線 1 m あたりの毎秒の数（しずく、密なしぶき、泡の輪、霧。r1。落差 0.5 m の値で、落差から Engine::ComputeFallSprayScale が
    ///        決めた値と線の長さを掛けて渡す。幅 3 m・落差 0.5 m で、前の 1 点の値（しずく 120、密なしぶき 60、泡の輪 4、霧 3）と同じくらい。密なしぶきは、
    ///        滝つぼが白く煙るように既定より多く）。
    constexpr float kStreamSprayDropletPerMeter = 40.0f;
    constexpr float kStreamSprayCloudPerMeter = 20.0f;
    constexpr float kStreamSprayFoamPerMeter = 1.5f;
    constexpr float kStreamSprayMistPerMeter = 1.0f;

    /// @brief 斜面の野火（CreateWildfire。天気の見た目の w5）: 燃える点の数と、線の始まりと終わり（地形のローカルの x と z）と、横の揺れ（m）。
    constexpr std::size_t kWildfirePointCount = 30;
    constexpr float kWildfireStartX = 18.0f;
    constexpr float kWildfireStartZ = 30.0f;
    constexpr float kWildfireEndX = 30.0f;
    constexpr float kWildfireEndZ = 40.0f;
    constexpr float kWildfireWobble = 1.2f;

    /// @brief 天気の見本（CycleWeather。P）の値: 雨の風（m/秒）、霧（濃さ、基準の高さ、上への落ち方）、雨雲の下の円（カメラからのずれ、半径、縁の幅）。
    constexpr float kDemoWeatherWind = 2.0f;
    constexpr float kDemoWeatherFogDensity = 0.03f;
    constexpr float kDemoWeatherFogBaseHeight = -2.0f;
    constexpr float kDemoWeatherFogFalloff = 0.15f;
    constexpr Engine::Vector3 kDemoWeatherAreaOffset(6.0f, 0.0f, 8.0f);
    constexpr float kDemoWeatherAreaRadius = 7.0f;
    constexpr float kDemoWeatherAreaEdge = 2.0f;
    /// @brief 雷雨の段（CycleWeather の段 5。天気の見た目の w4）: 雷までの距離（m）、雷の間（秒）、雷の地面の高さ（m）。
    constexpr std::size_t kDemoWeatherThunderstormStage = 5;
    constexpr float kDemoLightningMinDistance = 60.0f;
    constexpr float kDemoLightningMaxDistance = 120.0f;
    constexpr float kDemoLightningMinInterval = 4.0f;
    constexpr float kDemoLightningMaxInterval = 8.0f;
    constexpr float kDemoLightningGroundHeight = 0.0f;

    /// @brief 川霧の箱を置く小川の区間（kTerrainSampleStream の点の番号の組。上流の淵の前、滝の淵、下流。天気の見た目の w3）。
    constexpr std::array<std::array<std::size_t, 2>, 3> kStreamFogSegments{ { { 1, 2 }, { 3, 4 }, { 5, 6 } } };
    /// @brief 川霧の箱の、水面の幅に足す横の余り・区間の長さに足す余り・高さ（メートル）と、地面からの箱の中心の高さ。
    constexpr float kStreamFogSideMargin = 8.0f;
    constexpr float kStreamFogLengthMargin = 4.0f;
    constexpr float kStreamFogHeight = 3.0f;
    constexpr float kStreamFogCenterAboveGround = 1.0f;
    /// @brief 川霧の濃さ（1/m）・縁のやわらかさ・上への落ち方（1/m）。
    constexpr float kStreamFogDensity = 0.12f;
    constexpr float kStreamFogEdgeSoftness = 0.7f;
    constexpr float kStreamFogHeightFalloff = 0.8f;

    /// @brief 小川の水位は、線の上の点の元の高さにこの値を足した高さ（メートル。元の地面より下）。下流へ上がらないように、上流の水位で抑える。
    constexpr float kTerrainSampleStreamLevelOffset = -0.5f;
    /// @brief 落ち込みの落差（メートル。滝の印の点の水位から、次の点の水位まで）。
    constexpr float kTerrainSampleStreamFallDrop = 0.9f;
    /// @brief 制御点を通る曲線を折れ線にする間隔（メートル）。
    constexpr float kTerrainSampleStreamSpacing = 1.0f;
    /// @brief 小川の水面がかかる塊の、LOD の段の上限（粗い段では、溝に点が当たらずに埋まるため）。
    constexpr std::uint32_t kTerrainSampleStreamMaxLod = 1;

    /// @brief 草木の見本（9e2n の b②。VegetationComponent）。地形の見本の上に、石と低木を決まりで散らす（TryScatterVegetation）。地形の見本の子に置くので、
    ///        ToggleTerrainSample（J）で一緒に出る・消える。描くのは VegetationPass（視点ごとに GPU でカリングして ExecuteIndirect）。
    ///        石: 手続きの岩の形（Engine::TryGenerateRockGeometry。凹凸と割れ面と平らな底）の変種 8 つ × LOD 3 段（kVegetationRockLodDistances で替わる）。
    ///        小川の水際の近くに、地面の傾きに沿わせて、少し埋め、足元の低い所に合わせて沈めて置く（9e2n の続きの岩 R1）。
    ///        低木: つぶした球 1 つ（変種 1、LOD 1 段）。水際から離れた、ゆるい斜面に、群れにして、まっすぐ立てて置く。kVegetationBushMaxDistance より遠い物は描かない。
    /// @brief 石の変種ごとの大きさ（軸ごとの半径。m）。形の種は kVegetationRockSeedBase + 変種の番号、切り口の数は 2〜4 を順に回す。
    constexpr std::array<Engine::Vector3, 8> kVegetationRockRadii{ Engine::Vector3(0.55f, 0.32f, 0.42f), Engine::Vector3(0.38f, 0.40f, 0.36f),
        Engine::Vector3(0.62f, 0.22f, 0.50f), Engine::Vector3(0.48f, 0.30f, 0.55f), Engine::Vector3(0.42f, 0.34f, 0.40f), Engine::Vector3(0.70f, 0.28f, 0.45f),
        Engine::Vector3(0.35f, 0.26f, 0.32f), Engine::Vector3(0.58f, 0.38f, 0.52f) };
    constexpr std::uint32_t kVegetationRockSeedBase = 101;
    /// @brief 石の足元の半径（m。大きさの倍率を掛ける。足元の低い所に合わせて沈める。VegetationScatterRule::m_footprintRadius）。
    constexpr float kVegetationRockFootprintRadius = 0.45f;
    /// @brief 石の段を下げる距離（m。段 0→1、1→2）。読み込んだときの視点から見える石は、カメラからおよそ 20〜70 m なので、細かい段は近づいたときだけ、遠くはいちばん粗い段にする。
    constexpr std::array<float, Engine::kRockLodCount - 1> kVegetationRockLodDistances{ 15.0f, 40.0f };
    constexpr Engine::Vector4 kVegetationRockColor(1.0f, 1.0f, 1.0f, 1.0f); // 岩肌の絵の色のまま（岩 R2。地形の岩の層と同じ）
    constexpr float kVegetationRockRoughness = 0.9f;
    /// @brief 石の岩肌（岩 R2）: 三平面で貼る絵 1 枚ぶんの大きさ（m）、苔の量、濡れの帯の幅（m）。
    constexpr float kVegetationRockTileSize = 1.2f;
    constexpr float kVegetationRockMossAmount = 0.85f;
    constexpr float kVegetationRockWetFade = 0.3f;
    constexpr Engine::Vector3 kVegetationBushRadii(0.55f, 0.45f, 0.55f);
    constexpr std::uint32_t kVegetationBushSegments = 12;
    constexpr float kVegetationBushMaxDistance = 45.0f;
    constexpr Engine::Vector4 kVegetationBushColor(0.18f, 0.34f, 0.13f, 1.0f);
    constexpr float kVegetationBushRoughness = 0.85f;
    /// @brief 草木の見本の、水際からの距離を測る範囲（メートル。散らす決まりの距離の範囲より広く取る）。
    constexpr float kVegetationShoreRange = 8.0f;

    /// @brief 半径 1 の球を、軸ごとの半径 radii につぶした形の Mesh を作る（中心は原点。法線は、つぶした面に合わせて作り直す）。
    /// @return 作れなければ nullptr（Error は作る所が出す）
    [[nodiscard]] std::shared_ptr<Engine::Mesh> CreateEllipsoidMesh(Engine::GraphicsDevice& device, const Engine::Vector3& radii, std::uint32_t segments) {
        std::optional<Engine::MeshGeometry> geometry = Engine::TryBuildSphereGeometry(1.0f, segments);
        if (!geometry) {
            return nullptr;
        }
        for (Engine::VertexPositionNormalTexture& vertex : geometry->m_vertices) {
            // 長さ 1 の点 p を軸ごとに伸ばした面の法線は、p ÷ 半径（軸ごと）の向き
            const Engine::Vector3 unit = vertex.m_position;
            vertex.m_position = unit.Scale(radii);
            vertex.m_normal = Engine::Vector3(unit.x / radii.x, unit.y / radii.y, unit.z / radii.z).Normalized();
        }
        auto mesh = std::make_shared<Engine::Mesh>();
        if (!mesh->Create(device, geometry->m_vertices, geometry->m_indices)) {
            return nullptr;
        }
        return mesh;
    }

    /// @brief 草木の見本の石の変種の形の決め（大きさは kVegetationRockRadii、種は変種ごと、切り口は 2〜4 を順に回す。凹凸と底は既定）。
    [[nodiscard]] Engine::RockShapeDesc MakeVegetationRockShape(std::size_t variant) {
        Engine::RockShapeDesc desc;
        desc.m_seed = kVegetationRockSeedBase + static_cast<std::uint32_t>(variant);
        desc.m_size = kVegetationRockRadii[variant];
        desc.m_cutCount = 2 + static_cast<std::uint32_t>(variant % 3);
        return desc;
    }

    /// @brief 岩の形の Mesh を作る（Engine::TryGenerateRockGeometry の段 lod）。
    /// @return 作れなければ nullptr（Error は作る所が出す）
    [[nodiscard]] std::shared_ptr<Engine::Mesh> CreateRockMesh(Engine::GraphicsDevice& device, const Engine::RockShapeDesc& desc, std::uint32_t lod) {
        const std::optional<Engine::MeshGeometry> geometry = Engine::TryGenerateRockGeometry(desc, lod);
        if (!geometry) {
            return nullptr;
        }
        auto mesh = std::make_shared<Engine::Mesh>();
        if (!mesh->Create(device, geometry->m_vertices, geometry->m_indices)) {
            return nullptr;
        }
        return mesh;
    }

    /// @brief 草木の見本の石を散らす決まり（小川の水際の両側 4 m までに、傾きに沿わせて、少し埋めて置く）。
    [[nodiscard]] Engine::VegetationScatterRule MakeVegetationRockRule() {
        Engine::VegetationScatterRule rule;
        rule.m_density = 0.6f;
        rule.m_maxSlopeDegrees = 50.0f;
        rule.m_minShoreDistance = -0.4f; // 水の中の浅い所にも少し置く
        rule.m_maxShoreDistance = 4.0f;
        rule.m_edgeFalloff = 0.8f;
        rule.m_minScale = 0.35f;
        rule.m_maxScale = 1.0f;
        rule.m_sinkDepth = 0.1f;
        rule.m_footprintRadius = kVegetationRockFootprintRadius;
        rule.m_groundAlignment = 1.0f;
        rule.m_variantCount = static_cast<std::uint32_t>(kVegetationRockRadii.size());
        rule.m_seed = 11;
        return rule;
    }

    /// @brief 草木の見本の低木を散らす決まり（水際から 1.5 m より離れた、傾き 28 度までの斜面に、10 m くらいの群れで、まっすぐ立てて置く）。
    [[nodiscard]] Engine::VegetationScatterRule MakeVegetationBushRule() {
        Engine::VegetationScatterRule rule;
        rule.m_density = 0.35f;
        rule.m_maxSlopeDegrees = 28.0f;
        rule.m_minShoreDistance = 1.5f;
        rule.m_clusterScale = 10.0f;
        rule.m_clusterStrength = 0.8f;
        rule.m_minScale = 0.6f;
        rule.m_maxScale = 1.5f;
        rule.m_sinkDepth = 0.15f;
        rule.m_seed = 23;
        return rule;
    }

    // 画面の 2D の UI の見本（CreateUiDemo）。値は基準の解像度（Scene の UI の設定の既定の 1280 × 720）の画素で、y は上向き
    /// @brief 下の端に横いっぱいに伸びる帯の高さと色（黒の半透明）。
    constexpr float kUiBottomBarHeight = 88.0f;
    constexpr Engine::Vector4 kUiBottomBarColor(0.0f, 0.0f, 0.0f, 0.35f);
    /// @brief 帯の上の真ん中のボタンの、下の端からの位置、大きさ、色と、押している間の明るい色。
    constexpr Engine::Vector2 kUiButtonPosition(0.0f, 16.0f);
    constexpr Engine::Vector2 kUiButtonSize(240.0f, 56.0f);
    constexpr Engine::Vector4 kUiButtonColor(0.2f, 0.45f, 0.85f, 0.9f);
    constexpr Engine::Vector4 kUiButtonPressedColor(0.45f, 0.7f, 1.0f, 0.95f);
    /// @brief 左上の板（字を載せる所）の、左上の隅からの位置、大きさ、色（暗い半透明）。
    constexpr Engine::Vector2 kUiPanelPosition(16.0f, -16.0f);
    constexpr Engine::Vector2 kUiPanelSize(320.0f, 96.0f);
    constexpr Engine::Vector4 kUiPanelColor(0.05f, 0.06f, 0.08f, 0.55f);
    /// @brief 右上のアイコンの、右上の隅からの真ん中の位置、Checker.png のどこを描くか（左上の暗いマスを含む 4 分の 1）、回す角度（度。左回り）。
    constexpr Engine::Vector2 kUiIconPosition(-96.0f, -96.0f);
    constexpr Engine::Vector4 kUiIconUvRect(0.0f, 0.0f, 0.5f, 0.5f);
    constexpr float kUiIconRotationDegrees = 15.0f;
    /// @brief 上の真ん中の題名の、上の端からの位置、四角の大きさ、字の大きさ、黒の縁取りの太さ。
    constexpr Engine::Vector2 kUiTitlePosition(0.0f, -20.0f);
    constexpr Engine::Vector2 kUiTitleSize(800.0f, 56.0f);
    constexpr float kUiTitleFontSize = 40.0f;
    constexpr float kUiTitleOutlineWidth = 3.0f;
    /// @brief ボタンの字の大きさ。
    constexpr float kUiButtonFontSize = 24.0f;
    /// @brief 板の字の、板の内側の余白と字の大きさ。文は、禁則が無ければ 2 行目の頭が「、」になる長さにしてある（禁則で「で、」から始まる）。
    constexpr float kUiPanelTextMargin = 12.0f;
    constexpr float kUiPanelFontSize = 20.0f;

    // UI の 9 スライスと入れ子の見本（CreateUiSamples。9e4b）。値は基準の解像度の画素で、y は上向き
    /// @brief 最初から見本を出すか（既定 false で、既定の絵を変えない。操作 ToggleUiSamples（U）で出す・消す）。
    constexpr bool kUiSamplesStartActive = false;
    /// @brief 枠の絵（自作。48 × 48 の角の丸い枠）と、その 9 スライスの枠の幅（テクスチャの画素。左・上・右・下とも同じ）。
    constexpr std::string_view kUiFrameTexturePath = "Textures/Ui/PanelFrame.png";
    constexpr float kUiFrameBorder = 16.0f;
    /// @brief パネルの、右の真ん中からの位置、大きさ、色（枠の白と塗りの灰色に掛ける）。
    constexpr Engine::Vector2 kUiSamplePanelPosition(-24.0f, -40.0f);
    constexpr Engine::Vector2 kUiSamplePanelSize(360.0f, 280.0f);
    constexpr Engine::Vector4 kUiSamplePanelColor(0.55f, 0.7f, 0.95f, 0.95f);
    /// @brief パネルの題名の、上の端からの位置、左右の余白（大きさの差）、高さ、字の大きさ。
    constexpr float kUiSampleTitleTop = -12.0f;
    constexpr float kUiSampleTitleInset = 32.0f;
    constexpr float kUiSampleTitleHeight = 32.0f;
    constexpr float kUiSampleTitleFontSize = 22.0f;
    /// @brief 回る四角の、パネルの中の置き場（アンカーの点）、大きさ、色、枠の倍率、1 秒に回る回数、薄くなって戻る周期（秒）、一番薄い透明度、字の大きさ。
    /// @note  回っても題名とボタンに重ならない置き場（対角の半分は約 76。真ん中はパネルの下から 153 で、77〜229 の間で回る。題名の四角は下から 236〜268、
    ///        ボタンは 18〜70）。
    constexpr Engine::Vector2 kUiSpinnerAnchor(0.5f, 153.0f / 280.0f);
    constexpr Engine::Vector2 kUiSpinnerSize(140.0f, 60.0f);
    constexpr Engine::Vector4 kUiSpinnerColor(0.5f, 0.95f, 0.65f, 1.0f);
    constexpr float kUiSpinnerBorderScale = 0.75f;
    constexpr float kUiSpinnerTurnsPerSecond = 0.1f;
    constexpr float kUiSpinnerFadePeriodSeconds = 4.0f;
    constexpr float kUiSpinnerMinGroupAlpha = 0.15f;
    constexpr float kUiSpinnerFontSize = 20.0f;
    /// @brief ボタンの、パネルの下の真ん中からの位置、大きさ、色、押している間の色、枠の倍率、字の大きさ。
    constexpr Engine::Vector2 kUiSampleButtonPosition(0.0f, 18.0f);
    constexpr Engine::Vector2 kUiSampleButtonSize(220.0f, 52.0f);
    constexpr Engine::Vector4 kUiSampleButtonColor(1.0f, 0.68f, 0.3f, 1.0f);
    constexpr Engine::Vector4 kUiSampleButtonPressedColor(1.0f, 0.85f, 0.55f, 1.0f);
    constexpr float kUiSampleButtonBorderScale = 0.75f;
    constexpr float kUiSampleButtonFontSize = 20.0f;

    /// @brief 形の見本の大きさ（球の半径、円柱の半径と高さ、トーラスの輪と管の半径）。
    constexpr float kSampleSphereRadius = 0.25f;
    constexpr float kSampleCylinderRadius = 0.2f;
    constexpr float kSampleCylinderHeight = 0.5f;
    constexpr float kSampleTorusMajorRadius = 0.25f;
    constexpr float kSampleTorusMinorRadius = 0.08f;

    /// @brief 形の見本の位置（どれも地面の面 y = -2.75 の上に置く）。
    /// @note  人形と右の床の間の、カプセルの下の空いている所に、左から球、トーラス、円柱の順に並べる（背の低いトーラスを、カプセルの下の端の真下に置く）。
    ///        読み込んだときの視点で、手前の球の並びより上（z を 0.45 まで奥にして、手前の球に下の方が隠れないようにする。真ん中のトーラスは、真ん中の
    ///        Toon の球の輪郭線の後ろに入らないように 0.65 にする）、カプセルの下の端より下に見え、
    ///        Debug 構成でも、左の階層の窓と右のインスペクターの窓に隠れない。投げる立方体の道と、右の床の下（x 1.3 から）から離れている。
    ///        子の立方体は、回る道の手前の側で見本の上を通るので、そのときだけ重なって見えることがある。円柱は親の立方体の影に入るので、
    ///        トゥーンの暗い端の色に見える（Toon の影の見え方）。
    constexpr Engine::Vector3 kSampleSpherePosition(-0.8f, -2.75f + kSampleSphereRadius, 0.45f);
    constexpr Engine::Vector3 kSampleTorusPosition(0.0f, -2.75f + kSampleTorusMinorRadius, 0.65f);
    constexpr Engine::Vector3 kSampleCylinderPosition(0.8f, -2.75f + kSampleCylinderHeight * 0.5f, 0.45f);

    /// @brief 形の見本の色と、円柱の輪郭線の色と太さ、トーラスを回す速さ（1 秒あたりの度）。
    constexpr Engine::Vector4 kSampleSphereColor(0.6f, 0.85f, 1.0f, 1.0f);
    constexpr Engine::Vector4 kSampleCylinderColor(1.0f, 0.85f, 0.4f, 1.0f);
    constexpr Engine::Vector4 kSampleCylinderOutlineColor(0.05f, 0.04f, 0.04f, 1.0f);
    constexpr float kSampleCylinderOutlineSize = 1.5f;
    constexpr Engine::Vector4 kSampleTorusColor(0.95f, 0.65f, 0.9f, 1.0f);
    constexpr float kSampleTorusSpinDegrees = 30.0f;

    /// @brief 人形のコードのポーズ: 左腕を上げる角度（Z の周りの度。このフレームワークの軸では、左腕（-X の側）を上げるのは負の角度。
    ///        MMD の Z +60 度に当たる）と、右ひざを曲げる角度（X の周りの度。正の角度で、すねが後ろ（-Z）へ曲がる。右ひざD が付与でついてくる）。
    constexpr float kPmxDollLeftArmRaiseDegrees = -60.0f;
    constexpr float kPmxDollRightKneeBendDegrees = 60.0f;

    /// @brief 人形の BoneSwing の 1 往復の秒数。
    constexpr float kPmxDollSwingPeriod = 2.0f;

    /// @brief 人形の BoneSwing の振れ幅（片側の度）: 右腕は Z の周り（上下に振る）、頭は Y の周り（左右に回す）、左足は X の周り（前後に振る。
    ///        左足D が付与でついてくる）。
    constexpr float kPmxDollRightArmSwingDegrees = 30.0f;
    constexpr float kPmxDollHeadSwingDegrees = 30.0f;
    constexpr float kPmxDollLeftLegSwingDegrees = 25.0f;

    /// @brief 粒の見本の位置（火花と煙の出す所）。回る親の立方体の上の奥の、格子の立方体とガラスの組の間の空いている所に置く
    ///        （煙が昇っても、ガラスの組と重ならない）。
    constexpr Engine::Vector3 kSparksPosition(-0.6f, 1.0f, 2.5f);
    constexpr Engine::Vector3 kSmokePosition(0.6f, 0.8f, 2.5f);

    /// @brief 火花の色（始めも終わりも橙。終わりは A 0）。加算なので、粒が重なる所は白に近くなる。
    ///        G を 0.3 前後に抑えるのは、明るい背景の上で 1 粒の G が 1 を超えて白く切れないようにするため。B を 0 にし、終わりを赤に
    ///        しないのは、背景（空の地面の色）の青みで薄くなった粒が桃色に見えないようにするため（ブルームの後の、火花に寄った絵で決めた）。
    constexpr Engine::Vector4 kSparksStartColor(1.0f, 0.3f, 0.0f, 0.8f);
    constexpr Engine::Vector4 kSparksEndColor(1.0f, 0.35f, 0.0f, 0.0f);

    /// @brief 煙の色（灰色の A 0.5 から A 0 へ）。
    constexpr Engine::Vector4 kSmokeStartColor(0.3f, 0.3f, 0.33f, 0.5f);
    constexpr Engine::Vector4 kSmokeEndColor(0.45f, 0.45f, 0.48f, 0.0f);

#if ENGINE_DEBUG_TOOLS
    /// @brief 右の床の上の面に積む格子の幅、分ける数、色（Update から積んだ線も、そのフレームに描かれることの確認）。
    constexpr float kGridSize = 2.0f;
    constexpr int kGridDivisionCount = 4;
    constexpr Engine::Vector4 kGridColor(1.0f, 1.0f, 1.0f, 1.0f);
#endif

    /// @brief box を元の位置に戻し、止めてから落とし直す。
    void DropStackBox(Engine::GameObject& box, const Engine::Vector3& position) {
        box.GetTransform().SetWorldPosition(position);
        box.GetComponent<Engine::Rigidbody>().SetVelocity(Engine::Vector3::Zero());
    }

    /// @brief cube を投げ始めの位置に戻し、投げ上げる速度を与える。
    void ThrowCube(Engine::GameObject& cube) {
        cube.GetTransform().SetWorldPosition(kThrowStartPosition);
        cube.GetComponent<Engine::Rigidbody>().SetVelocity(kThrowVelocity);
    }

    /// @brief セーブの見本（操作 SaveDemo（F6）で保存、LoadDemo（F7）で読み込み）の name と format と版（SaveStore。README の「セーブとロード」）。
    constexpr std::string_view kDemoSaveName = "demo_save";
    constexpr std::string_view kDemoSaveFormat = "demo_save";
    constexpr int kDemoSaveVersion = 1;

    /// @brief 操作 LoadDemo（F7）で読む値の範囲（読んだ値をそのまま当てて、物理の計算が溢れないように）。
    constexpr float kDemoSaveMaxCoordinate = 1.0e6f;

    /// @brief Vector3 を JSON の数の配列 [x, y, z] にする（セーブの見本。要るようになったら Utility に上げる）。
    [[nodiscard]] Engine::JsonValue ToJsonArray(const Engine::Vector3& value) {
        Engine::JsonValue array = Engine::JsonValue::MakeArray();
        array.Add(value.x).Add(value.y).Add(value.z);
        return array;
    }

    /// @brief Quaternion を JSON の数の配列 [x, y, z, w] にする。
    [[nodiscard]] Engine::JsonValue ToJsonArray(const Engine::Quaternion& value) {
        Engine::JsonValue array = Engine::JsonValue::MakeArray();
        array.Add(value.x).Add(value.y).Add(value.z).Add(value.w);
        return array;
    }

    /// @brief JSON の数の配列を float の並びに読む（配列でない、数が合わない、数でない、float で有限でない、大きさが kDemoSaveMaxCoordinate を超えれば false）。
    [[nodiscard]] bool TryReadFloats(const Engine::JsonValue* value, std::span<float> out) {
        if (value == nullptr || !value->IsArray() || value->GetSize() != out.size()) {
            return false;
        }
        for (std::size_t i = 0; i < out.size(); ++i) {
            const Engine::JsonValue* element = value->At(i);
            if (element == nullptr || !element->IsNumber()) {
                return false;
            }
            out[i] = static_cast<float>(element->GetNumber());
            if (!std::isfinite(out[i]) || std::fabs(out[i]) > kDemoSaveMaxCoordinate) {
                return false;
            }
        }
        return true;
    }

    /// @brief JSON の [x, y, z] を Vector3 にする（読めなければ std::nullopt）。
    [[nodiscard]] std::optional<Engine::Vector3> TryReadVector3(const Engine::JsonValue* value) {
        std::array<float, 3> values{};
        if (!TryReadFloats(value, values)) {
            return std::nullopt;
        }
        return Engine::Vector3(values[0], values[1], values[2]);
    }

    /// @brief JSON の [x, y, z, w] を長さ 1 の Quaternion にする（読めないか、長さがほぼ 0 なら std::nullopt）。
    [[nodiscard]] std::optional<Engine::Quaternion> TryReadQuaternion(const Engine::JsonValue* value) {
        std::array<float, 4> values{};
        if (!TryReadFloats(value, values)) {
            return std::nullopt;
        }
        const float lengthSquared = values[0] * values[0] + values[1] * values[1] + values[2] * values[2] + values[3] * values[3];
        if (!std::isfinite(lengthSquared) || lengthSquared <= Engine::Math::kEpsilon) {
            return std::nullopt;
        }
        return Engine::Quaternion(values[0], values[1], values[2], values[3]).Normalized();
    }

    /// @brief カメラにブルーム（明るい所を周りへにじませるポストエフェクト）を掛ける。
    void ConfigureBloom(Engine::CameraComponent& camera) {
        camera.SetBloomEnabled(true);
        camera.SetBloomThreshold(kBloomThreshold);
        camera.SetBloomIntensity(kBloomIntensity);
    }

    /// @brief カメラの ポストの値（ブルームの膝、彩度、粒、ガンマ）を、既定（0、1、0、1。起動したときの絵）と見本の間で入れ替える（G キー）。
    void TogglePostEffectSample(Engine::CameraComponent& camera) {
        const bool isDefault = camera.GetBloomSoftKnee() == 0.0f && camera.GetSaturation() == 1.0f && camera.GetFilmGrain() == 0.0f && camera.GetOutputGamma() == 1.0f;
        camera.SetBloomSoftKnee(isDefault ? kSampleBloomSoftKnee : 0.0f);
        camera.SetSaturation(isDefault ? kSampleSaturation : 1.0f);
        camera.SetFilmGrain(isDefault ? kSampleFilmGrain : 0.0f);
        camera.SetOutputGamma(isDefault ? kSampleOutputGamma : 1.0f);
    }

    /// @brief 時刻の見本（操作 CycleTimeOfDay（K）。9e2w の a⑥）の 1 段。角は度で、方位は 0 が +Z（カメラの向き）、90 が +X。
    ///        昼の段は平行光源 = 太陽（空の太陽は平行光源の逆向きのまま）。夜の段は平行光源 = 月にして、空には地平線の下の太陽の向きを渡す。
    struct TimeOfDayStage {
        float m_lightElevation;       ///< 平行光源の元（昼は太陽、夜は月）の高さの角
        float m_lightAzimuth;         ///< 同じ方位の角
        Engine::Vector3 m_lightColor; ///< 平行光源の色（見た目の色）
        float m_lightIntensity;       ///< 平行光源の強さ
        float m_ambientScale;         ///< 環境光の色に掛ける倍率（既定の段の色に対して）
        bool m_isNight;               ///< 夜の段（平行光源を月にし、月を出す）
        float m_sunElevation;         ///< 夜の段の空の太陽の高さの角（地平線の下）
        float m_sunAzimuth;           ///< 夜の段の空の太陽の方位の角
    };

    /// @brief 時刻の見本の朝・昼・夕方・夜（段 1〜4。段 0 は既定（見本の前の値）で、表に持たない）。夕方と朝は、カメラの見る向き（+Z）の左右の低い所に太陽を置く。
    constexpr std::array<TimeOfDayStage, 4> kTimeOfDayStages = { {
        { 20.0f, 60.0f, Engine::Vector3(1.0f, 0.8f, 0.62f), 0.9f, 0.7f, false, 0.0f, 0.0f },    // 朝（10° では暗く星が見えて夕方に近く見えたので 20°。a⑥ の問 2）
        { 60.0f, 200.0f, Engine::Vector3(1.0f, 0.97f, 0.92f), 1.0f, 1.0f, false, 0.0f, 0.0f },  // 昼
        { 3.0f, 315.0f, Engine::Vector3(1.0f, 0.52f, 0.26f), 0.7f, 0.5f, false, 0.0f, 0.0f },   // 夕方
        { 35.0f, 20.0f, Engine::Vector3(0.6f, 0.7f, 1.0f), 0.2f, 0.25f, true, -25.0f, 150.0f }, // 夜（平行光源 = 月）
    } };

    /// @brief 高さの角と方位の角（度）から、その天体へ向かう単位ベクトルを作る（方位 0 が +Z、90 が +X）。
    [[nodiscard]] Engine::Vector3 DirectionFromAngles(float elevationDegrees, float azimuthDegrees) {
        const float elevation = Engine::Math::ToRadians(elevationDegrees);
        const float azimuth = Engine::Math::ToRadians(azimuthDegrees);
        return Engine::Vector3(std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth));
    }

    /// @brief カメラの背景を、光の向きにそろった太陽のある空にする（地面の色は kSkyGroundColor。ほかの値は既定）。空のなだらかな所の 8 ビットの
    ///        縞を消すように、ディザも掛ける（トーンマップと FXAA は掛けない）。
    void ConfigureSky(Engine::GameObject& camera) {
        camera.AddComponent<Engine::SkyComponent>().SetGroundColor(kSkyGroundColor);
        camera.GetComponent<Engine::CameraComponent>().SetDitherEnabled(true);
    }
} // namespace

namespace {
    /// @brief 0〜1 に収めて、端でなめらかにつなぐ段（edge0 で 0、edge1 で 1。edge0 > edge1 なら逆向き）。
    [[nodiscard]] float SmoothStep(float edge0, float edge1, float value) {
        const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    /// @brief 地形の見本の、層の重みと重ね表示を決まりで塗る（1 枡 1 画素。層 0 草、1 土、2 岩、3 砂利）。
    ///        砂利は水の中と水際、岩は急な所、土は水際の帯と草地のまだら、草は残り（先に決めた層が、残りを後の層に渡す）。
    /// @return 絵に書けなければ（Error は書く所が出す）false
    [[nodiscard]] bool PaintTerrainSampleSurface(Engine::TerrainSurfaceMaps& maps, const Engine::TerrainHeightField& field, const Engine::TerrainRiverField& shoreField) {
        const std::uint32_t width = maps.GetWidth();
        const std::uint32_t height = maps.GetHeight();
        const std::uint32_t sampleCountX = field.GetSampleCountX();
        const float cellSize = field.GetCellSize();
        std::vector<Engine::TerrainTexel> weights(static_cast<std::size_t>(width) * height);
        std::vector<Engine::TerrainTexel> overlay(weights.size());
        for (std::uint32_t cellZ = 0; cellZ < height; ++cellZ) {
            for (std::uint32_t cellX = 0; cellX < width; ++cellX) {
                // 枡の真ん中の傾きと、4 つの角の水際までの距離の平均
                const float x = (static_cast<float>(cellX) + 0.5f) * cellSize;
                const float z = (static_cast<float>(cellZ) + 0.5f) * cellSize;
                const Engine::Vector3 normal = field.TryGetNormal(x, z).value_or(Engine::Vector3::Up());
                const std::size_t corner = static_cast<std::size_t>(cellZ) * sampleCountX + cellX;
                const float shore = 0.25f * (shoreField.m_shoreDistances[corner] + shoreField.m_shoreDistances[corner + 1] + shoreField.m_shoreDistances[corner + sampleCountX] +
                                             shoreField.m_shoreDistances[corner + sampleCountX + 1]);
                const float gravel = 1.0f - SmoothStep(0.0f, kTerrainGravelShoreWidth, shore);
                const float rock = SmoothStep(kTerrainRockSlopeStart, kTerrainRockSlopeFull, normal.y);
                const float dirtBand = 1.0f - SmoothStep(kTerrainGravelShoreWidth, kTerrainDirtShoreWidth, shore);
                const float dirtPatch = SmoothStep(kTerrainDirtPatchStart, kTerrainDirtPatchFull, 0.5f + 0.5f * std::sin(x * 0.23f + 1.3f) * std::cos(z * 0.19f - 0.4f));
                float remaining = 1.0f - gravel;
                const float rockWeight = rock * remaining;
                remaining -= rockWeight;
                const float dirtWeight = std::max(dirtBand, dirtPatch) * remaining;
                const float grassWeight = remaining - dirtWeight;
                const auto toByte = [](float weight) { return static_cast<std::uint8_t>(std::lround(std::clamp(weight, 0.0f, 1.0f) * 255.0f)); };
                const std::size_t texel = static_cast<std::size_t>(cellZ) * width + cellX;
                weights[texel] = { toByte(grassWeight), toByte(dirtWeight), toByte(rockWeight), toByte(gravel) };
                // 重ね表示: 丸い印（縁の 1 枡の黄の線だけ。中は塗らない）
                const float distance = std::hypot(static_cast<float>(cellX) + 0.5f - kTerrainOverlayCenterX, static_cast<float>(cellZ) + 0.5f - kTerrainOverlayCenterZ);
                if (distance > kTerrainOverlayRadius - 0.5f && distance <= kTerrainOverlayRadius + 0.5f) {
                    overlay[texel] = kTerrainOverlayRim;
                }
            }
        }
        const Engine::TerrainTexelRect all{ 0, 0, width, height };
        return maps.GetWeightMap(0).Write(all, weights) && maps.GetOverlayMap().Write(all, overlay);
    }
} // namespace

std::optional<DemoMeshes> DemoScene::TryCreateMeshes(Engine::GraphicsDevice& device) {
    DemoMeshes meshes;
    meshes.m_cube = Engine::CreateCubeMesh(device);
    meshes.m_capsule = Engine::CreateCapsuleMesh(device, kCapsuleRadius, kCapsuleHeight);
    meshes.m_plane = Engine::CreatePlaneMesh(device);
    meshes.m_sphere = Engine::CreateSphereMesh(device, kSampleSphereRadius);
    meshes.m_cylinder = Engine::CreateCylinderMesh(device, kSampleCylinderRadius, kSampleCylinderHeight);
    meshes.m_torus = Engine::CreateTorusMesh(device, kSampleTorusMajorRadius, kSampleTorusMinorRadius);
    for (const std::shared_ptr<Engine::Mesh>* mesh : { &meshes.m_cube, &meshes.m_capsule, &meshes.m_plane, &meshes.m_sphere, &meshes.m_cylinder, &meshes.m_torus }) {
        if (*mesh == nullptr) {
            return std::nullopt;
        }
    }
    // 地形の見本（9e2n）: 高さの格子を式で作り、塊ごと・段ごとの Mesh を作る（Error は作る所が出す）
    std::vector<float> heights;
    heights.reserve(static_cast<std::size_t>(kTerrainSampleSampleCount) * kTerrainSampleSampleCount);
    for (std::uint32_t z = 0; z < kTerrainSampleSampleCount; ++z) {
        for (std::uint32_t x = 0; x < kTerrainSampleSampleCount; ++x) {
            heights.push_back(TerrainSampleHeight(static_cast<float>(x) * kTerrainSampleCellSize, static_cast<float>(z) * kTerrainSampleCellSize));
        }
    }
    // 小川（9e2n）: 制御点を通る曲線を折れ線にし、水位を「その点の元の高さより少し下。下流へ上がらない」に置いてから、高さを彫る
    std::vector<Engine::RiverPathPoint> streamControls;
    for (const TerrainSampleStreamPoint& control : kTerrainSampleStream) {
        Engine::RiverPathPoint point;
        point.m_position = Engine::Vector3(control.m_x, 0.0f, control.m_z);
        point.m_width = control.m_width;
        point.m_depth = control.m_depth;
        point.m_bankWidth = control.m_bankWidth;
        point.m_isWaterfall = control.m_isWaterfall;
        streamControls.push_back(point);
    }
    std::vector<Engine::RiverPathPoint> streamPoints = Engine::SubdivideRiverPathPoints(streamControls, kTerrainSampleStreamSpacing);
    for (std::size_t index = 0; index < streamPoints.size(); ++index) {
        Engine::Vector3& position = streamPoints[index].m_position;
        position.y = TerrainSampleHeight(position.x, position.z) + kTerrainSampleStreamLevelOffset;
        if (index > 0) {
            const float drop = streamPoints[index - 1].m_isWaterfall ? kTerrainSampleStreamFallDrop : 0.0f;
            position.y = std::min(position.y, streamPoints[index - 1].m_position.y - drop);
        }
    }
    // 石の「下を濡らす」高さ（岩 R2）: 水面のいちばん低い所（小川は下りなので、上流の水際の石は濡れない。見本の簡易な形）
    meshes.m_streamLowestWaterLevel = std::ranges::min(streamPoints, {}, [](const Engine::RiverPathPoint& point) { return point.m_position.y; }).m_position.y;
    const std::optional<Engine::RiverPath> stream = Engine::RiverPath::TryCreate(std::move(streamPoints));
    if (!stream) {
        return std::nullopt;
    }
    const std::span<const Engine::RiverPath> streams(&*stream, 1);
    // 小川の滝（9e2w の c⑤）: 川の線の滝の印から、落ち口と滝つぼを作る（地形のローカル）
    meshes.m_streamWaterfalls = Engine::MakeWaterfallsFromRivers(streams);
    if (!Engine::TryCarveTerrainRivers(heights, kTerrainSampleSampleCount, kTerrainSampleSampleCount, kTerrainSampleCellSize, streams)) {
        return std::nullopt;
    }
    // 小川の水面がかかる塊は、粗い段で溝が埋まらないように、段の上限を置く（CreateTerrainSample が TerrainComponent に渡す）
    const std::optional<Engine::TerrainRiverField> streamField =
        Engine::TryComputeTerrainRiverField(kTerrainSampleSampleCount, kTerrainSampleSampleCount, kTerrainSampleCellSize, streams, 0.0f);
    if (!streamField) {
        return std::nullopt;
    }
    meshes.m_terrainChunkMaxLods = Engine::ComputeTerrainRiverChunkMaxLods(*streamField, 0.0f, kTerrainSampleStreamMaxLod);
    // 小川の水面（9e2w の c⑧）: 彫った後の高さを川床にして、地形の見本と同じ点の格子で、川の線から水の点を作る（地形のローカル）
    Engine::WaterGridDesc streamGrid;
    streamGrid.m_cellSize = kTerrainSampleCellSize;
    streamGrid.m_width = kTerrainSampleSampleCount;
    streamGrid.m_height = kTerrainSampleSampleCount;
    meshes.m_streamWaterSamples = Engine::MakeWaterSamplesFromRivers(streamGrid, streams, [&heights](float x, float z) {
        const auto column = static_cast<std::size_t>(std::lround(x / kTerrainSampleCellSize));
        const auto row = static_cast<std::size_t>(std::lround(z / kTerrainSampleCellSize));
        return heights[row * kTerrainSampleSampleCount + column];
    });
    std::optional<Engine::TerrainHeightField> field =
        Engine::TerrainHeightField::TryCreate(std::move(heights), kTerrainSampleSampleCount, kTerrainSampleSampleCount, kTerrainSampleCellSize);
    if (!field) {
        return std::nullopt;
    }
    std::optional<Engine::TerrainMeshSet> terrainMeshes = Engine::TryCreateTerrainMeshSet(device, *field);
    if (!terrainMeshes) {
        return std::nullopt;
    }
    meshes.m_terrainField = std::make_shared<const Engine::TerrainHeightField>(std::move(*field));
    meshes.m_terrainMeshes = std::make_shared<const Engine::TerrainMeshSet>(std::move(*terrainMeshes));
    // 草木の見本（9e2n の b②）: 石（手続きの岩。変種 8 × LOD 3。変種 × LOD の数 + LOD の順）と低木の形を作り、地形の見本の上に決まりで散らす（置き場所は地形のローカル。
    // Error は作る所が出す）
    for (std::size_t variant = 0; variant < kVegetationRockRadii.size(); ++variant) {
        for (std::uint32_t lod = 0; lod < Engine::kRockLodCount; ++lod) {
            if (meshes.m_vegetationRockMeshes.emplace_back(CreateRockMesh(device, MakeVegetationRockShape(variant), lod)) == nullptr) {
                return std::nullopt;
            }
        }
    }
    meshes.m_vegetationBushMesh = CreateEllipsoidMesh(device, kVegetationBushRadii, kVegetationBushSegments);
    if (meshes.m_vegetationBushMesh == nullptr) {
        return std::nullopt;
    }
    const std::optional<Engine::TerrainRiverField> shoreField =
        Engine::TryComputeTerrainRiverField(kTerrainSampleSampleCount, kTerrainSampleSampleCount, kTerrainSampleCellSize, streams, kVegetationShoreRange);
    if (!shoreField) {
        return std::nullopt;
    }
    std::optional<std::vector<Engine::VegetationInstance>> rocks = Engine::TryScatterVegetation(*meshes.m_terrainField, &*shoreField, MakeVegetationRockRule());
    std::optional<std::vector<Engine::VegetationInstance>> bushes = Engine::TryScatterVegetation(*meshes.m_terrainField, &*shoreField, MakeVegetationBushRule());
    if (!rocks || !bushes) {
        return std::nullopt;
    }
    meshes.m_vegetationRocks = std::move(*rocks);
    meshes.m_vegetationBushes = std::move(*bushes);
    // 地形の見本の、層の重みと重ね表示の絵（9e2n の a②。1 枡 1 画素）。作ってから決まりで塗る（塗った所は、見本を出した最初のフレームに、待たずに GPU へ写る）
    auto surfaceMaps = std::make_shared<Engine::TerrainSurfaceMaps>();
    if (!surfaceMaps->Create(device, kTerrainSampleSampleCount - 1, kTerrainSampleSampleCount - 1) ||
        !PaintTerrainSampleSurface(*surfaceMaps, *meshes.m_terrainField, *shoreField)) {
        return std::nullopt;
    }
    meshes.m_terrainSurfaceMaps = std::move(surfaceMaps);
    return meshes;
}

std::vector<Engine::AssetRequest> DemoScene::CollectPreloadRequests() {
    // OnLoad の Load* と同じパス（同じ定数）。Model は形と材質のテクスチャ（Marker と ToonBall は .mtl も、glTF の箱は .glb に埋め込まれた画像も）を読み、
    // Material は OnLoad の LoadModel が作る（glTF と PBR の見本は既定では止めておくが、OnLoad で読むので頼む。PBR の見本のデータの絵は、OnLoad と同じ色の空間で頼む）
    return {
        { Engine::AssetRequestKind::Texture, kCheckerTexturePath },
        { Engine::AssetRequestKind::Texture, kLatticeTexturePath },
        { Engine::AssetRequestKind::Texture, kToonRampTexturePath },
        { Engine::AssetRequestKind::Texture, kSphereRimTexturePath },
        { Engine::AssetRequestKind::Texture, kSphereSoftTexturePath },
        { Engine::AssetRequestKind::Texture, kPbrBumpNormalTexturePath, Engine::TextureColorSpace::Data },
        { Engine::AssetRequestKind::Texture, kPbrBumpMetallicRoughnessTexturePath, Engine::TextureColorSpace::Data },
        { Engine::AssetRequestKind::Texture, kPbrBumpOcclusionTexturePath, Engine::TextureColorSpace::Data },
        { Engine::AssetRequestKind::Texture, kTerrainGrassBaseColorPath },
        { Engine::AssetRequestKind::Texture, kTerrainGrassSurfacePath, Engine::TextureColorSpace::Data },
        { Engine::AssetRequestKind::Texture, kTerrainRockBaseColorPath },
        { Engine::AssetRequestKind::Texture, kTerrainRockNormalPath, Engine::TextureColorSpace::Data },
        { Engine::AssetRequestKind::Texture, kTerrainRockSurfacePath, Engine::TextureColorSpace::Data },
        { Engine::AssetRequestKind::Texture, kTerrainGravelBaseColorPath },
        { Engine::AssetRequestKind::Texture, kTerrainGravelSurfacePath, Engine::TextureColorSpace::Data },
        { Engine::AssetRequestKind::Texture, kPbrEmissiveTexturePath },
        { Engine::AssetRequestKind::Model, kMarkerModelPath },
        { Engine::AssetRequestKind::Model, kToonBallModelPath },
        { Engine::AssetRequestKind::Model, kPmxBallModelPath },
        { Engine::AssetRequestKind::Model, kPmxDollModelPath },
        { Engine::AssetRequestKind::Model, kGltfCrateModelPath },
        { Engine::AssetRequestKind::Model, kGltfPairModelPath },
        { Engine::AssetRequestKind::Model, kGltfPbrModelPath },
        { Engine::AssetRequestKind::Motion, kPmxDollMotionPath },
        { Engine::AssetRequestKind::Sound, kDemoBgmPath },
        { Engine::AssetRequestKind::Sound, kDemoHumPath },
        { Engine::AssetRequestKind::Sound, kDemoBeepPath },
    };
}

DemoScene::DemoScene(DemoMeshes meshes, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader, std::shared_ptr<Engine::Shader> pbrShader,
    const SceneFlow& flow, bool shouldFadeIn)
    : m_meshes(std::move(meshes)), m_litShader(std::move(litShader)), m_toonShader(std::move(toonShader)), m_pbrShader(std::move(pbrShader)), m_flow(&flow), m_shouldFadeIn(shouldFadeIn) {}

DemoScene::~DemoScene() = default;

#if ENGINE_DEBUG_TOOLS
std::unique_ptr<Engine::Scene> DemoScene::CreateFreshCopy() const { return m_flow->CreateDemo(false); }
#endif

void DemoScene::OnLoad() {
    // 操作の持ち手（GameMain::RegisterInputActions が登録した名前で引く。名前は GameActions.h）
    const Engine::InputActions& actions = GetServices().GetInputActions();
    m_beepAction = GameActions::Find(actions, GameActions::kBeep);
    m_togglePostAction = GameActions::Find(actions, GameActions::kTogglePost);
    m_toggleAmbientOcclusionAction = GameActions::Find(actions, GameActions::kToggleAmbientOcclusion);
    m_toggleDissolveAction = GameActions::Find(actions, GameActions::kToggleDissolve);
    m_toggleGltfSamplesAction = GameActions::Find(actions, GameActions::kToggleGltfSamples);
    m_togglePbrSamplesAction = GameActions::Find(actions, GameActions::kTogglePbrSamples);
    m_toggleEnvironmentLightingAction = GameActions::Find(actions, GameActions::kToggleEnvironmentLighting);
    m_toggleComputeSamplesAction = GameActions::Find(actions, GameActions::kToggleComputeSamples);
    m_toggleTerrainSampleAction = GameActions::Find(actions, GameActions::kToggleTerrainSample);
    m_toggleUiSamplesAction = GameActions::Find(actions, GameActions::kToggleUiSamples);
    m_toggleManyLightsAction = GameActions::Find(actions, GameActions::kToggleManyLights);
    m_cycleTimeOfDayAction = GameActions::Find(actions, GameActions::kCycleTimeOfDay);
    m_toggleDarkRoomAction = GameActions::Find(actions, GameActions::kToggleDarkRoom);
    m_cycleCloudsAction = GameActions::Find(actions, GameActions::kCycleClouds);
    m_cycleWeatherAction = GameActions::Find(actions, GameActions::kCycleWeather);
    m_saveDemoAction = GameActions::Find(actions, GameActions::kSaveDemo);
    m_loadDemoAction = GameActions::Find(actions, GameActions::kLoadDemo);
    m_moveAction = GameActions::Find(actions, GameActions::kMove);
    m_backToTitleAction = GameActions::Find(actions, GameActions::kBackToTitle);
#if ENGINE_DEBUG_TOOLS
    m_toggleDebugLinesAction = GameActions::Find(actions, GameActions::kToggleDebugLines);
#endif

    Engine::GameObject& camera = CreateObject("MainCamera");
    m_mainCamera = camera.GetHandle();
    camera.GetTransform().SetLocalPosition(kCameraPosition);
    camera.GetTransform().LookAt(Engine::Vector3::Zero());
    camera.AddComponent<Engine::CameraComponent>().SetClearColor(kClearColor);
    // マウスの下へレイを打ち、当たった点と法線をデバッグの線で描く見本（README の「物理の問い合わせ」。MainCamera は動かさないが、カメラを動かす Component を足すなら、その後に付ける）
    camera.AddComponent<MouseRayProbe>();
    ConfigureBloom(camera.GetComponent<Engine::CameraComponent>());
    ConfigureSky(camera);
    // 空から作る環境の光（9e1c。起動したときは kEnvironmentLightingStartEnabled。操作 ToggleEnvironmentLighting（L）で切り替える。ConfigureSky の中に置かないのは、
    // LT12 の絵の差分（shot12_plain.patch）が、ConfigureSky の行を前後の行に使うため）
    camera.GetComponent<Engine::SkyComponent>().SetEnvironmentLightingEnabled(kEnvironmentLightingStartEnabled);

    Engine::GameObject& sun = CreateObject("Sun");
    sun.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(Engine::Vector3(0.5f, -1.0f, 0.3f), Engine::Vector3::Up()));
    sun.AddComponent<Engine::LightComponent>();
    m_sun = sun.GetHandle();

    Engine::GameObject& parentCube = CreateObject("ParentCube");
    Engine::MeshRenderer& renderer = parentCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    // 回るので、テクスチャの向き（左上のマスだけ暗い）とミップが見える
    auto material = std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(1.0f, 0.55f, 0.2f, 1.0f));
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kCheckerTexturePath));
    renderer.SetMaterial(std::move(material));
    parentCube.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(45.0f));
    // 内接する球の Trigger（デバッグの線で形を見る用。Trigger なので、ほかの物体を押し戻さない）
    Engine::Collider& parentCollider = parentCube.AddComponent<Engine::Collider>();
    parentCollider.SetSphere(0.5f);
    parentCollider.SetTrigger(true);

    Engine::GameObject& childCube = CreateChildCube(parentCube);
    CreateThrownCube();
    CreateTriggerGate();
    CreateStack();
    CreateTiltedCapsule();
    CreateMarkers();
    CreateLatticeCube();
    CreateGlassPair();
    CreateToonBalls();
    CreatePmxBall();
    CreatePmxDoll("PmxDoll", kPmxDollPosition);
    CreateGltfSamples();
    CreatePbrSamples();
    CreateComputeSamples();
    CreateTerrainSample();
    CreateParticles();
    CreateAudioDemo(camera, childCube);
    CreateShadowGround();
    CreateShapeSamples();
    CreatePunctualLights();
    CreateManyLights();
    CreateDarkRoom();
    CreateUiDemo();
    CreateUiSamples();
    // LoadingScene から来たときだけ、黒から明るくする（明るくし始めるのは次のフレームから。最初の DemoScene は OnLoad で ScreenFade を作らない。
    // 撮る絵を変えない。8e の ④）
    if (m_shouldFadeIn) {
        m_transition.StartFadeIn();
    }
}

void DemoScene::CycleWeather() {
    constexpr std::size_t kStageCount = 6;
    m_weatherStage = (m_weatherStage + 1) % kStageCount;
    Engine::WeatherSystem& weather = GetWeather();
    weather.RemoveArea(m_weatherAreaId);
    m_weatherAreaId = 0;
    weather.SetRainIntensity(0.0f);
    weather.SetSnowIntensity(0.0f);
    weather.SetFogDensity(0.0f);
    weather.SetWind(Engine::Vector3(1.0f, 0.0f, 0.3f), 0.0f);
    switch (m_weatherStage) {
    case 1: // 雨（どこにでも。少し風）
        weather.SetRainIntensity(1.0f);
        weather.SetWind(Engine::Vector3(1.0f, 0.0f, 0.3f), kDemoWeatherWind);
        break;
    case 2: // 雪
        weather.SetSnowIntensity(1.0f);
        weather.SetWind(Engine::Vector3(1.0f, 0.0f, 0.3f), kDemoWeatherWind * 0.5f);
        break;
    case 3: // 霧（高さの霧）
        weather.SetFogDensity(kDemoWeatherFogDensity);
        weather.SetFogBaseHeight(kDemoWeatherFogBaseHeight);
        weather.SetFogHeightFalloff(kDemoWeatherFogFalloff);
        break;
    case 4: { // 雨雲の下だけの雨（カメラの右前の円。円の外は降らず、濡れない）
        Engine::GameObject* camera = Resolve(m_mainCamera);
        const Engine::Vector3 cameraPosition = camera != nullptr ? camera->GetTransform().GetWorldPosition() : Engine::Vector3();
        Engine::WeatherArea area;
        area.m_center = cameraPosition + kDemoWeatherAreaOffset;
        area.m_radius = kDemoWeatherAreaRadius;
        area.m_edgeWidth = kDemoWeatherAreaEdge;
        weather.SetRainIntensity(1.0f);
        m_weatherAreaId = weather.AddArea(area);
        break;
    }
    case 5: // 雷雨（雨 + 決まった間ごとの雷。最初の雷はすぐ）
        weather.SetRainIntensity(1.0f);
        weather.SetWind(Engine::Vector3(1.0f, 0.0f, 0.3f), kDemoWeatherWind);
        m_lightningTimer = 0.5f;
        break;
    default: // 晴れ
        break;
    }
}

void DemoScene::UpdateThunderstorm(float deltaTime) {
    if (m_weatherStage != kDemoWeatherThunderstormStage) {
        return;
    }
    m_lightningTimer -= deltaTime;
    if (m_lightningTimer > 0.0f) {
        return;
    }
    // 乱数（LCG）で、向き・距離・次の雷までの間を決める
    const auto next = [this]() {
        m_lightningRandom = m_lightningRandom * 1664525u + 1013904223u;
        return static_cast<float>(m_lightningRandom >> 8) / 16777216.0f;
    };
    const float angle = next() * 6.2831853f;
    const float distance = kDemoLightningMinDistance + next() * (kDemoLightningMaxDistance - kDemoLightningMinDistance);
    m_lightningTimer = kDemoLightningMinInterval + next() * (kDemoLightningMaxInterval - kDemoLightningMinInterval);
    Engine::GameObject* camera = Resolve(m_mainCamera);
    if (camera == nullptr) {
        return;
    }
    const Engine::Vector3 cameraPosition = camera->GetTransform().GetWorldPosition();
    GetWeather().TriggerLightning(Engine::Vector3(cameraPosition.x + std::cos(angle) * distance, kDemoLightningGroundHeight, cameraPosition.z + std::sin(angle) * distance));
}

void DemoScene::CycleClouds() {
    // 雲の見本の段の雲の量（段 0 は雲なし）
    constexpr std::array<float, 4> kCloudStages = { 0.0f, 0.35f, 0.7f, 0.95f };
    Engine::GameObject* camera = Resolve(m_mainCamera);
    Engine::SkyComponent* sky = camera != nullptr ? camera->FindComponent<Engine::SkyComponent>() : nullptr;
    if (sky == nullptr) {
        return;
    }
    m_cloudStage = (m_cloudStage + 1) % kCloudStages.size();
    sky->SetCloudCoverage(kCloudStages[m_cloudStage]);
}

void DemoScene::CycleTimeOfDay() {
    Engine::GameObject* sunObject = Resolve(m_sun);
    Engine::GameObject* camera = Resolve(m_mainCamera);
    Engine::LightComponent* light = sunObject != nullptr ? sunObject->FindComponent<Engine::LightComponent>() : nullptr;
    Engine::SkyComponent* sky = camera != nullptr ? camera->FindComponent<Engine::SkyComponent>() : nullptr;
    if (light == nullptr || sky == nullptr) {
        return;
    }
    if (m_timeOfDayStage == 0) {
        m_timeOfDaySaved = TimeOfDaySaved{ sunObject->GetTransform().GetLocalRotation(),
            light->GetColor(),
            light->GetIntensity(),
            light->GetAmbientColor(),
            sky->IsSunDirectionOverrideEnabled(),
            sky->GetSunElevation(),
            sky->GetSunAzimuth(),
            sky->IsMoonEnabled(),
            sky->GetMoonElevation(),
            sky->GetMoonAzimuth() };
    }
    m_timeOfDayStage = (m_timeOfDayStage + 1) % (kTimeOfDayStages.size() + 1);
    const TimeOfDaySaved& saved = m_timeOfDaySaved;
    if (m_timeOfDayStage == 0) {
        sunObject->GetTransform().SetLocalRotation(saved.m_sunRotation);
        light->SetColor(saved.m_lightColor);
        light->SetIntensity(saved.m_lightIntensity);
        light->SetAmbientColor(saved.m_ambientColor);
        sky->SetSunDirectionOverrideEnabled(saved.m_hasSunDirection);
        sky->SetSunElevation(saved.m_sunElevation);
        sky->SetSunAzimuth(saved.m_sunAzimuth);
        sky->SetMoonEnabled(saved.m_isMoonEnabled);
        sky->SetMoonElevation(saved.m_moonElevation);
        sky->SetMoonAzimuth(saved.m_moonAzimuth);
        return;
    }
    const TimeOfDayStage& stage = kTimeOfDayStages[m_timeOfDayStage - 1];
    // 平行光源は、その天体から来る向き（天体へ向かう向きの逆）を前にする
    const Engine::Vector3 toLight = DirectionFromAngles(stage.m_lightElevation, stage.m_lightAzimuth);
    sunObject->GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(toLight * -1.0f, Engine::Vector3::Up()));
    light->SetColor(stage.m_lightColor);
    light->SetIntensity(stage.m_lightIntensity);
    light->SetAmbientColor(saved.m_ambientColor * stage.m_ambientScale);
    sky->SetSunDirectionOverrideEnabled(stage.m_isNight);
    sky->SetMoonEnabled(stage.m_isNight);
    if (stage.m_isNight) {
        sky->SetSunElevation(stage.m_sunElevation);
        sky->SetSunAzimuth(stage.m_sunAzimuth);
        sky->SetMoonElevation(stage.m_lightElevation);
        sky->SetMoonAzimuth(stage.m_lightAzimuth);
    }
}

void DemoScene::OnUpdate(float deltaTime) {
    m_elapsedSeconds += deltaTime;
    // 投げた立方体: 下まで落ちたら、元の位置から投げ直す（落とすのは Rigidbody と PhysicsSystem）
    if (Engine::GameObject* thrownCube = Resolve(m_thrownCube)) {
        if (thrownCube->GetTransform().GetWorldPosition().y < kRespawnHeight) {
            ThrowCube(*thrownCube);
        }
    }

    // 積み重ねた箱: 床から落ちたら（インスペクターで動かしたときなど）、元の位置から落とし直す
    for (std::size_t i = 0; i < m_stackBoxes.size(); ++i) {
        if (Engine::GameObject* box = Resolve(m_stackBoxes[i])) {
            if (box->GetTransform().GetWorldPosition().y < kRespawnHeight) {
                DropStackBox(*box, kStackDropPositions[i]);
            }
        }
    }

    // 操作は InputActions の名前で読む（キーとパッドの割り当ては GameMain::RegisterInputActions にだけ書く。FW12-INP-001）
    const Engine::InputActions& actions = GetServices().GetInputActions();

    // Beep（Space、パッドの A）: 短い効果音（GameObject の無い使い切りの音。Release でも鳴る）
    if (actions.IsPressed(m_beepAction)) {
        GetServices().GetAudioSystem().PlayOneShot(m_beepSound);
    }

    // TogglePost（G）: ポストの見本の値（ブルームの膝、彩度、粒、ガンマ）を入れる・戻す（Release でも効く）
    if (Engine::GameObject* camera = Resolve(m_mainCamera); camera != nullptr && actions.IsPressed(m_togglePostAction)) {
        TogglePostEffectSample(camera->GetComponent<Engine::CameraComponent>());
    }

    // ToggleAmbientOcclusion（O）: MainCamera の遮蔽（AO。DXR の専用のパイプライン）を on / off（Release でも効く。既定は off。対応していない GPU では Warn が 1 回出て、絵は変わらない）
    if (Engine::GameObject* camera = Resolve(m_mainCamera); camera != nullptr && actions.IsPressed(m_toggleAmbientOcclusionAction)) {
        Engine::CameraComponent& component = camera->GetComponent<Engine::CameraComponent>();
        component.SetAmbientOcclusionEnabled(!component.IsAmbientOcclusionEnabled());
    }

    // ToggleDissolve（T）: 左の Lit の球を、Game のシェーダーの見本（溶ける Material。DissolveSample。8h）に切り替える・戻す（Release でも効く）
    if (Engine::GameObject* litBall = Resolve(m_litBall); litBall != nullptr && actions.IsPressed(m_toggleDissolveAction)) {
        if (DissolveSample* sample = litBall->FindComponent<DissolveSample>()) {
            sample->SetDissolveEnabled(!sample->IsDissolveEnabled());
        }
    }

    // ToggleGltfSamples（M）: glTF の見本（.glb の箱と、.gltf の親子の 2 つの物。8f）の空の親を止める・動かす（Release でも効く。既定は止めたまま）
    if (Engine::GameObject* samples = Resolve(m_gltfSamples); samples != nullptr && actions.IsPressed(m_toggleGltfSamplesAction)) {
        samples->SetActive(!samples->IsActive());
    }

    // TogglePbrSamples（B）: PBR の見本（粗さ × 金属の球の列、出っ張りの板とその下で回る glTF の箱、発光の球。9e1b）の空の親を止める・動かす（Release でも効く。既定は止めたまま）
    if (Engine::GameObject* samples = Resolve(m_pbrSamples); samples != nullptr && actions.IsPressed(m_togglePbrSamplesAction)) {
        samples->SetActive(!samples->IsActive());
    }

    // ToggleEnvironmentLighting（L）: MainCamera の空から作る環境の光を on / off する（Pbr の拡散と鏡面、Lit の拡散が、環境光の色の代わりに空の光を受ける。
    // Release でも効く。起動したときは off。9e1c）
    if (Engine::GameObject* camera = Resolve(m_mainCamera); camera != nullptr && actions.IsPressed(m_toggleEnvironmentLightingAction)) {
        if (Engine::SkyComponent* sky = camera->FindComponent<Engine::SkyComponent>()) {
            sky->SetEnvironmentLightingEnabled(!sky->IsEnvironmentLightingEnabled());
        }
    }
    // ToggleComputeSamples（H）: 計算の見本（熱の広がりの板。9e4）の空の親を止める・動かす（Release でも効く。既定は止めたまま。止めている間は計算も流れない）
    if (Engine::GameObject* samples = Resolve(m_computeSamples); samples != nullptr && actions.IsPressed(m_toggleComputeSamplesAction)) {
        samples->SetActive(!samples->IsActive());
    }
    // ToggleManyLights（I）: たくさんの光の見本（小さな色の点光源。9e5a）の GameObject を止める・動かす（Release でも効く。既定は止めたまま。光は、最初に動かしたときに作る）
    if (Engine::GameObject* manyLights = Resolve(m_manyLights); manyLights != nullptr && actions.IsPressed(m_toggleManyLightsAction)) {
        manyLights->SetActive(!manyLights->IsActive());
    }
    // CycleTimeOfDay（K）: 時刻の見本の段を進める（既定 → 朝 → 昼 → 夕方 → 夜 → 既定。Release でも効く。R の時刻の口が入るまでの確かめ用。9e2w の a⑥）
    if (actions.IsPressed(m_cycleTimeOfDayAction)) {
        CycleTimeOfDay();
    }
    // CycleClouds（Y）: 雲の量を回す（0 → 0.35 → 0.7 → 0.95 → 0。Release でも効く。9e2w の b⑤）
    if (actions.IsPressed(m_cycleCloudsAction)) {
        CycleClouds();
    }
    // CycleWeather（P）: 天気を回す（晴れ → 雨 → 雪 → 霧 → 雨雲の下だけの雨 → 晴れ。Release でも効く。天気の見た目の w2）
    if (actions.IsPressed(m_cycleWeatherAction)) {
        CycleWeather();
    }
    UpdateThunderstorm(deltaTime);

    // ToggleDarkRoom（N）: 暗い部屋の見本（9e5c）を止める・動かし、出す間は、カメラの自動の露出と夜の青みを入れる（Release でも効く。既定は止めたまま）
    if (Engine::GameObject* darkRoom = Resolve(m_darkRoom); darkRoom != nullptr && actions.IsPressed(m_toggleDarkRoomAction)) {
        const bool isActive = !darkRoom->IsActive();
        darkRoom->SetActive(isActive);
        ApplyDarkRoomCamera(isActive);
    }

    // ToggleTerrainSample（J）: 地形の見本（カメラの奥の丘。9e2n）を止める・動かす（Release でも効く。既定は止めたまま）
    if (Engine::GameObject* terrain = Resolve(m_terrainSample); terrain != nullptr && actions.IsPressed(m_toggleTerrainSampleAction)) {
        terrain->SetActive(!terrain->IsActive());
    }

    // ToggleUiSamples（U）: UI の 9 スライスと入れ子の見本（枠のパネル、入れ子のボタンと字、回って薄くなる子。9e4b）の空の親を止める・動かす（Release でも効く。既定は止めたまま）
    if (Engine::GameObject* samples = Resolve(m_uiSamples); samples != nullptr && actions.IsPressed(m_toggleUiSamplesAction)) {
        samples->SetActive(!samples->IsActive());
    }

    // SaveDemo（F6）: 積む箱と経過時間を demo_save.json に保存する。LoadDemo（F7）: 読み戻す（SaveStore の見本。Release でも効く。README の「セーブとロード」）
    if (actions.IsPressed(m_saveDemoAction)) {
        SaveDemoState();
    }
    if (actions.IsPressed(m_loadDemoAction)) {
        LoadDemoState();
    }

    // BackToTitle（Backspace、パッドの Back）: 暗くしてから TitleScene へ（見本の流れ。暗くし始めた後は、もう受けない。8e の ④）。
    // 切り替えの手順の Update は、切り替えの操作を読んだ後に毎フレーム呼ぶ（明るくし始める時を待ち、暗くなったら切り替えを頼む）
    if (!m_transition.IsStarted() && actions.IsPressed(m_backToTitleAction)) {
        m_transition.Start(m_flow->CreateTitle());
    }
    m_transition.Update();

    // Move（矢印キー、十字キー、左スティック。Axis2D の見本）: 橙の点光源を XZ の面で動かす（x は右、y は奥）。入力の無いフレームは書かない
    // （インスペクターで動かした位置を潰さない。撮る台本は入力を送らないので、絵の基準は変わらない）
    const Engine::Vector2 move = actions.GetAxis2D(m_moveAction);
    if (move != Engine::Vector2::Zero()) {
        if (Engine::GameObject* pointLight = Resolve(m_pointLight)) {
            Engine::Transform& transform = pointLight->GetTransform();
            transform.SetLocalPosition(transform.GetLocalPosition() + Engine::Vector3(move.x, 0.0f, move.y) * (kPointLightMoveSpeed * deltaTime));
        }
    }

#if ENGINE_DEBUG_TOOLS
    // ToggleDebugLines（F1）: デバッグの線を出す・消す
    Engine::DebugDraw& debugDraw = GetServices().GetDebugDraw();
    if (actions.IsPressed(m_toggleDebugLinesAction)) {
        debugDraw.SetEnabled(!debugDraw.IsEnabled());
    }
    // 右の床の上の面に格子を積む（OnDebugDraw でなく Update から積んだ線も、そのフレームに描かれる）
    const Engine::Vector3 floorTop(kFloorPosition.x, kFloorPosition.y + kFloorScale.y * 0.5f, kFloorPosition.z);
    debugDraw.Grid(floorTop, kGridSize, kGridDivisionCount, kGridColor);
#endif
}

Engine::GameObject& DemoScene::CreateChildCube(Engine::GameObject& parent) {
    Engine::GameObject& childCube = CreateObject("ChildCube");
    Engine::Transform& transform = childCube.GetTransform();
    transform.SetParent(&parent.GetTransform(), false);
    transform.SetLocalPosition(Engine::Vector3(1.8f, 0.0f, 0.0f));
    transform.SetLocalScale(Engine::Vector3(0.4f, 0.4f, 0.4f));
    Engine::MeshRenderer& renderer = childCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.25f, 0.6f, 1.0f, 1.0f)));
    childCube.AddComponent<Spinner>(Engine::Vector3::Right(), Engine::Math::ToRadians(180.0f));
    // メッシュと同じ大きさの箱の Trigger（回る箱の線が、メッシュの辺と重なり続けるかの確認用）。
    // 静的な Collider にすると、床の左端に寄せた積み重ねの 3 段目が通り道に入り、回る箱に押されるので Trigger にする
    childCube.AddComponent<Engine::Collider>().SetTrigger(true);
    return childCube;
}

void DemoScene::CreateThrownCube() {
    Engine::GameObject& thrownCube = CreateObject("ThrownCube");
    thrownCube.GetTransform().SetLocalScale(Engine::Vector3(0.5f, 0.5f, 0.5f));
    Engine::MeshRenderer& renderer = thrownCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.35f, 0.85f, 0.4f, 1.0f)));
    thrownCube.AddComponent<Engine::Rigidbody>();
    thrownCube.AddComponent<Engine::Collider>();
    ThrowCube(thrownCube);
    m_thrownCube = thrownCube.GetHandle();
}

void DemoScene::CreateTriggerGate() {
    Engine::GameObject& gate = CreateObject("TriggerGate");
    gate.GetTransform().SetLocalPosition(kGatePosition);
    gate.GetTransform().SetLocalScale(kGateScale);
    // 色を変えるので、この板だけの Material にする
    const auto material = std::make_shared<Engine::Material>(m_litShader, kGateIdleColor);
    Engine::MeshRenderer& renderer = gate.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(material);
    // Rigidbody は付けない（静的な Trigger）。Rigidbody を持つ投げた立方体とだけ組になる
    gate.AddComponent<Engine::Collider>().SetTrigger(true);
    gate.AddComponent<TriggerIndicator>(material, kGateIdleColor, kGateActiveColor);
}

void DemoScene::CreateStack() {
    // 床: Rigidbody を付けないので静的。箱を押し戻すが、自分は動かない
    Engine::GameObject& floor = CreateObject("StackFloor");
    floor.GetTransform().SetLocalPosition(kFloorPosition);
    floor.GetTransform().SetLocalScale(kFloorScale);
    Engine::MeshRenderer& floorRenderer = floor.AddComponent<Engine::MeshRenderer>();
    floorRenderer.SetMesh(m_meshes.m_cube);
    floorRenderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.55f, 0.55f, 0.6f, 1.0f)));
    floor.AddComponent<Engine::Collider>();

    // 箱: 少しずつ高さを変えて落とすと、床の上に積み重なる
    const auto material = std::make_shared<Engine::Material>(m_litShader, Engine::Vector4(0.85f, 0.35f, 0.35f, 1.0f));
    // 親の立方体と同じテクスチャ（2 回目の LoadTexture は、ファイルを読み直さずに同じ Texture を返す）
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kCheckerTexturePath));
    static_assert(std::size(kStackDropPositions) == kStackBoxCount, "Each stack box needs a drop position.");
    for (std::size_t i = 0; i < m_stackBoxes.size(); ++i) {
        Engine::GameObject& box = CreateObject("StackBox");
        box.GetTransform().SetLocalScale(Engine::Vector3(kStackBoxSize, kStackBoxSize, kStackBoxSize));
        Engine::MeshRenderer& renderer = box.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(m_meshes.m_cube);
        renderer.SetMaterial(material);
        box.AddComponent<Engine::Rigidbody>();
        box.AddComponent<Engine::Collider>();
        DropStackBox(box, kStackDropPositions[i]);
        m_stackBoxes[i] = box.GetHandle();
    }
}

void DemoScene::CreateTiltedCapsule() {
    // Rigidbody を付けない静的な Collider（何も通らない場所に置く）。同じ半径と高さで作ったカプセルの Mesh を付けるので、
    // Debug 構成のデバッグの線（Collider の形）が、面に沿って重なる
    Engine::GameObject& capsule = CreateObject("TiltedCapsule");
    capsule.GetTransform().SetLocalPosition(kCapsulePosition);
    capsule.GetTransform().SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kCapsuleTiltDegrees)));
    capsule.AddComponent<Engine::Collider>().SetCapsule(kCapsuleRadius, kCapsuleHeight);
    Engine::MeshRenderer& renderer = capsule.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_capsule);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, kCapsuleColor));
}

void DemoScene::CreateMarkers() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 1 つ目は .mtl の色のまま（体は Checker、鼻は橙、台は灰）。止めたまま、前（鼻。モデルの +Z）を、読み込んだときのカメラの位置へ向ける
    // （同じ高さの点を向くので傾かない。カメラを動かしても向きは変わらない）
    Engine::GameObject& marker = CreateModelObject("Marker", kMarkerPosition, assets.LoadModel(kMarkerModelPath, m_litShader));
    marker.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, kMarkerPosition.y, kCameraPosition.z));
    // C キーで、跳ねて 1 回転する（コルーチンの見本。押すまで何もしない）
    marker.AddComponent<HopSequence>();
    // 2 つ目は鼻の色と発光を変える（LoadModel は呼ぶたびに Material を作るので、1 つ目は変わらない。.obj は読み直さず、同じ Mesh が返る）。
    // 回して、横と後ろの面も見せる。鼻は光らせて、ブルームの暈を見せる（発光の見本。止まった Marker の橙の鼻は光らない）
    Engine::Model spinningModel = assets.LoadModel(kMarkerModelPath, m_litShader);
    if (Engine::Material* nose = spinningModel.FindMaterial("Nose")) {
        nose->SetBaseColor(kSpinningMarkerNoseColor);
        nose->SetEmissionStrength(kSpinningMarkerNoseEmission); // 鼻の色 × 強さ を足す（マスクは既定の None で、鼻の全体が光る）
    }
    Engine::GameObject& spinning = CreateModelObject("SpinningMarker", kSpinningMarkerPosition, std::move(spinningModel));
    spinning.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(30.0f));
}

Engine::GameObject& DemoScene::CreateModelObject(std::string name, const Engine::Vector3& position, Engine::Model model) {
    Engine::GameObject& object = CreateObject(std::move(name));
    object.GetTransform().SetLocalPosition(position);
    Engine::MeshRenderer& renderer = object.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(std::move(model.m_mesh));           // 同じ .obj（.pmx）を読んだ物どうしで同じ Mesh
    renderer.SetMaterials(std::move(model.m_materials)); // Material は物ごと（サブメッシュの順）
    return object;
}

void DemoScene::CreateLatticeCube() {
    Engine::GameObject& latticeCube = CreateObject("LatticeCube");
    latticeCube.GetTransform().SetLocalPosition(kLatticeCubePosition);
    auto material = std::make_shared<Engine::Material>(m_litShader, kLatticeCubeColor);
    material->SetBaseColorTexture(GetServices().GetAssetManager().LoadTexture(kLatticeTexturePath));
    // 穴（アルファ 0）の画素を捨て、裏の面も描く。穴から、奥の面の内側が見える
    material->SetAlphaMode(Engine::AlphaMode::Cutout);
    material->SetDoubleSided(true);
    Engine::MeshRenderer& renderer = latticeCube.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    renderer.SetMaterial(std::move(material));
    // 回して、奥の面の内側が、穴の向こうで動いて見えるようにする
    latticeCube.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(30.0f));
}

void DemoScene::CreateGlassPair() {
    // 空の親を回すと、2 つの箱が親の周りを回り、カメラから見た前後が入れ替わる（透明の物は、カメラから遠い順に描く）
    Engine::GameObject& glassPair = CreateObject("GlassPair");
    glassPair.GetTransform().SetLocalPosition(kGlassPairPosition);
    glassPair.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kGlassPairSpinDegrees));
    CreateGlassBox(glassPair, "RedGlass", kGlassBoxOffset, kGlassRedColor);
    CreateGlassBox(glassPair, "BlueGlass", -kGlassBoxOffset, kGlassBlueColor);
}

void DemoScene::CreateGlassBox(Engine::GameObject& parent, std::string name, const Engine::Vector3& localPosition, const Engine::Vector4& color) {
    Engine::GameObject& box = CreateObject(std::move(name));
    Engine::Transform& transform = box.GetTransform();
    transform.SetParent(&parent.GetTransform(), false);
    transform.SetLocalPosition(localPosition);
    transform.SetLocalScale(Engine::Vector3(kGlassBoxSize, kGlassBoxSize, kGlassBoxSize));
    Engine::MeshRenderer& renderer = box.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_cube);
    // A を 1 より小さくするだけで透ける（AlphaMode は既定の Opaque のまま。A が 1 未満なら、RenderQueue が透明の列に積む）
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, color));
}

void DemoScene::CreateToonBalls() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 左: 比べるための Lit の球（同じ形と色で、ランバートの陰）
    Engine::Model litModel = assets.LoadModel(kToonBallModelPath, m_litShader);
    if (Engine::Material* body = litModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallColor);
        body->SetSpecularEnabled(true); // やわらかい反射（Lit でも効く。LoadModel は .mtl の Ks と Ns を読まず、やわらかさは .mtl に無いので、Game のコードで入れる）
        body->SetSpecularColor(kLitBallSpecularColor);
        body->SetSpecularPower(kLitBallSpecularPower);
        body->SetSpecularSoftness(kLitBallSpecularSoftness);
    }
    Engine::GameObject& litBall = CreateModelObject("LitBall", kLitBallPosition, std::move(litModel));
    // Game のシェーダーの見本（8h）: 溶けるシェーダーを AssetManager::LoadShader で読み（.cso はビルドが実行ファイルの隣の Assets/Shaders に出す）、T で切り替える
    // DissolveSample を付ける。読めなければ（Error は LoadShader が出す）、Lit の球のまま
    Engine::ShaderDesc dissolveDesc;
    dissolveDesc.m_vertexShader = kDissolveVertexShaderPath;
    dissolveDesc.m_pixelShader = kDissolvePixelShaderPath;
    dissolveDesc.m_skinnedVertexShader = kDissolveSkinnedVertexShaderPath;
    dissolveDesc.m_rayTracedShadowPixelShader = kDissolveRayTracedShadowPixelShaderPath;
    if (std::shared_ptr<Engine::Shader> dissolveShader = assets.LoadShader(dissolveDesc)) {
        litBall.AddComponent<DissolveSample>(std::move(dissolveShader), kDissolveSampleStartsEnabled);
    }
    m_litBall = litBall.GetHandle();

    // 真ん中と右: Toon の球。トゥーン、スフィア、輪郭線は .mtl に無いので、FindMaterial で探して入れる
    // （同じ .obj は読み直さず、同じ Mesh が返る。Material は LoadModel を呼ぶたびに作るので、物ごとに値を変えられる）
    const std::shared_ptr<Engine::Texture> toonRamp = assets.LoadTexture(kToonRampTexturePath);
    Engine::Model toonModel = assets.LoadModel(kToonBallModelPath, m_toonShader);
    if (Engine::Material* body = toonModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallColor);
        body->SetToonTexture(toonRamp);                                    // 光の反対側にだけ影を付ける
        body->SetSphereTexture(assets.LoadTexture(kSphereRimTexturePath)); // 縁の光を足す
        body->SetSphereMode(Engine::SphereMode::Add);
        body->SetOutlineEnabled(true); // 輪郭線も .mtl に無いので、Game のコードで入れる（OutlinePass が描く）
        body->SetOutlineColor(kToonBallOutlineColor);
        body->SetOutlineSize(kToonBallOutlineSize);
    }
    CreateModelObject("ToonBall", kToonBallPosition, std::move(toonModel));

    Engine::Model softModel = assets.LoadModel(kToonBallModelPath, m_toonShader);
    if (Engine::Material* body = softModel.FindMaterial("Body")) {
        body->SetBaseColor(kToonBallSoftColor);
        body->SetToonTexture(toonRamp);                                     // 2 つの球で同じ Texture
        body->SetSphereTexture(assets.LoadTexture(kSphereSoftTexturePath)); // やわらかい陰を掛ける
        body->SetSphereMode(Engine::SphereMode::Multiply);
        body->SetOutlineEnabled(true);
        body->SetOutlineColor(kToonBallSoftOutlineColor);
        body->SetOutlineSize(kToonBallSoftOutlineSize);
        body->SetSpecularEnabled(true); // 光の側に段の付いた白い反射（加算のスフィアが無いので、二重に光らない）
        body->SetSpecularColor(kToonBallSoftSpecularColor);
        body->SetSpecularPower(kToonBallSoftSpecularPower);
        body->SetSpecularSoftness(kToonBallSoftSpecularSoftness);
        body->SetRimEnabled(true); // 視線と平行に近い縁の光
        body->SetRimColor(kToonBallSoftRimColor);
        body->SetRimPower(kToonBallSoftRimPower);
        body->SetRimSoftness(kToonBallSoftRimSoftness);
    }
    CreateModelObject("ToonBallSoft", kToonBallSoftPosition, std::move(softModel));
}

void DemoScene::CreatePmxBall() {
    // Toon のシェーダーを渡して読むだけで、.pmx の材質の値（色、トゥーン、スフィアとモード、輪郭線）が Material に入る（Game のコードで
    // 値を入れない）。材質の名前は PMX の日本語の名前（UTF-8）なので、直すなら FindMaterial("本体") のように探す
    CreateModelObject("PmxBall", kPmxBallPosition, GetServices().GetAssetManager().LoadModel(kPmxBallModelPath, m_toonShader));
}

Engine::GameObject& DemoScene::CreatePmxDoll(std::string name, const Engine::Vector3& position) {
    // PMX の Mesh は骨の表とモーフの表も持つ。Animator に同じ骨の表を渡すと、同じ GameObject の MeshRenderer が、Animator の行でスキンして描く
    // （Animator が無いか、骨の表が違えば、スキンせずに描く）。同じモーフの表も渡すと、SetMorphWeight で置いた重みで、頂点モーフ（差分）と
    // 材質モーフ（Material の色）が当たる
    Engine::Model model = GetServices().GetAssetManager().LoadModel(kPmxDollModelPath, m_toonShader);
    // 人形の手足と頭は箱の形（面ごとの法線）なので、頂点の法線で押すと、角で輪郭線の殻が割れる。全部の材質の輪郭線を、同じ位置の頂点の法線を
    // 平均した向きで押し出す（Material の既定の on と同じだが、見本として Game のコードでも明示する。材質の名前に頼らず、全部に入れる）
    for (const std::shared_ptr<Engine::Material>& material : model.m_materials) {
        if (material != nullptr) {
            material->SetOutlineAveragedNormalsEnabled(true);
        }
    }
    std::shared_ptr<const Engine::ModelSkeleton> skeleton = model.m_mesh != nullptr ? model.m_mesh->FindSkeleton() : nullptr;
    std::shared_ptr<const Engine::ModelMorphs> morphs = model.m_mesh != nullptr ? model.m_mesh->FindMorphs() : nullptr;
    std::shared_ptr<const Engine::ModelPhysics> physics = model.m_mesh != nullptr ? model.m_mesh->FindPhysics() : nullptr;
    Engine::GameObject& doll = CreateModelObject(std::move(name), position, std::move(model));
    // モデルの前（+Z）を、読み込んだときのカメラの位置へ向ける（同じ高さの点を向くので傾かない。カメラを動かしても向きは変わらない）
    doll.GetTransform().LookAt(Engine::Vector3(kCameraPosition.x, position.y, kCameraPosition.z));
    Engine::Animator& animator = doll.AddComponent<Engine::Animator>();
    animator.SetSkeleton(std::move(skeleton));
    // モーフの表は骨の表の次に渡す（重みは全部 0 で始まる。ここでは重みを置かない。まばたきと赤面は、後で付けるモーションのモーフのキーが動かす）
    animator.SetMorphs(std::move(morphs));
    // 剛体とジョイントの表は骨の表の後に渡す。Animator が LateUpdate で、物ごとの小さな世界で揺らす（髪の房とスカートは、モーション、BoneSwing、
    // コードのポーズで動いた骨に付いて揺れる。房とスカートの骨では、物理の結果が置いた値に勝つ。ほかの物とゲームの物理には当たらない）
    animator.SetPhysics(std::move(physics));
    // 人形の脚は FK のポーズ（右ひざの曲げ、BoneSwing の左足、モーションの左ひざ）で動かすので、足ＩＫ は解かない
    // （解くと、足首が足ＩＫ（休みの姿勢の足首の位置）に引き戻され、ひざの曲げと脚の振りが消える。SetSkeleton は IK を全部 on に戻すので、その後に書く）
    for (const std::string_view ikName : { "左足ＩＫ", "右足ＩＫ" }) {
        if (const std::optional<std::uint32_t> ik = animator.TryGetBoneIndex(ikName)) {
            animator.SetIkEnabled(*ik, false);
        }
    }
    // コードの静かなポーズ（骨は日本語の名前（UTF-8）で探す。角度はこのフレームワークの軸）
    if (const std::optional<std::uint32_t> leftArm = animator.TryGetBoneIndex("左腕")) {
        animator.SetBoneRotation(*leftArm, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Forward(), Engine::Math::ToRadians(kPmxDollLeftArmRaiseDegrees)));
    }
    if (const std::optional<std::uint32_t> rightKnee = animator.TryGetBoneIndex("右ひざ")) {
        animator.SetBoneRotation(*rightKnee, Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kPmxDollRightKneeBendDegrees)));
    }
    // ほかの骨は、Game の Component が時間で揺らす（ポーズは Update で置き、Animator が LateUpdate で計算する）
    std::vector<BoneSwing::Swing> swings = {
        { "右腕", Engine::Vector3::Forward(), Engine::Math::ToRadians(kPmxDollRightArmSwingDegrees) },
        { "頭", Engine::Vector3::Up(), Engine::Math::ToRadians(kPmxDollHeadSwingDegrees) },
        { "左足", Engine::Vector3::Right(), Engine::Math::ToRadians(kPmxDollLeftLegSwingDegrees) },
    };
    doll.AddComponent<BoneSwing>(std::move(swings), kPmxDollSwingPeriod);
    // VMD のモーションのキーのある骨は、Animator が LateUpdate の最初にモーションの値で置き換える（キーの無い骨は、上のコードと BoneSwing の値のまま）。
    // キーのあるモーフ（まばたきと赤面）の重みも、同じくモーションの値にする。時刻は Time の倍率を掛けた deltaTime で進む（読めなければ LoadMotion が
    // Error を出し、nullptr を渡すと何も付かない）
    std::shared_ptr<const Engine::MotionClip> motion = GetServices().GetAssetManager().LoadMotion(kPmxDollMotionPath);
    animator.SetMotion(motion);
    animator.SetMotionLooping(true);
    animator.PlayMotion();
    // インスペクター（Debug 構成）の MotionSwitcher の欄で、モーションを「なし」と行き来させ、CrossFadeMotion で混ぜて切り替える（0 番は上で付けた
    // モーション。付けたときは切り替えないので、起動したときの絵は変わらない）
    std::vector<MotionSwitcher::Choice> choices = { { "PmxDollWave", std::move(motion) }, { "なし", nullptr } };
    doll.AddComponent<MotionSwitcher>(std::move(choices), 0, kPmxDollMotionFadeSeconds);
    return doll;
}

void DemoScene::CreateGltfSamples() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 2 つの見本は空の親の子にして、親だけを止める・動かす（操作 ToggleGltfSamples（M）。止めた物は描かれない）。親は原点のままなので、子の位置はワールドの位置
    Engine::GameObject& samples = CreateObject("GltfSamples");

    // 材質の値（基本色、テクスチャ、切り抜き、両面）は .glb と .gltf から入る（Game のコードで値を入れない見本）。.glb に埋め込まれた画像は、テクスチャの
    // キャッシュに「Models/GltfCrate/GltfCrate.glb#images/0」の名前で入る（Debug 構成の資産の窓に並ぶ）
    const Engine::Vector3 scale(kGltfSampleScale, kGltfSampleScale, kGltfSampleScale);
    Engine::GameObject& crate = CreateModelObject("GltfCrate", kGltfCratePosition, assets.LoadModel(kGltfCrateModelPath, m_litShader));
    crate.GetTransform().SetParent(&samples.GetTransform(), false);
    crate.GetTransform().SetLocalScale(scale);
    // 回して、横の 4 面の市松（外から見て、暗いマスが左上。鏡に映ると右上になる）を順に見せる
    crate.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kGltfCrateSpinDegrees));

    // 親子の 2 つのノードは、読み手が行列を頂点に焼き込むので、1 つの Mesh（材質ごとのサブメッシュ）になる。子の格子の板の表は奥を向く（読み込んだときの
    // 視点では裏が見える。両面の材質なので描かれる）
    Engine::GameObject& pair = CreateModelObject("GltfPair", kGltfPairPosition, assets.LoadModel(kGltfPairModelPath, m_litShader));
    pair.GetTransform().SetParent(&samples.GetTransform(), false);
    pair.GetTransform().SetLocalScale(scale);

    samples.SetActive(kGltfSamplesStartActive);
    m_gltfSamples = samples.GetHandle();
}

void DemoScene::CreateStreamSpray(Engine::GameObject& terrain) {
    // 滝ごとに、幕が滝つぼの水面に当たる線（Waterfall の形と同じ値。幅は落ち口の幅に、落ちる間に広がった分を足す）に沿って、川幅いっぱいに出す（r1）。
    // 奥行きは、落ちる向きに前後 kStreamSprayHalfDepth。毎秒の数は、線 1 m あたりの数 × 線の長さ
    for (std::size_t index = 0; index < m_meshes.m_streamWaterfalls.size(); ++index) {
        Engine::WaterfallDesc desc = m_meshes.m_streamWaterfalls[index];
        desc.m_lipStart += kTerrainSamplePosition;
        desc.m_lipEnd += kTerrainSamplePosition;
        desc.m_poolHeight += kTerrainSamplePosition.y;
        const std::optional<Engine::WaterfallShape> shape = Engine::TryComputeWaterfallShape(desc);
        if (!shape) {
            continue;
        }
        const float halfWidth = Engine::GetWaterfallImpactHalfWidth(*shape);
        const float width = 2.0f * halfWidth;
        // 高い所から落ちた水ほど、霧と白いしぶきを多く、高く飛ばす（見本の小川の落差 0.9 m で、霧 1.8 倍・密なしぶき約 1.55 倍）
        const Engine::FallSprayScale fall = Engine::ComputeFallSprayScale(shape->m_drop);
        Engine::WaterSpraySource source;
        source.m_position = Engine::GetWaterfallImpactCenter(*shape);
        source.m_velocity = Engine::Vector3(0.0f, fall.m_upSpeed, 0.0f) + shape->m_forward * kStreamSprayForwardSpeed;
        source.m_halfLine = shape->m_across * halfWidth;
        source.m_halfDepth = shape->m_forward * kStreamSprayHalfDepth;
        source.m_dropletRate = kStreamSprayDropletPerMeter * fall.m_droplet * width;
        source.m_cloudRate = kStreamSprayCloudPerMeter * fall.m_cloud * width;
        source.m_foamRate = kStreamSprayFoamPerMeter * fall.m_foam * width;
        source.m_mistRate = kStreamSprayMistPerMeter * fall.m_mist * width;
        Engine::GameObject& spray = CreateObject(index == 0 ? std::string("StreamSpray") : "StreamSpray" + std::to_string(index + 1));
        spray.GetTransform().SetParent(&terrain.GetTransform(), false);
        spray.AddComponent<Engine::WaterSprayComponent>().SetSources(std::span<const Engine::WaterSpraySource>(&source, 1));
    }
}

void DemoScene::CreateWildfire(Engine::GameObject& terrain) {
    if (m_meshes.m_terrainField == nullptr) {
        return;
    }
    // 燃える点（ワールド）: 地形のローカルの線の上を、横に揺らしながら並べ、地面の高さに置く
    std::vector<Engine::Vector3> points;
    points.reserve(kWildfirePointCount);
    for (std::size_t i = 0; i < kWildfirePointCount; ++i) {
        const float along = static_cast<float>(i) / static_cast<float>(kWildfirePointCount - 1);
        const float x = kWildfireStartX + (kWildfireEndX - kWildfireStartX) * along + std::sin(along * 17.0f) * kWildfireWobble;
        const float z = kWildfireStartZ + (kWildfireEndZ - kWildfireStartZ) * along + std::cos(along * 11.0f) * kWildfireWobble;
        if (const std::optional<float> ground = m_meshes.m_terrainField->TryGetHeight(x, z)) {
            points.push_back(kTerrainSamplePosition + Engine::Vector3(x, *ground + 0.05f, z));
        }
    }
    Engine::GameObject& fire = CreateObject("Wildfire");
    fire.GetTransform().SetParent(&terrain.GetTransform(), false);
    fire.AddComponent<Engine::FireLightComponent>().SetBurningPoints(points);
}

void DemoScene::CreateStreamFog(Engine::GameObject& terrain) {
    if (m_meshes.m_terrainField == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < kStreamFogSegments.size(); ++i) {
        const TerrainSampleStreamPoint& from = kTerrainSampleStream[kStreamFogSegments[i][0]];
        const TerrainSampleStreamPoint& to = kTerrainSampleStream[kStreamFogSegments[i][1]];
        // 区間の真ん中（地形のローカル）の、彫った後の地面の高さの少し上に、流れの向き（ローカルの z）へ伸ばした箱を置く
        const float middleX = 0.5f * (from.m_x + to.m_x);
        const float middleZ = 0.5f * (from.m_z + to.m_z);
        const std::optional<float> ground = m_meshes.m_terrainField->TryGetHeight(middleX, middleZ);
        if (!ground) {
            continue;
        }
        const Engine::Vector3 direction(to.m_x - from.m_x, 0.0f, to.m_z - from.m_z);
        const float length = direction.Length();
        if (length <= 0.0f) {
            continue;
        }
        Engine::GameObject& fog = CreateObject("StreamFog");
        fog.GetTransform().SetParent(&terrain.GetTransform(), false);
        fog.GetTransform().SetLocalPosition(Engine::Vector3(middleX, *ground + kStreamFogCenterAboveGround, middleZ));
        fog.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(direction / length, Engine::Vector3::Up()));
        Engine::FogVolumeComponent& volume = fog.AddComponent<Engine::FogVolumeComponent>();
        volume.SetSize(Engine::Vector3(std::max(from.m_width, to.m_width) + kStreamFogSideMargin, kStreamFogHeight, length + kStreamFogLengthMargin));
        volume.SetDensity(kStreamFogDensity);
        volume.SetEdgeSoftness(kStreamFogEdgeSoftness);
        volume.SetHeightFalloff(kStreamFogHeightFalloff);
    }
}

void DemoScene::CreateTerrainSample() {
    // 地形は GameObject の位置に置く（回転と拡大縮小は使わない）。塊の Mesh は TryCreateMeshes が作った物（Scene からは GraphicsDevice に届かない）
    Engine::GameObject& terrain = CreateObject("TerrainSample");
    terrain.GetTransform().SetLocalPosition(kTerrainSamplePosition);
    Engine::TerrainComponent& component = terrain.AddComponent<Engine::TerrainComponent>();
    component.SetTerrain(m_meshes.m_terrainField, m_meshes.m_terrainMeshes);
    component.SetChunkMaxLods(m_meshes.m_terrainChunkMaxLods); // 小川のかかる塊（右の列）は、段 1 より粗くしない
    component.SetLodDistances(kTerrainSampleLodDistances);
    // 材質は標準の Terrain のシェーダー（層を重みの絵で混ぜる。基本色と粗さは、層を使わないとき（層か絵を外したとき）の色）
    auto material = std::make_shared<Engine::Material>(m_meshes.m_terrainShader != nullptr ? m_meshes.m_terrainShader : m_pbrShader, kTerrainSampleColor);
    material->SetRoughness(kTerrainSampleRoughness);
    component.SetMaterial(std::move(material));
    // 層（0 草、1 土、2 岩、3 砂利）と、TryCreateMeshes が決まりで塗った重みと重ね表示の絵
    component.SetSurfaceMaps(m_meshes.m_terrainSurfaceMaps);
    // 小川の水面（濡れの仕組みの wt1）: 地形の見本の範囲の中は、小川のいちばん低い水面の高さを水面として答える（地形の濡れの絵で川べりが濡れ、Wetness の物は
    // その高さより下で浸かる）。小川の水面は下流ほど低いので、上流の川べりは濡れない（決まった高さの面の近い値）
    const float streamWaterHeight = kTerrainSamplePosition.y + m_meshes.m_streamLowestWaterLevel;
    constexpr float terrainSampleSize = static_cast<float>(kTerrainSampleSampleCount - 1) * kTerrainSampleCellSize;
    static_cast<void>(GetWetness().AddWaterSurface([streamWaterHeight, terrainSampleSize](const Engine::Vector3& point) -> std::optional<float> {
        const Engine::Vector3 local = point - kTerrainSamplePosition;
        const bool isInside = local.x >= 0.0f && local.z >= 0.0f && local.x <= terrainSampleSize && local.z <= terrainSampleSize;
        return isInside ? std::optional<float>(streamWaterHeight) : std::nullopt;
    }));
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    std::array<Engine::TerrainLayerDesc, 4> layers;
    layers[0].m_baseColorTexture = assets.LoadTexture(kTerrainGrassBaseColorPath);
    layers[0].m_surfaceTexture = assets.LoadTexture(kTerrainGrassSurfacePath, Engine::TextureColorSpace::Data);
    layers[1].m_baseColor = kTerrainDirtColor; // 土は絵を持たない（基本色と粗さだけの層）
    layers[1].m_roughness = kTerrainDirtRoughness;
    layers[2].m_baseColorTexture = assets.LoadTexture(kTerrainRockBaseColorPath);
    layers[2].m_normalTexture = assets.LoadTexture(kTerrainRockNormalPath, Engine::TextureColorSpace::Data);
    layers[2].m_surfaceTexture = assets.LoadTexture(kTerrainRockSurfacePath, Engine::TextureColorSpace::Data);
    layers[2].m_isTriplanar = true; // 急な所に出る層なので、三平面で貼って、絵を伸ばさない
    layers[3].m_baseColorTexture = assets.LoadTexture(kTerrainGravelBaseColorPath);
    layers[3].m_surfaceTexture = assets.LoadTexture(kTerrainGravelSurfacePath, Engine::TextureColorSpace::Data);
    for (std::size_t layer = 0; layer < layers.size(); ++layer) {
        layers[layer].m_tileSize = kTerrainLayerTileSizes[layer];
        layers[layer].m_heightBlend = kTerrainLayerHeightBlends[layer];
    }
    component.SetLayers(layers);
    component.SetColorVariation(kTerrainColorVariation);
    component.SetColorVariationSize(kTerrainColorVariationSize);
    component.SetGrain(kTerrainGrain);
    component.SetGrainSize(kTerrainGrainSize);

    // 草木の見本（9e2n の b②）: 地形の見本の子（同じ位置）に置く。インスタンスの位置は地形のローカルなので、そのまま地面に乗る。
    // Material のシェーダーは使われない（草木の標準のシェーダーで描く。値とテクスチャだけが効く）
    Engine::GameObject& vegetation = CreateObject("VegetationSample");
    vegetation.GetTransform().SetParent(&terrain.GetTransform(), false);
    Engine::VegetationComponent& plants = vegetation.AddComponent<Engine::VegetationComponent>();
    Engine::VegetationMeshTypeDesc rocks;
    rocks.m_lodCount = Engine::kRockLodCount;
    for (std::size_t lod = 0; lod < kVegetationRockLodDistances.size(); ++lod) {
        rocks.m_lodDistances[lod] = kVegetationRockLodDistances[lod];
    }
    for (std::size_t variant = 0; variant < kVegetationRockRadii.size(); ++variant) {
        Engine::VegetationMeshVariant& meshes = rocks.m_variants.emplace_back();
        for (std::size_t lod = 0; lod < Engine::kRockLodCount; ++lod) {
            meshes.m_lodMeshes[lod] = m_meshes.m_vegetationRockMeshes[variant * Engine::kRockLodCount + lod];
        }
    }
    rocks.m_material = std::make_shared<Engine::Material>(m_pbrShader, kVegetationRockColor);
    rocks.m_material->SetRoughness(kVegetationRockRoughness);
    // 岩肌（岩 R2）: 地形の岩の層と同じ絵を三平面で貼り（詰めた絵は R 遮蔽・G 粗さなので、遮蔽と金属と粗さの両方に置く。金属 0 なので B の高さは効かない）、
    // 上向きの面に苔、小川の水面のいちばん低い所より下を濡らす
    rocks.m_material->SetBaseColorTexture(assets.LoadTexture(kTerrainRockBaseColorPath));
    rocks.m_material->SetNormalTexture(assets.LoadTexture(kTerrainRockNormalPath, Engine::TextureColorSpace::Data));
    rocks.m_material->SetMetallicRoughnessTexture(assets.LoadTexture(kTerrainRockSurfacePath, Engine::TextureColorSpace::Data));
    rocks.m_material->SetOcclusionTexture(assets.LoadTexture(kTerrainRockSurfacePath, Engine::TextureColorSpace::Data));
    rocks.m_material->SetTriplanar(kVegetationRockTileSize);
    Engine::MaterialMossSettings moss;
    moss.m_amount = kVegetationRockMossAmount;
    rocks.m_material->SetMoss(moss);
    rocks.m_material->SetWetBelow(kTerrainSamplePosition.y + m_meshes.m_streamLowestWaterLevel, kVegetationRockWetFade);
    if (const std::optional<std::uint32_t> type = plants.AddMeshType(rocks)) {
        plants.SetInstances(*type, m_meshes.m_vegetationRocks);
    }
    Engine::VegetationMeshTypeDesc bushes;
    bushes.m_variants.emplace_back().m_lodMeshes[0] = m_meshes.m_vegetationBushMesh;
    bushes.m_maxDistance = kVegetationBushMaxDistance;
    bushes.m_shouldCastShadows = true; // 低木は影を落とす（草木の影。b③。石は小さいので落とさない）
    bushes.m_windBend = 1.0f;          // 風で揺らす（根元を動かさず、上ほど風下へ。b③ の風。風は VegetationComponent の既定のそよ風）
    bushes.m_material = std::make_shared<Engine::Material>(m_pbrShader, kVegetationBushColor);
    bushes.m_material->SetRoughness(kVegetationBushRoughness);
    if (const std::optional<std::uint32_t> type = plants.AddMeshType(bushes)) {
        plants.SetInstances(*type, m_meshes.m_vegetationBushes);
    }

    // 小川の水面（9e2w の c⑧）: 地形の見本の子に、川の線から作った点の水面を置く（地形と一緒に J で出し入れする。格子はワールドに置くので、地形の位置を足す）
    if (!m_meshes.m_streamWaterSamples.empty()) {
        Engine::GameObject& streamWater = CreateObject("StreamWater");
        streamWater.GetTransform().SetParent(&terrain.GetTransform(), false);
        Engine::WaterSurface& water = streamWater.AddComponent<Engine::WaterSurface>();
        Engine::WaterGridDesc grid;
        grid.m_origin = kTerrainSamplePosition;
        grid.m_cellSize = kTerrainSampleCellSize;
        grid.m_width = kTerrainSampleSampleCount;
        grid.m_height = kTerrainSampleSampleCount;
        std::vector<Engine::WaterSample> samples = m_meshes.m_streamWaterSamples;
        for (Engine::WaterSample& sample : samples) {
            sample.m_surfaceHeight += kTerrainSamplePosition.y;
        }
        if (water.SetGrid(grid)) {
            static_cast<void>(water.SetSamples(samples));
        }
    }
    // 小川の滝（9e2w の c⑤）: 地形の見本の子に、滝の印ごとに 1 つ置く（値はワールドに置くので、地形の位置を足す）
    for (std::size_t index = 0; index < m_meshes.m_streamWaterfalls.size(); ++index) {
        Engine::GameObject& fall = CreateObject(index == 0 ? std::string("StreamWaterfall") : "StreamWaterfall" + std::to_string(index + 1));
        fall.GetTransform().SetParent(&terrain.GetTransform(), false);
        Engine::WaterfallDesc desc = m_meshes.m_streamWaterfalls[index];
        // 物の位置は落ち口の真ん中（滝は Transform を使わないが、Scene の窓の F で寄れるように）
        fall.GetTransform().SetLocalPosition((desc.m_lipStart + desc.m_lipEnd) * 0.5f);
        desc.m_lipStart += kTerrainSamplePosition;
        desc.m_lipEnd += kTerrainSamplePosition;
        desc.m_poolHeight += kTerrainSamplePosition.y;
        fall.AddComponent<Engine::Waterfall>().SetDesc(desc);
    }

    // 川霧（天気の見た目の w3）
    CreateStreamFog(terrain);
    // 斜面の野火（天気の見た目の w5）
    CreateWildfire(terrain);
    // 滝つぼの水しぶき（R の水しぶき）
    CreateStreamSpray(terrain);

    terrain.SetActive(kTerrainSampleStartActive);
    m_terrainSample = terrain.GetHandle();
}

void DemoScene::CreatePbrSamples() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 見本は空の親の子にして、親だけを止める・動かす（操作 TogglePbrSamples（B）。止めた物は描かれない）。親は原点のままなので、子の位置はワールドの位置
    Engine::GameObject& samples = CreateObject("PbrSamples");

    // 粗さ × 金属の球の列（上の段が金属、下の段が金属でない物。左から粗さが大きくなる）。テクスチャは貼らず、Material の値だけで変える
    const Engine::Vector3 sphereScale(kPbrSampleSphereScale, kPbrSampleSphereScale, kPbrSampleSphereScale);
    for (std::size_t row = 0; row < 2; ++row) {
        const bool isMetal = row == 1;
        for (std::size_t column = 0; column < kPbrSampleRoughnesses.size(); ++column) {
            Engine::GameObject& sphere = CreateObject(std::format("PbrSphere{}{}", isMetal ? "Metal" : "Dielectric", column));
            Engine::Transform& transform = sphere.GetTransform();
            transform.SetParent(&samples.GetTransform(), false);
            const float x = (static_cast<float>(column) - static_cast<float>(kPbrSampleRoughnesses.size() - 1) * 0.5f) * kPbrSampleSpacing;
            transform.SetLocalPosition(kPbrSampleLowerRowCenter + Engine::Vector3(x, isMetal ? kPbrSampleRowHeight : 0.0f, 0.0f));
            transform.SetLocalScale(sphereScale);
            Engine::MeshRenderer& renderer = sphere.AddComponent<Engine::MeshRenderer>();
            renderer.SetMesh(m_meshes.m_sphere);
            auto material = std::make_shared<Engine::Material>(m_pbrShader, isMetal ? kPbrSampleMetalColor : kPbrSampleDielectricColor);
            material->SetMetallic(isMetal ? 1.0f : 0.0f);
            material->SetRoughness(kPbrSampleRoughnesses[column]);
            renderer.SetMaterial(std::move(material));
        }
    }

    // 濡れの見本（濡れの仕組みの wt0）: 金属でない段の下の列（左から濡れ 0〜1）と、その両の端の外の Lit と Toon の球（濡れ 1）
    const auto createWetSphere = [&](std::string name, float x, std::shared_ptr<Engine::Material> material, float wetness) {
        Engine::GameObject& sphere = CreateObject(std::move(name));
        Engine::Transform& transform = sphere.GetTransform();
        transform.SetParent(&samples.GetTransform(), false);
        transform.SetLocalPosition(kPbrSampleLowerRowCenter + Engine::Vector3(x, -kPbrSampleRowHeight, 0.0f));
        transform.SetLocalScale(sphereScale);
        Engine::MeshRenderer& renderer = sphere.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(m_meshes.m_sphere);
        renderer.SetMaterial(std::move(material));
        Engine::Wetness& wet = sphere.AddComponent<Engine::Wetness>();
        wet.SetWetness(wetness);
        wet.SetDryingEnabled(false);
        wet.SetRainExposure(0.0f);
    };
    for (std::size_t column = 0; column < kWetSampleWetnesses.size(); ++column) {
        const float x = (static_cast<float>(column) - static_cast<float>(kWetSampleWetnesses.size() - 1) * 0.5f) * kPbrSampleSpacing;
        auto material = std::make_shared<Engine::Material>(m_pbrShader, kPbrSampleDielectricColor);
        material->SetRoughness(kWetSampleRoughness);
        createWetSphere(std::format("WetSphere{}", column), x, std::move(material), kWetSampleWetnesses[column]);
    }
    const float wetEdgeX = (static_cast<float>(kWetSampleWetnesses.size() - 1) * 0.5f + 1.0f) * kPbrSampleSpacing;
    createWetSphere("WetLitSphere", -wetEdgeX, std::make_shared<Engine::Material>(m_litShader, kWetSampleLitColor), 1.0f);
    createWetSphere("WetToonSphere", wetEdgeX, std::make_shared<Engine::Material>(m_toonShader, kWetSampleToonColor), 1.0f);
    // シャワー（濡れの仕組みの wt1）: 回る軸の子の球が、円の上の端で濡らす箱を通る
    Engine::GameObject& showerPivot = CreateObject("ShowerPivot");
    showerPivot.GetTransform().SetParent(&samples.GetTransform(), false);
    showerPivot.GetTransform().SetLocalPosition(kShowerOrbitCenter);
    showerPivot.AddComponent<Spinner>(Engine::Vector3::Forward(), Engine::Math::ToRadians(kShowerOrbitDegrees));
    Engine::GameObject& showerSphere = CreateObject("ShowerSphere");
    showerSphere.GetTransform().SetParent(&showerPivot.GetTransform(), false);
    showerSphere.GetTransform().SetLocalPosition(Engine::Vector3(kShowerOrbitRadius, 0.0f, 0.0f));
    showerSphere.GetTransform().SetLocalScale(sphereScale * 0.6f);
    Engine::MeshRenderer& showerRenderer = showerSphere.AddComponent<Engine::MeshRenderer>();
    showerRenderer.SetMesh(m_meshes.m_sphere);
    auto showerMaterial = std::make_shared<Engine::Material>(m_pbrShader, kShowerSphereColor);
    showerMaterial->SetRoughness(kWetSampleRoughness);
    showerRenderer.SetMaterial(std::move(showerMaterial));
    Engine::Wetness& showerWetness = showerSphere.AddComponent<Engine::Wetness>();
    showerWetness.SetDryingTime(kShowerDryingTime);
    showerWetness.SetRainExposure(0.0f);
    showerWetness.SetFlowEnabled(true); // 頂点の水と流れ（シャワーで濡れた水が、球の下へ流れて溜まる。濡れの仕組みの wt2）
    Engine::GameObject& showerBox = CreateObject("ShowerBox");
    showerBox.GetTransform().SetParent(&samples.GetTransform(), false);
    showerBox.GetTransform().SetLocalPosition(kShowerOrbitCenter + Engine::Vector3(0.0f, kShowerOrbitRadius, 0.0f));
    Engine::WetnessVolume& shower = showerBox.AddComponent<Engine::WetnessVolume>();
    shower.SetSize(kShowerBoxSize);
    shower.SetWettingRate(kShowerWettingRate);

    // 材質の違う濡れの見本（濡れの仕組みの wt5）: 濡れの列の下の列
    for (std::size_t column = 0; column < kWetMaterialSamples.size(); ++column) {
        const WetMaterialSample& sample = kWetMaterialSamples[column];
        const float x = (static_cast<float>(column) - static_cast<float>(kWetMaterialSamples.size() - 1) * 0.5f) * kPbrSampleSpacing;
        Engine::GameObject& sphere = CreateObject(sample.m_name);
        sphere.GetTransform().SetParent(&samples.GetTransform(), false);
        sphere.GetTransform().SetLocalPosition(kPbrSampleLowerRowCenter + Engine::Vector3(x, -2.0f * kPbrSampleRowHeight, 0.0f));
        sphere.GetTransform().SetLocalScale(sphereScale);
        auto material = std::make_shared<Engine::Material>(m_pbrShader, sample.m_color);
        material->SetRoughness(sample.m_roughness);
        material->SetMetallic(sample.m_metallic);
        material->SetWetnessResponse(sample.m_response);
        Engine::MeshRenderer& renderer = sphere.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(m_meshes.m_sphere);
        renderer.SetMaterial(std::move(material));
        Engine::Wetness& wet = sphere.AddComponent<Engine::Wetness>();
        wet.SetWetness(1.0f);
        wet.SetDryingEnabled(false);
        wet.SetRainExposure(0.0f);
    }

    // 流れの見本の人形（濡れの仕組みの wt5）: 手を振る人形の写しに流れを付け、シャワーの箱の中に置く
    Engine::GameObject& wetDoll = CreatePmxDoll("WetDoll", kWetDollPosition);
    wetDoll.GetTransform().SetParent(&samples.GetTransform(), true);
    Engine::Wetness& dollWetness = wetDoll.AddComponent<Engine::Wetness>();
    dollWetness.SetFlowEnabled(true);
    dollWetness.SetRainExposure(0.0f);
    if (const Engine::MeshRenderer* dollRenderer = wetDoll.FindComponent<Engine::MeshRenderer>(); dollRenderer != nullptr && dollRenderer->FindMesh() != nullptr) {
        // 箱は人形の全部を囲む（休みの姿勢の境界の箱から。人形は大きさ 1 のまま置くので、モデルの空間の長さがワールドの長さ。カメラへ向けて y の周りに
        // 回すので、横の大きさは x と z の大きい方にする）
        const Engine::Vector3 boundsMin = dollRenderer->FindMesh()->GetLocalBoundsMin();
        const Engine::Vector3 boundsMax = dollRenderer->FindMesh()->GetLocalBoundsMax();
        const Engine::Vector3 extent = boundsMax - boundsMin;
        const float width = std::max(extent.x, extent.z);
        Engine::GameObject& dollShowerBox = CreateObject("WetDollShower");
        dollShowerBox.GetTransform().SetParent(&samples.GetTransform(), false);
        dollShowerBox.GetTransform().SetLocalPosition(kWetDollPosition + Engine::Vector3(0.0f, (boundsMin.y + boundsMax.y) * 0.5f, 0.0f));
        Engine::WetnessVolume& dollShower = dollShowerBox.AddComponent<Engine::WetnessVolume>();
        dollShower.SetSize(Engine::Vector3(width, extent.y, width) * kWetDollShowerMargin);
        dollShower.SetWettingRate(kWetDollShowerWettingRate);
    }

    // 出っ張りの板: 法線マップ、金属と粗さ（G が粗さ、B が金属）、遮蔽（R）の 3 つのデータの絵を貼る（金属と粗さは、テクスチャの値をそのまま使う）
    Engine::GameObject& board = CreateObject("PbrBumpBoard");
    Engine::Transform& boardTransform = board.GetTransform();
    boardTransform.SetParent(&samples.GetTransform(), false);
    boardTransform.SetLocalPosition(kPbrBoardPosition);
    boardTransform.SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kPbrBoardTiltDegrees)));
    boardTransform.SetLocalScale(Engine::Vector3(kPbrBoardSize, 1.0f, kPbrBoardSize));
    Engine::MeshRenderer& boardRenderer = board.AddComponent<Engine::MeshRenderer>();
    boardRenderer.SetMesh(m_meshes.m_plane);
    auto boardMaterial = std::make_shared<Engine::Material>(m_pbrShader, kPbrBoardColor);
    boardMaterial->SetNormalTexture(assets.LoadTexture(kPbrBumpNormalTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetMetallicRoughnessTexture(assets.LoadTexture(kPbrBumpMetallicRoughnessTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetOcclusionTexture(assets.LoadTexture(kPbrBumpOcclusionTexturePath, Engine::TextureColorSpace::Data));
    boardMaterial->SetMetallic(1.0f);
    boardMaterial->SetRoughness(1.0f);
    boardRenderer.SetMaterial(std::move(boardMaterial));

    // 発光の球: 発光の色 × 縞のテクスチャ（色の絵）× 発光の強さを足す（球の UV の v は上から下なので、縞は緯度の帯になる）
    Engine::GameObject& emissive = CreateObject("PbrEmissiveSphere");
    Engine::Transform& emissiveTransform = emissive.GetTransform();
    emissiveTransform.SetParent(&samples.GetTransform(), false);
    emissiveTransform.SetLocalPosition(kPbrEmissivePosition);
    emissiveTransform.SetLocalScale(Engine::Vector3(kPbrEmissiveScale, kPbrEmissiveScale, kPbrEmissiveScale));
    Engine::MeshRenderer& emissiveRenderer = emissive.AddComponent<Engine::MeshRenderer>();
    emissiveRenderer.SetMesh(m_meshes.m_sphere);
    auto emissiveMaterial = std::make_shared<Engine::Material>(m_pbrShader, kPbrEmissiveBaseColor);
    emissiveMaterial->SetRoughness(kPbrEmissiveRoughness);
    emissiveMaterial->SetEmissiveColor(kPbrEmissiveColor);
    emissiveMaterial->SetEmissiveTexture(assets.LoadTexture(kPbrEmissiveTexturePath));
    emissiveMaterial->SetEmissionStrength(kPbrEmissiveStrength);
    emissiveRenderer.SetMaterial(std::move(emissiveMaterial));

    // glTF の PBR の見本（9e1b の ④）: 材質の値（基本色、金属と粗さ、法線マップ、遮蔽）は .glb から入る。回して、面ごとの凹凸の向きを見せる
    Engine::GameObject& gltfPbr = CreateModelObject("GltfPbr", kGltfPbrPosition, assets.LoadModel(kGltfPbrModelPath, m_pbrShader));
    gltfPbr.GetTransform().SetParent(&samples.GetTransform(), false);
    gltfPbr.GetTransform().SetLocalScale(Engine::Vector3(kGltfPbrScale, kGltfPbrScale, kGltfPbrScale));
    gltfPbr.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kGltfPbrSpinDegrees));

    samples.SetActive(kPbrSamplesStartActive);
    m_pbrSamples = samples.GetHandle();
}

void DemoScene::CreateComputeSamples() {
    // 計算の自己確かめ（いつも置く。読み込んでから 3 回目の Update で頼みを積み、読み戻して CPU の答えと比べる。描かないので絵は変わらない。Debug の停止の間は Update が
    // 呼ばれないので、再生してから流れる）
    CreateObject("ComputeSelfCheck").AddComponent<ComputeSelfCheck>();

    // 熱の広がりの板: 見本は空の親の子にして、親だけを止める・動かす（操作 ToggleComputeSamples（H）。止めた物は描かれず、Update も呼ばれないので計算も流れない）
    Engine::GameObject& samples = CreateObject("ComputeSamples");
    Engine::ShaderDesc desc;
    desc.m_vertexShader = kHeatGridVertexShaderPath;
    desc.m_pixelShader = kHeatGridPixelShaderPath;
    // 読めなければ（Error は LoadShader が出す）、板を置かない
    if (std::shared_ptr<Engine::Shader> shader = GetServices().GetAssetManager().LoadShader(desc)) {
        Engine::GameObject& plate = CreateObject("HeatGridPlate");
        Engine::Transform& transform = plate.GetTransform();
        transform.SetParent(&samples.GetTransform(), false);
        transform.SetLocalPosition(kHeatPlatePosition);
        transform.SetLocalRotation(Engine::Quaternion::FromAxisAngle(Engine::Vector3::Right(), Engine::Math::ToRadians(kHeatPlateTiltDegrees)));
        transform.SetLocalScale(Engine::Vector3(kHeatPlateSize, 1.0f, kHeatPlateSize));
        Engine::MeshRenderer& renderer = plate.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(m_meshes.m_plane);
        // 色は PS が格子の値から決める（基本色は使わない）。Scene の窓で裏から見ても格子が見えるように、両面にする
        auto material = std::make_shared<Engine::Material>(std::move(shader), Engine::Vector4(1.0f, 1.0f, 1.0f, 1.0f));
        material->SetDoubleSided(true);
        renderer.SetMaterial(material);
        // HeatGridSample が毎フレーム、同じ Material の g_custom[0] に今の格子の枡の番号と大きさを書く
        plate.AddComponent<HeatGridSample>(std::move(material));
    }
    samples.SetActive(kComputeSamplesStartActive);
    m_computeSamples = samples.GetHandle();
}

void DemoScene::CreateParticles() {
    // 火花: 上へ細く噴き、重力で落ちながら小さく暗くなる（加算。重なった所が明るい）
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

    // 煙: ゆっくり昇りながら大きくなり、薄れて消える（アルファ。ParticlePass が遠い粒から描く）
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

void DemoScene::CreateAudioDemo(Engine::GameObject& camera, Engine::GameObject& humSource) {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    // 聞き手はカメラ（3D の音の左右と距離は、カメラの位置と向きで決まる）
    camera.AddComponent<Engine::AudioListener>();

    // BGM: BGM のバスで、ループで鳴らす（OnLoad の後の最初のフレームの OnStart で鳴り始める）
    Engine::GameObject& bgmPlayer = CreateObject("BgmPlayer");
    Engine::AudioSource& bgm = bgmPlayer.AddComponent<Engine::AudioSource>();
    bgm.SetClip(assets.LoadSound(kDemoBgmPath));
    bgm.SetBus(Engine::AudioBus::Music);
    bgm.SetVolume(0.3f);
    bgm.SetLooping(true);
    bgm.SetPlayOnStart(true);

    // うなり: 回る子の立方体から 3D で鳴らす（1 m までは減らず、20 m で聞こえなくなる）
    Engine::AudioSource& hum = humSource.AddComponent<Engine::AudioSource>();
    hum.SetClip(assets.LoadSound(kDemoHumPath));
    hum.SetVolume(0.6f);
    hum.SetLooping(true);
    hum.SetSpatial(true);
    hum.SetDistanceRange(1.0f, 20.0f);
    hum.SetPlayOnStart(true);

    // Space の効果音（OnUpdate で AudioSystem::PlayOneShot に渡す）
    m_beepSound = assets.LoadSound(kDemoBeepPath);
}

void DemoScene::CreateShapeSamples() {
    Engine::AssetManager& assets = GetServices().GetAssetManager();
    const std::shared_ptr<Engine::Texture> checker = assets.LoadTexture(kCheckerTexturePath);

    // 球: 市松の左上の暗いマスで、UV の向きが分かる（継ぎ目は +Z の奥の側）
    Engine::GameObject& sphere = CreateObject("SampleSphere");
    sphere.GetTransform().SetLocalPosition(kSampleSpherePosition);
    Engine::MeshRenderer& sphereRenderer = sphere.AddComponent<Engine::MeshRenderer>();
    sphereRenderer.SetMesh(m_meshes.m_sphere);
    auto sphereMaterial = std::make_shared<Engine::Material>(m_litShader, kSampleSphereColor);
    sphereMaterial->SetBaseColorTexture(checker);
    sphereRenderer.SetMaterial(std::move(sphereMaterial));

    // 円柱: Toon と輪郭線。側面はなめらかにつながるが、蓋の縁は法線が分かれる。輪郭線を平均した法線で押し出すので、蓋の縁でも殻が割れない
    // （off にすると、そこで殻が割れ、見る向きによっては線が欠ける。README の「基本形状」）
    Engine::GameObject& cylinder = CreateObject("SampleCylinder");
    cylinder.GetTransform().SetLocalPosition(kSampleCylinderPosition);
    Engine::MeshRenderer& cylinderRenderer = cylinder.AddComponent<Engine::MeshRenderer>();
    cylinderRenderer.SetMesh(m_meshes.m_cylinder);
    auto cylinderMaterial = std::make_shared<Engine::Material>(m_toonShader, kSampleCylinderColor);
    cylinderMaterial->SetToonTexture(assets.LoadTexture(kToonRampTexturePath));
    cylinderMaterial->SetOutlineEnabled(true);
    cylinderMaterial->SetOutlineColor(kSampleCylinderOutlineColor);
    cylinderMaterial->SetOutlineSize(kSampleCylinderOutlineSize);
    cylinderMaterial->SetOutlineAveragedNormalsEnabled(true);
    cylinderRenderer.SetMaterial(std::move(cylinderMaterial));

    // トーラス: ゆっくり回し、u の継ぎ目（+Z の側）と市松の流れが見えるようにする
    Engine::GameObject& torus = CreateObject("SampleTorus");
    torus.GetTransform().SetLocalPosition(kSampleTorusPosition);
    Engine::MeshRenderer& torusRenderer = torus.AddComponent<Engine::MeshRenderer>();
    torusRenderer.SetMesh(m_meshes.m_torus);
    auto torusMaterial = std::make_shared<Engine::Material>(m_litShader, kSampleTorusColor);
    torusMaterial->SetBaseColorTexture(checker);
    torusRenderer.SetMaterial(std::move(torusMaterial));
    torus.AddComponent<Spinner>(Engine::Vector3::Up(), Engine::Math::ToRadians(kSampleTorusSpinDegrees));
}

void DemoScene::CreatePunctualLights() {
    // 点光源: Transform の位置から全部の向きへ、届く範囲まで光る（Lit はランバート、Toon はトゥーンのランプで陰が付く。影は落とさない）
    Engine::GameObject& pointObject = CreateObject("PointLight");
    m_pointLight = pointObject.GetHandle();
    pointObject.GetTransform().SetLocalPosition(kPointLightPosition);
    Engine::LightComponent& point = pointObject.AddComponent<Engine::LightComponent>();
    point.SetType(Engine::LightType::Point);
    point.SetColor(kPointLightColor);
    point.SetIntensity(kPointLightIntensity);
    point.SetRange(kPointLightRange);

    // スポット: 前（+Z）の向きの円錐へ光る。照らす先へ向ける（ほぼ真下なので、上の向きの手がかりは +Z にする）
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

void DemoScene::CreateManyLights() {
    // 見本は、空の GameObject に ManyLightsSample を付けて、その GameObject だけを止める・動かす（操作 ToggleManyLights（I）。止めている間は、子の光も集められない。
    // 光の GameObject は、ManyLightsSample が、最初に動いたときに子として作る。止めたままなら 1 つも作らない）
    Engine::GameObject& manyLights = CreateObject("ManyLights");
    manyLights.AddComponent<ManyLightsSample>(kManyLightsAreaMin, kManyLightsAreaMax, kManyLightsCount);
    manyLights.SetActive(kManyLightsStartActive);
    m_manyLights = manyLights.GetHandle();
}

void DemoScene::CreateDarkRoom() {
    // 見本は、空の GameObject DarkRoom の子に置き、DarkRoom だけを止める・動かす（操作 ToggleDarkRoom（N））
    Engine::GameObject& darkRoom = CreateObject("DarkRoom");
    const auto addBox = [this, &darkRoom](std::string_view name, const Engine::Vector3& center, const Engine::Vector3& size, const Engine::Vector4& color) {
        Engine::GameObject& box = CreateObject(std::string(name));
        Engine::Transform& transform = box.GetTransform();
        transform.SetParent(&darkRoom.GetTransform(), false);
        transform.SetLocalPosition(center);
        transform.SetLocalScale(size);
        Engine::MeshRenderer& renderer = box.AddComponent<Engine::MeshRenderer>();
        renderer.SetMesh(m_meshes.m_cube);
        renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, color));
    };
    // 6 枚の壁（床、天井、左右、前後）。立方体の物の外側の面が、部屋の内側を向く（裏の面を切っても、中から見える）
    const Engine::Vector3 center = (kDarkRoomMin + kDarkRoomMax) * 0.5f;
    const Engine::Vector3 size = kDarkRoomMax - kDarkRoomMin;
    const float half = kDarkRoomWallThickness * 0.5f;
    addBox("DarkRoomFloor", Engine::Vector3(center.x, kDarkRoomMin.y - half, center.z), Engine::Vector3(size.x, kDarkRoomWallThickness, size.z), kDarkRoomWallColor);
    addBox("DarkRoomCeiling", Engine::Vector3(center.x, kDarkRoomMax.y + half, center.z), Engine::Vector3(size.x, kDarkRoomWallThickness, size.z), kDarkRoomWallColor);
    addBox("DarkRoomWallLeft", Engine::Vector3(kDarkRoomMin.x - half, center.y, center.z), Engine::Vector3(kDarkRoomWallThickness, size.y, size.z), kDarkRoomWallColor);
    addBox("DarkRoomWallRight", Engine::Vector3(kDarkRoomMax.x + half, center.y, center.z), Engine::Vector3(kDarkRoomWallThickness, size.y, size.z), kDarkRoomWallColor);
    addBox("DarkRoomWallBack", Engine::Vector3(center.x, center.y, kDarkRoomMin.z - half), Engine::Vector3(size.x, size.y, kDarkRoomWallThickness), kDarkRoomWallColor);
    addBox("DarkRoomWallFront", Engine::Vector3(center.x, center.y, kDarkRoomMax.z + half), Engine::Vector3(size.x, size.y, kDarkRoomWallThickness), kDarkRoomWallColor);
    addBox("DarkRoomBox", kDarkRoomBoxPosition, Engine::Vector3(kDarkRoomBoxSize, kDarkRoomBoxSize, kDarkRoomBoxSize), kDarkRoomBoxColor);
    // 懐中電灯（スポット。影は落とさない）
    Engine::GameObject& flashlight = CreateObject("Flashlight");
    flashlight.GetTransform().SetParent(&darkRoom.GetTransform(), false);
    flashlight.GetTransform().SetLocalPosition(kFlashlightPosition);
    flashlight.GetTransform().SetLocalRotation(Engine::Quaternion::LookRotation(kFlashlightTarget - kFlashlightPosition, Engine::Vector3::Up()));
    Engine::LightComponent& light = flashlight.AddComponent<Engine::LightComponent>();
    light.SetType(Engine::LightType::Spot);
    light.SetColor(kFlashlightColor);
    light.SetIntensity(kFlashlightIntensity);
    light.SetRange(kFlashlightRange);
    light.SetSpotAngle(Engine::Math::ToRadians(kFlashlightAngleDegrees));
    light.SetSpotInnerAngle(Engine::Math::ToRadians(kFlashlightInnerAngleDegrees));
    darkRoom.SetActive(kDarkRoomStartActive);
    m_darkRoom = darkRoom.GetHandle();
    ApplyDarkRoomCamera(kDarkRoomStartActive);
}

void DemoScene::ApplyDarkRoomCamera(bool isDarkRoomActive) {
    if (Engine::GameObject* camera = Resolve(m_mainCamera); camera != nullptr) {
        Engine::CameraComponent& component = camera->GetComponent<Engine::CameraComponent>();
        component.SetAutoExposureEnabled(isDarkRoomActive);
        component.SetNightTintStrength(isDarkRoomActive ? kDarkRoomNightTintStrength : 0.0f);
    }
}

void DemoScene::CreateUiDemo() {
    // 画面に重ねる 2D の四角（UiImage）。置き方の単位は基準の解像度（Scene の UI の設定。既定の 1280 × 720）の画素で、y は上向き。
    // 窓の大きさが変わると、画面の端へのアンカーを保ったまま、同じ倍率で拡大する（README の「2D / UI（画面の画像）」）
    // 下の帯: アンカーの最小と最大を左下と右下にして、下の端に横いっぱいに伸ばす
    Engine::GameObject& bar = CreateObject("UiBottomBar");
    Engine::UiImage& barImage = bar.AddComponent<Engine::UiImage>();
    barImage.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(1.0f, 0.0f));
    barImage.SetPivot(Engine::Vector2(0.5f, 0.0f));
    barImage.SetSizeDelta(Engine::Vector2(0.0f, kUiBottomBarHeight));
    barImage.SetColor(kUiBottomBarColor);

    // 字（UiText）の字体。見本の流れの SceneFlow が持つ Yu Gothic UI（GameMain が 1 回 LoadFont した物。Scene を切り替えても字のアトラスを作り直さない。
    // 無い PC では nullptr で、字は出ない。ほかの UI は動く。8e の ④）
    const std::shared_ptr<Engine::Font>& font = m_flow->GetUiFont();

    // 左上の板と、その中の字（同じ GameObject。下のボタンで、GameObject ごと出し入れする）
    Engine::GameObject& panel = CreateObject("UiPanel");
    Engine::UiImage& panelImage = panel.AddComponent<Engine::UiImage>();
    panelImage.SetAnchors(Engine::Vector2(0.0f, 1.0f), Engine::Vector2(0.0f, 1.0f));
    panelImage.SetPivot(Engine::Vector2(0.0f, 1.0f));
    panelImage.SetAnchoredPosition(kUiPanelPosition);
    panelImage.SetSizeDelta(kUiPanelSize);
    panelImage.SetColor(kUiPanelColor);
    // 板の内側に余白を空けて、折り返しと禁則の見本の文を置く（層の中の順を 1 にして、板より上に描く）
    Engine::UiText& panelText = panel.AddComponent<Engine::UiText>();
    panelText.SetAnchors(Engine::Vector2(0.0f, 1.0f), Engine::Vector2(0.0f, 1.0f));
    panelText.SetPivot(Engine::Vector2(0.0f, 1.0f));
    panelText.SetAnchoredPosition(kUiPanelPosition + Engine::Vector2(kUiPanelTextMargin, -kUiPanelTextMargin));
    panelText.SetSizeDelta(kUiPanelSize - Engine::Vector2(kUiPanelTextMargin * 2.0f, kUiPanelTextMargin * 2.0f));
    panelText.SetFont(font);
    panelText.SetFontSize(kUiPanelFontSize);
    panelText.SetText(L"この左上の暗い板です。下のボタンで、この板と字を出し入れします。");
    panelText.SetOrderInLayer(1);

    // 帯の上の真ん中のボタン（層の中の順を 1 にして、帯より上に描く）。左クリックで、左上の板と字を出し入れする（UiToggleButton）
    Engine::GameObject& button = CreateObject("UiButton");
    Engine::UiImage& buttonImage = button.AddComponent<Engine::UiImage>();
    buttonImage.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
    buttonImage.SetPivot(Engine::Vector2(0.5f, 0.0f));
    buttonImage.SetAnchoredPosition(kUiButtonPosition);
    buttonImage.SetSizeDelta(kUiButtonSize);
    buttonImage.SetColor(kUiButtonColor);
    buttonImage.SetOrderInLayer(1);
    button.AddComponent<UiToggleButton>(panel.GetHandle(), kUiButtonPressedColor);
    // ボタンの字: ボタンと同じ置き方の UiText（別の GameObject。層の中の順を 2 にして、ボタンより上に描く）を、真ん中と真ん中の揃えで置く
    Engine::GameObject& buttonLabel = CreateObject("UiButtonLabel");
    Engine::UiText& buttonText = buttonLabel.AddComponent<Engine::UiText>();
    buttonText.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
    buttonText.SetPivot(Engine::Vector2(0.5f, 0.0f));
    buttonText.SetAnchoredPosition(kUiButtonPosition);
    buttonText.SetSizeDelta(kUiButtonSize);
    buttonText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    buttonText.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
    buttonText.SetFont(font);
    buttonText.SetFontSize(kUiButtonFontSize);
    buttonText.SetText(L"板を出し入れ");
    buttonText.SetOrderInLayer(2);

    // 上の真ん中の題名: 白い字に黒の縁取り。折り返さない
    Engine::GameObject& title = CreateObject("UiTitle");
    Engine::UiText& titleText = title.AddComponent<Engine::UiText>();
    titleText.SetAnchors(Engine::Vector2(0.5f, 1.0f), Engine::Vector2(0.5f, 1.0f));
    titleText.SetPivot(Engine::Vector2(0.5f, 1.0f));
    titleText.SetAnchoredPosition(kUiTitlePosition);
    titleText.SetSizeDelta(kUiTitleSize);
    titleText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    titleText.SetWrapEnabled(false);
    titleText.SetFont(font);
    titleText.SetFontSize(kUiTitleFontSize);
    titleText.SetOutlineColor(Engine::Vector4(0.0f, 0.0f, 0.0f, 1.0f));
    titleText.SetOutlineWidth(kUiTitleOutlineWidth);
    titleText.SetText(L"DirectX12 Framework のデモ");

    // 右上のアイコン: Checker.png の左上の 4 分の 1 を、絵の画素の大きさのまま（SetNativeSize。倍率 1 の画面で 128 × 128）、少し回して置く
    Engine::GameObject& icon = CreateObject("UiIcon");
    Engine::UiImage& iconImage = icon.AddComponent<Engine::UiImage>();
    iconImage.SetTexture(GetServices().GetAssetManager().LoadTexture(kCheckerTexturePath));
    iconImage.SetUvRect(kUiIconUvRect);
    iconImage.SetAnchors(Engine::Vector2(1.0f, 1.0f), Engine::Vector2(1.0f, 1.0f));
    iconImage.SetNativeSize();
    iconImage.SetAnchoredPosition(kUiIconPosition);
    iconImage.SetRotation(Engine::Math::ToRadians(kUiIconRotationDegrees));
}

void DemoScene::CreateUiSamples() {
    // UI の 9 スライスと入れ子の見本（9e4b）。空の親 UiSamples の子にして、親だけを止める・動かす（操作 ToggleUiSamples（U）。止めた物は描かれない）。
    // 空の親は UI を持たないので、パネルの UI の親は画面。パネルの子の UI は、パネルの四角の中に置く（アンカーはパネルに対する割合。パネルの回転と大きさが効く）
    Engine::GameObject& samples = CreateObject("UiSamples");
    const auto createChild = [this](Engine::GameObject& parent, std::string name) -> Engine::GameObject& {
        Engine::GameObject& child = CreateObject(std::move(name));
        child.GetTransform().SetParent(&parent.GetTransform(), false);
        return child;
    };
    const std::shared_ptr<Engine::Texture> frameTexture = GetServices().GetAssetManager().LoadTexture(kUiFrameTexturePath);
    const std::shared_ptr<Engine::Font>& font = m_flow->GetUiFont();
    Engine::UiNineSlice slice;
    slice.m_left = kUiFrameBorder;
    slice.m_top = kUiFrameBorder;
    slice.m_right = kUiFrameBorder;
    slice.m_bottom = kUiFrameBorder;

    // パネル: 右の真ん中に、枠の絵を 9 スライスで伸ばす（窓の大きさを変えても、角の丸みと線の太さは伸びない）
    Engine::GameObject& panel = createChild(samples, "UiSamplePanel");
    Engine::UiImage& panelImage = panel.AddComponent<Engine::UiImage>();
    panelImage.SetTexture(frameTexture);
    panelImage.SetNineSlice(slice);
    panelImage.SetAnchors(Engine::Vector2(1.0f, 0.5f), Engine::Vector2(1.0f, 0.5f));
    panelImage.SetPivot(Engine::Vector2(1.0f, 0.5f));
    panelImage.SetAnchoredPosition(kUiSamplePanelPosition);
    panelImage.SetSizeDelta(kUiSamplePanelSize);
    panelImage.SetColor(kUiSamplePanelColor);

    // 題名: パネルの上の辺に沿って伸びる字（アンカーはパネルの左上と右上。パネルの幅に合わせて伸びる）
    Engine::UiText& titleText = createChild(panel, "UiSampleTitle").AddComponent<Engine::UiText>();
    titleText.SetAnchors(Engine::Vector2(0.0f, 1.0f), Engine::Vector2(1.0f, 1.0f));
    titleText.SetPivot(Engine::Vector2(0.5f, 1.0f));
    titleText.SetAnchoredPosition(Engine::Vector2(0.0f, kUiSampleTitleTop));
    titleText.SetSizeDelta(Engine::Vector2(-kUiSampleTitleInset, kUiSampleTitleHeight));
    titleText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    titleText.SetWrapEnabled(false);
    titleText.SetFont(font);
    titleText.SetFontSize(kUiSampleTitleFontSize);
    titleText.SetText(L"9 スライスと入れ子（U で消す）");

    // 回る四角: パネルの真ん中の少し上。ゆっくり回り、グループの透明度で、子の字ごと薄くなったり戻ったりする（UiSpinSample）
    slice.m_borderScale = kUiSpinnerBorderScale;
    Engine::GameObject& spinner = createChild(panel, "UiSampleSpinner");
    Engine::UiImage& spinnerImage = spinner.AddComponent<Engine::UiImage>();
    spinnerImage.SetTexture(frameTexture);
    spinnerImage.SetNineSlice(slice);
    spinnerImage.SetAnchors(kUiSpinnerAnchor, kUiSpinnerAnchor);
    spinnerImage.SetSizeDelta(kUiSpinnerSize);
    spinnerImage.SetColor(kUiSpinnerColor);
    spinner.AddComponent<UiSpinSample>(kUiSpinnerTurnsPerSecond, kUiSpinnerFadePeriodSeconds, kUiSpinnerMinGroupAlpha);
    Engine::UiText& spinnerText = createChild(spinner, "UiSampleSpinnerLabel").AddComponent<Engine::UiText>();
    spinnerText.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(1.0f, 1.0f));
    spinnerText.SetSizeDelta(Engine::Vector2(0.0f, 0.0f));
    spinnerText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    spinnerText.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
    spinnerText.SetWrapEnabled(false);
    spinnerText.SetFont(font);
    spinnerText.SetFontSize(kUiSpinnerFontSize);
    spinnerText.SetText(L"入れ子の子");

    // ボタン: パネルの下の真ん中。左クリックで回る四角を出し入れする（UiToggleButton。当たりも、描くのと同じ入れ子の四角で見る）
    slice.m_borderScale = kUiSampleButtonBorderScale;
    Engine::GameObject& button = createChild(panel, "UiSampleButton");
    Engine::UiImage& buttonImage = button.AddComponent<Engine::UiImage>();
    buttonImage.SetTexture(frameTexture);
    buttonImage.SetNineSlice(slice);
    buttonImage.SetAnchors(Engine::Vector2(0.5f, 0.0f), Engine::Vector2(0.5f, 0.0f));
    buttonImage.SetPivot(Engine::Vector2(0.5f, 0.0f));
    buttonImage.SetAnchoredPosition(kUiSampleButtonPosition);
    buttonImage.SetSizeDelta(kUiSampleButtonSize);
    buttonImage.SetColor(kUiSampleButtonColor);
    button.AddComponent<UiToggleButton>(spinner.GetHandle(), kUiSampleButtonPressedColor);
    // ボタンの字: ボタンの UI の子で、ボタンいっぱいに真ん中の揃えで置く（入れ子なので、層の中の順を足さなくても、ボタンの後に描かれる）
    Engine::UiText& buttonText = createChild(button, "UiSampleButtonLabel").AddComponent<Engine::UiText>();
    buttonText.SetAnchors(Engine::Vector2(0.0f, 0.0f), Engine::Vector2(1.0f, 1.0f));
    buttonText.SetSizeDelta(Engine::Vector2(0.0f, 0.0f));
    buttonText.SetHorizontalAlignment(Engine::UiTextHorizontalAlignment::Center);
    buttonText.SetVerticalAlignment(Engine::UiTextVerticalAlignment::Middle);
    buttonText.SetWrapEnabled(false);
    buttonText.SetFont(font);
    buttonText.SetFontSize(kUiSampleButtonFontSize);
    buttonText.SetText(L"回る四角を出し入れ");

    samples.SetActive(kUiSamplesStartActive);
    m_uiSamples = samples.GetHandle();
}

void DemoScene::CreateShadowGround() {
    // 描くだけの平面（物理の床ではないので、物は止まらない。投げる立方体の道は避けてある）。影を落とさず、受けるだけにする。
    // 平面は片面（+Y が表）なので、地面の下からは見えない
    Engine::GameObject& ground = CreateObject("ShadowGround");
    ground.GetTransform().SetLocalPosition(kShadowGroundPosition);
    ground.GetTransform().SetLocalScale(kShadowGroundScale);
    Engine::MeshRenderer& renderer = ground.AddComponent<Engine::MeshRenderer>();
    renderer.SetMesh(m_meshes.m_plane);
    renderer.SetMaterial(std::make_shared<Engine::Material>(m_litShader, kShadowGroundColor));
    renderer.SetShadowCastingEnabled(false);
}
void DemoScene::SaveDemoState() {
    Engine::JsonValue data = Engine::JsonValue::MakeObject();
    // 有限でない値（JSON に書けない）は書かない（読むときと同じく、飛ばす）。カメラは動かさないので書かない（8c-2b。前の見本のセーブの "camera" は、読むときに飛ばす）
    Engine::JsonValue boxes = Engine::JsonValue::MakeArray();
    for (const Engine::GameObjectHandle& handle : m_stackBoxes) {
        const Engine::GameObject* box = Resolve(handle);
        if (box == nullptr || !Engine::IsFinite(box->GetTransform().GetWorldPosition()) || !Engine::IsFinite(box->GetTransform().GetLocalRotation())) {
            boxes.Add(nullptr); // 番号をそろえる（無い物と有限でない物。読むときは飛ばす）
            continue;
        }
        Engine::JsonValue boxJson = Engine::JsonValue::MakeObject();
        boxJson.Set("position", ToJsonArray(box->GetTransform().GetWorldPosition()));
        boxJson.Set("rotation", ToJsonArray(box->GetTransform().GetLocalRotation()));
        boxes.Add(std::move(boxJson));
    }
    data.Set("stack_boxes", std::move(boxes));
    data.Set("elapsed_seconds", m_elapsedSeconds);
    // 利用者のフォルダの demo_save.json に書く（前の物は demo_save.json.bak に残る。書けたら Info、書けなければ Error のログを SaveStore が出す）
    [[maybe_unused]] const bool isSaved = GetServices().GetSaveStore().TrySave(kDemoSaveName, kDemoSaveFormat, kDemoSaveVersion, std::move(data));
}

void DemoScene::LoadDemoState() {
    Engine::SaveStore& saveStore = GetServices().GetSaveStore();
    if (!saveStore.HasFile(kDemoSaveName)) {
        ENGINE_LOG_INFO("There is no demo save yet. Press SaveDemo (F6) to save.");
        return;
    }
    const std::optional<Engine::SaveDocument> document = saveStore.TryLoad(kDemoSaveName, kDemoSaveFormat);
    if (!document) {
        return; // 壊れていて .bak も読めないか、形式が違う（Error は SaveStore が出してある）
    }
    if (document->m_version != kDemoSaveVersion) {
        // 版の読み替えは Game の仕事（この見本は版 1 だけを読む）
        ENGINE_LOG_WARN(std::format("The demo save has the version {} but {} is expected. It is not loaded.", document->m_version, kDemoSaveVersion));
        return;
    }
    const Engine::JsonValue& data = document->m_data;
    // 前の見本のセーブ（8c-2b の前）の "camera"（カメラの位置と向き）は読まない（読むと、置いた位置から動いてしまうため）
    if (const Engine::JsonValue* boxes = data.Find("stack_boxes")) {
        for (std::size_t i = 0; i < m_stackBoxes.size(); ++i) {
            const Engine::JsonValue* boxJson = boxes->At(i);
            Engine::GameObject* box = Resolve(m_stackBoxes[i]);
            if (boxJson == nullptr || box == nullptr) {
                continue;
            }
            const std::optional<Engine::Vector3> position = TryReadVector3(boxJson->Find("position"));
            const std::optional<Engine::Quaternion> rotation = TryReadQuaternion(boxJson->Find("rotation"));
            if (!position.has_value() || !rotation.has_value()) {
                continue;
            }
            box->GetTransform().SetWorldPosition(*position);
            box->GetTransform().SetLocalRotation(*rotation);
            box->GetComponent<Engine::Rigidbody>().SetVelocity(Engine::Vector3::Zero());
        }
    }
    const float elapsedSeconds = static_cast<float>(data.GetMemberNumber("elapsed_seconds", m_elapsedSeconds));
    if (std::isfinite(elapsedSeconds) && elapsedSeconds >= 0.0f) {
        m_elapsedSeconds = elapsedSeconds;
    }
    ENGINE_LOG_INFO(std::format("Loaded the demo save (elapsed {:.1f} s).", m_elapsedSeconds));
}
