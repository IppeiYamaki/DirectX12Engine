#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Engine/Graphics/Water/WaterHeightField.h"
#include "Engine/Graphics/Water/WaterfallShape.h"
#include "Engine/Graphics/Model.h"
#include "Engine/Graphics/Resources/AssetPreload.h"
#include "Engine/Graphics/Vegetation/VegetationInstances.h"
#include "Engine/Platform/InputActions.h"
#include "Engine/Scene/GameObjectHandle.h"
#include "Engine/Scene/Scene.h"
#include "Engine/Scene/SceneTransition.h"
#include "Engine/Utility/Math/Quaternion.h"
#include "Engine/Utility/Math/Vector3.h"
#include "Engine/Utility/Math/Vector4.h"

namespace Engine {
    class GraphicsDevice;
    class Mesh;
    class TerrainHeightField;
    struct TerrainMeshSet;
    class TerrainSurfaceMaps;
    class Shader;
    class SoundClip;
} // namespace Engine

class SceneFlow;

/// @brief DemoScene が使う、コードで作る形の Mesh（MeshPrimitives の関数で作る。GameMain が DemoScene::TryCreateMeshes で作り、SceneFlow が持って、DemoScene を
///        作るたびに渡す）。
struct DemoMeshes {
    std::shared_ptr<Engine::Mesh> m_cube;     ///< 1 辺 1 の立方体（回る親子、投げる立方体、板、床、積む箱、格子の箱、ガラスの箱）
    std::shared_ptr<Engine::Mesh> m_capsule;  ///< 傾いたカプセル（Collider と同じ半径と高さ）
    std::shared_ptr<Engine::Mesh> m_plane;    ///< 1 辺 1 の平面（影の地面。Transform の大きさで伸ばす）
    std::shared_ptr<Engine::Mesh> m_sphere;   ///< 形の見本の球
    std::shared_ptr<Engine::Mesh> m_cylinder; ///< 形の見本の円柱
    std::shared_ptr<Engine::Mesh> m_torus;    ///< 形の見本のトーラス
    std::shared_ptr<const Engine::TerrainHeightField> m_terrainField; ///< 地形の見本の高さの格子（9e2n）
    std::shared_ptr<const Engine::TerrainMeshSet> m_terrainMeshes;    ///< 地形の見本の塊ごと・LOD の段ごとの Mesh（9e2n）
    std::vector<std::uint8_t> m_terrainChunkMaxLods;                  ///< 地形の見本の、塊ごとの LOD の段の上限（小川の水面がかかる塊。9e2n）
    std::shared_ptr<Engine::TerrainSurfaceMaps> m_terrainSurfaceMaps;  ///< 地形の見本の、層の重みと重ね表示の絵（TryCreateMeshes が決まりで塗る。9e2n の a②）
    std::shared_ptr<Engine::Shader> m_terrainShader;                   ///< 地形の見本の Material に使う、標準の Terrain のシェーダー（GameMain が入れる。9e2n の a②）
    std::vector<std::shared_ptr<Engine::Mesh>> m_vegetationRockMeshes; ///< 草木の見本の石の形（手続きの岩。変種 8 × LOD 3。並びは 変種 × 3 + LOD。9e2n の b② と続きの岩 R1）
    std::shared_ptr<Engine::Mesh> m_vegetationBushMesh;                ///< 草木の見本の低木の形（つぶした球。9e2n の b②）
    std::vector<Engine::WaterSample> m_streamWaterSamples; ///< 小川の水面の点（地形の見本の格子と同じ点。水面の高さは地形のローカル。9e2w の c⑧）
    std::vector<Engine::WaterfallDesc> m_streamWaterfalls; ///< 小川の滝の置き方（川の線の滝の印から作った物。地形のローカル。9e2w の c⑤）
    float m_streamLowestWaterLevel = 0.0f;                             ///< 小川の水面のいちばん低い高さ（地形の見本のローカル。石の「下を濡らす」高さ。岩 R2）
    std::vector<Engine::VegetationInstance> m_vegetationRocks;         ///< 石の置き場所（地形の見本のローカル。TryScatterVegetation で散らした物）
    std::vector<Engine::VegetationInstance> m_vegetationBushes;        ///< 低木の置き場所（同じ）
};

/// @brief 動作確認用の Scene。見本ごとに 1 段落で書く（カメラ、物理、材質、人形、デバッグの線、マウスのレイ、音、粒、形の見本、影の地面、光、空、ポストエフェクト、UI、セーブ、glTF の順）。
///        カメラ: MainCamera は、置いた位置から原点を見る（動かさない。場面を見回すのは Debug の Scene の窓。8c-2b）。
///        MainCamera が見る先は、原点の回る親の立方体で、その周りを子の立方体が回る（親子の Transform と Spinner で回す。物理ではない）。
///        物理: 左の小さな立方体は、Rigidbody で投げ上げられて落ちる。その通り道にある板は Trigger で、立方体が重なっている間だけ色が変わる。
///        右の床には箱が落ちて積み重なる。床から落ちた箱は、元の位置からまた落とす。
///        材質: 親の立方体と積む箱には、Assets/Textures/Checker.png を貼る。
///        奥の 2 つは Assets/Models/Marker/Marker.obj のモデル（前に鼻がある。色とテクスチャは Marker.mtl から読む）。
///        左は前を、読み込んだときのカメラの位置へ向け（カメラを動かしても向きは変わらない）、右は回る。右は鼻の色を変え、鼻を光らせる
///        （Material が物ごとに分かれる見本と、発光の見本。鼻の周りがブルームでにじむ。左の橙の鼻は光らない）。左は操作 Hop（C キー、パッドの B）で、跳ねて 1 回転する
///        （HopSequence。コルーチンの見本）。
///        左上の回る格子の箱は、Assets/Textures/Lattice.png（穴はアルファ 0）を貼った立方体で、Material を切り抜き（AlphaMode::Cutout）と
///        両面にする（穴から、奥の面の内側が見える。インスペクターで片面にすると奥の面が消え、Opaque にすると穴がふさがる）。
///        右上の 2 つのガラスの箱（赤と青）は、基本色の A を 0.4 にしただけの Material で、透明のパスで後ろの色と混ぜて描く。
///        空の親が回り、カメラから見た前後が入れ替わっても、手前の箱が奥の箱の上に混ざって見える（透明の物は、カメラから遠い順に描く）。
///        手前の下に並ぶ 3 つの球は、Assets/Models/ToonBall/ToonBall.obj のモデル（Mesh は共有し、Material は物ごと）。左は Lit で、
///        真ん中と右は Toon のシェーダーで描き、Assets/Textures/ToonRamp.png のトゥーン（光の反対側にだけ影）を付ける。
///        真ん中は縁の光の SphereRim.png をスフィアとして足し（Engine::SphereMode::Add）、右はやわらかい陰の SphereSoft.png を掛ける
///        （Engine::SphereMode::Multiply）。スフィアはビュー空間の法線で読むので、カメラを動かしても縁の光がついてくる。
///        真ん中の球には黒に近い輪郭線（太さ 1.5）を、右の球には紺の輪郭線（太さ 2.5）を付ける（OutlinePass が、法線の向きに押し出した
///        殻を描く）。右の球には、光の側の段の付いた白い反射と、縁の N·V のリムも付け（Material::SetSpecularEnabled、SetRimEnabled）、
///        左の Lit の球には、やわらかい反射を付ける（反射とリムは Lit でも Toon でも効く。加算のスフィアの真ん中の球には付けない）。
///        トゥーン、スフィア、輪郭線、リムは .mtl に無く、反射は .mtl の Ks と Ns を読まない（README の「簡易にしているところ（反射とリム）」）ので、
///        FindMaterial で探して Game のコードで入れる（その見本）。球は回さない。
///        その並びの左の球は、自作の Assets/Models/PmxBall/PmxBall.pmx を Toon のシェーダーで LoadModel したもの。上の半球の材質「本体」
///        （トゥーン、加算のスフィア、黒に近い輪郭線）と下の半球の材質「下」（色だけ違い、スフィアなし）の値は、.pmx から入る（Game のコードで
///        値を入れない見本。回さない）。
///        人形: PMX の球と Lit の球の上の人形は、自作の Assets/Models/PmxDoll/PmxDoll.pmx（骨 70 本、剛体 51、ジョイント 78）を Toon のシェーダーで
///        LoadModel し、Engine::Animator で骨を曲げて描く（MeshRenderer が、同じ GameObject の Animator の行でスキンする）。コードで左腕を上げ、
///        右ひざを曲げ、BoneSwing で右腕を上下に振り、頭を左右に回し、左足を前後に振る（脚の頂点は D 骨にだけ重みがあり、D 骨は回転の付与でついてくる）。
///        頭の左右の髪の房とひざ丈のスカートは、Animator が物理の表で揺らす（揺れものの見本）。4 つの材質の輪郭線は、LoadModel の後に Game のコードで
///        平均した法線で押し出す（Material::SetOutlineAveragedNormalsEnabled の既定の on と同じだが、見本として明示する。箱の形の手足、頭、髪の房の角でも、殻が割れず線がつながる）。
///        Debug 構成のインスペクターの MotionSwitcher の欄で、
///        人形のモーションを「なし」と行き来させ、Animator::CrossFadeMotion で混ぜて切り替えられる（混ぜの見本。起動したときは切り替えない）。
///        デバッグの線: Debug 構成では、Collider の形（親の立方体の球と子の立方体の箱は Trigger、真ん中の下の傾いたカプセルは静的な Collider で、
///        同じ半径と高さのカプセルの Mesh も付ける（線が面に沿って重なる））、Spinner の回す軸、右の床の上の格子、点光源の範囲の球とスポットの円錐（範囲の球との重なり）を、デバッグの線で描く
///        （線は、ガラスの箱の上にも出る）。
///        マウスのレイ: MainCamera の MouseRayProbe（Game の Component）が、毎フレームの LateUpdate でマウスの下へレイを打ち、Scene の Collider に当たった点と
///        法線を覚える（Ray::TryFromScreenPoint と TryRaycast の見本。100 m まで）。Debug 構成では、当たった点に小さな球と法線の短い線を描き、当たらなければ
///        20 m 先の終点に別の色の小さな球を描く（レイの線は、そのフレームのカメラの視線に重なって 1 点になるので描かない）。Trigger は既定で素通りする（真ん中の親の立方体の球）。
///        インスペクターの MouseRayProbe の「Trigger にも当てる」を on にすると当たる。Release では問い合わせるだけで、絵は変わらない。
///        音: 自作の Assets/Sounds/ の MP3（BGM。8g）と WAV（うなりと効果音）。BgmPlayer が和音の BGM をループで鳴らし（BGM のバス）、親の周りを回る子の立方体が 3D のうなりを
///        ループで鳴らす（MainCamera の AudioListener で聞くので、カメラの左右を回るように聞こえる）。操作 Beep（Space、パッドの A）で短い効果音を鳴らす。
///        粒: 回る親の立方体の上の奥に、加算の火花（上へ細く噴き、重力で落ちながら小さく暗くなる）と、アルファの煙（大きくなりながら昇る）の
///        ParticleEmitter を置く。
///        形の見本: 人形と右の床の間の、カプセルの下の地面に、MeshPrimitives の関数で作った球（左。Checker.png、Lit）、トーラス（真ん中。
///        Checker.png、Lit。Spinner でゆっくり回し、継ぎ目と UV の流れが見える）、円柱（右。Toon、ToonRamp.png、黒に近い輪郭線。蓋の縁は法線が
///        分かれるが、輪郭線を平均した法線で押し出すので、殻が割れない（インスペクターで「輪郭線に平均した法線」を off にすると、蓋の縁で殻が割れ、
///        見る向きによっては線が欠ける））を並べる。形の Mesh は GameMain が作って渡す（Scene からは GraphicsDevice に届かないため）。
///        影の地面: 手前の球、人形、Marker、右の床の下に、影を受ける地面を敷く。描くだけの平面（MeshPrimitives の平面。片面）で、Collider は付けない（物理の床ではないので、
///        物は止まらない）。地面は影を落とさず、受けるだけにする。投げる立方体の落ちる左は避ける（立方体が地面を抜けて見えないように）。
///        光: 平行光源は Sun（LightComponent の既定の Directional）。手前の 3 つの球の少し上の前に橙の点光源（PointLight）を置き、球と地面を照らす。
///        人形の右手の側の影の地面の上に、青白いスポット（SpotLight）を上から向ける（どちらも影を落とさず、物を通り抜けて当たる。動かさない。値は
///        DemoScene.cpp の kPointLight* と kSpotLight*）。Lit と Toon の両方で、拡散と段の付いた反射に効く（右の Toon の球の反射に、点光源の光も出る）。
///        太陽より後に作るので、平行光源と空の太陽は Sun のまま。
///        空: MainCamera に Engine::SkyComponent を付け、背景を、光（Sun）の向きにそろった太陽のある空にする（地面の色は DemoScene.cpp の
///        kSkyGroundColor。ほかの値は既定）。読み込んだときの視点では、空は上の端の帯だけで、背景の大半は地平線より下の地面の色（カメラを上へ向けると
///        青い空が見える）。インスペクターで SkyComponent を止めると、背景の色（kClearColor）の 1 色に戻る。
///        ポストエフェクト: MainCamera にはブルームとディザを掛ける（ブルームの閾値と強さは DemoScene.cpp の kBloomThreshold と kBloomIntensity。
///        ディザは空のなだらかな所の 8 ビットの縞を消す）。回る Marker の光る鼻（発光）、火花と、白より明るい面（Toon の球のハイライトなど）が
///        周りへにじむ。煙は光らない。
///        UI: 画面に重ねる 2D の四角（Engine::UiImage）を 4 つ置く。下の端に横いっぱいに伸びる半透明の黒い帯、その上の真ん中の青いボタン、
///        左上の暗い板、右上の Assets/Textures/Checker.png の左上の 4 分の 1 を少し回したアイコン（値は DemoScene.cpp の kUi*）。
///        字（Engine::UiText。システムの Yu Gothic UI）を 3 つ置く。上の真ん中の黒い縁取りの題名、ボタンの上の「板を出し入れ」、左上の板の中の
///        折り返しと禁則の見本の文。
///        ボタンの UiToggleButton（Game の Component）が、左クリックで左上の板と字を出し入れする（押している間だけボタンが明るい。Alt + 左では反応しない。
///        カメラの操作の回り込みと同じ組み合わせなので、取り合わない決まり）。UI はポストエフェクトの後に描くので、光らず、ディザも掛からない。Debug 構成では、UI も Game の窓の中に、
///        Game の窓の中身の大きさに合わせた倍率で出る（8c-1。前は、左右にドッキングした階層とインスペクターの窓が左上の板の大半と右上のアイコンを隠した）。
///        セーブ: 操作 SaveDemo（F6）で、積む箱 3 つの位置と回転と、経過時間を、利用者のフォルダの demo_save.json に書き
///        （GetServices().GetSaveStore().TrySave。前の物は demo_save.json.bak に残る）、LoadDemo（F7）で読み戻す（TryLoad。版 1 だけを読む。箱は速度を 0 にして置き直す）。
///        MainCamera は動かさないので書かない（8c-2b。前のセーブの "camera" は読まずに飛ばす）。
///        Vector3 と Quaternion は JSON の数の配列にする（DemoScene.cpp の ToJsonArray と TryReadVector3 / TryReadQuaternion）。Release でも効く（8b）。
///        glTF: 右上のガラスの箱の組の下に、左から、Blender で作って glTF 2.0 で書き出した Assets/Models/GltfCrate/GltfCrate.glb の箱（Checker.png を .glb に
///        埋め込んだ 1 m の箱。横の 4 面は、外から見て暗いマスが左上（鏡に映ると右上になる）。Spinner で回す）と、Assets/Models/GltfPair/GltfPair.gltf（と .bin）の
///        親子の 2 つの物（親の箱は Y の周りに 30 度回して高さを半分にし、子の格子の板は親の上 1 m。読み手がノードの木を頂点に焼き込むので、1 つの Mesh になる。
///        板の材質は切り抜き（MASK）と両面で、表は奥を向くので、読み込んだときの視点では裏が見える）を、どちらも 0.7 倍にして並べる。どちらも Lit のシェーダーで
///        LoadModel し、材質の値は glTF から入る（Game のコードで値を入れない）。2 つは空の親 GltfSamples の子で、既定では親を止めておき（撮る絵を変えない）、
///        操作 ToggleGltfSamples（M）で出す・消す（8f）。
///        PBR: 上の帯（題名の下、格子の箱とガラスの箱の組の手前の空）に、標準の Pbr シェーダーの見本を並べる（9e1b）。真ん中は粗さ × 金属の球の列（上の段が金属の
///        金色、下の段が金属でない物の青で、左から粗さ 0、0.25、0.5、0.75、1）、左は出っ張りの板（Assets/Textures/PbrBump*.png の法線マップ、金属と粗さ、遮蔽。
///        光（Sun）の来る左上の側が明るければ、法線マップの向きが合っている。右の 2 列の出っ張りだけ金属）、右は発光の球（発光の色 × 縞のテクスチャ ×
///        発光の強さ。ブルームでにじむ）、出っ張りの板の下は Blender で作った glTF の箱（Assets/Models/GltfPbr/GltfPbr.glb。材質の値は glTF から入る。回す。9e1b の ④）。どれも空の親 PbrSamples の子で、既定では親を止めておき（撮る絵を変えない）、操作 TogglePbrSamples（B）で出す・消す。
///        計算: Game の計算シェーダーの口（GpuCompute。9e4）の見本。右の床の手前の左に、64 × 64 の格子の熱の広がり（Assets/Shaders/HeatDiffusionCS.hlsl を毎フレーム
///        2 歩流す。熱の源の点は円を描いて動く）を色で描く板（Assets/Shaders/HeatGridPS.hlsl が格子を枡の番号で直に読む。HeatGridSample）を立てる。板は空の親 ComputeSamples の
///        子で、既定では親を止めておき（撮る絵を変えない。止めている間は計算も流れない）、操作 ToggleComputeSamples（H）で出す・消す。ほかに、計算の自己確かめ
///        （ComputeSelfCheck。描かない）をいつも置く（読み込んでから 3 回目の Update で頼みを積んで読み戻し、CPU の答えと比べて Info か Error を出す）。
///        たくさんの光: 点光源とスポットの数の上限が無いこと（9e5a。画素ごとに、届く光だけを回す）の見本。空の GameObject ManyLights の ManyLightsSample（Game の Component）が、
///        小さな色の点光源を 1,024 個、影の地面のすぐ上から回る親の立方体の高さまでの箱の中に置いて（地面の近くに多い）、ゆっくり回す。既定では ManyLights を
///        止めておき（撮る絵を変えない。光は、最初に動かしたときに作る）、操作 ToggleManyLights（I）で出す・消す。
/// @note  操作（InputActions の名前で読む。名前は GameActions.h、キーとパッドの割り当ては GameMain::RegisterInputActions。FW12-INP-001）: Beep（Space、パッドの A）で
///        効果音を鳴らす。ToggleDissolve（T）で左の Lit の球を、Game のシェーダーの見本（溶ける Material。Assets/Shaders/DissolvePS.hlsl を AssetManager::LoadShader で読む。
///        DissolveSample。8h）に切り替える・戻す（Release でも効く。既定は Lit のまま）。ToggleGltfSamples（M）で glTF の見本を出す・消す（Release でも効く。
///        既定は消したまま。8f）。TogglePbrSamples（B）で PBR の見本を出す・消す（Release でも効く。既定は消したまま。9e1b）。
///        ToggleComputeSamples（H）で計算の見本（熱の広がりの板）を出す・消す（Release でも効く。既定は消したまま。9e4）。
///        ToggleTerrainSample（J）で地形の見本（カメラの奥の 64 m 四方の丘と、川の線で彫った小川。TerrainComponent。草・土・岩・砂利の 4 つの層を、傾きと
///        水際からの距離で塗り分け、草地に重ね表示の丸い印を出す）と、その上の草木の見本（石と低木。VegetationComponent。GPU でカリングして描く）を
///        出す・消す（Release でも効く。既定は消したまま。9e2n）。
///        ToggleUiSamples（U）で UI の 9 スライスと入れ子の見本を出す・消す（Release でも効く。既定は消したまま。9e4b）。
///        ToggleManyLights（I）でたくさんの光の見本（小さな色の点光源 1,024 個）を出す・消す（Release でも効く。既定は消したまま。9e5a）。
///        ToggleDarkRoom（N）で暗い部屋の見本（カメラを囲む窓の無い部屋と懐中電灯）を出す・消す。出す間は、カメラの自動の露出と夜の青みを入れる
///        （Release でも効く。既定は消したまま。9e5c）。
///        ToggleDebugLines（F1）でデバッグの線を出す・消す（Debug 構成）。
///        TogglePost（G）で ポストの見本の値を入れる・戻す。ToggleAmbientOcclusion（O）で MainCamera の遮蔽（AO。DXR の専用のパイプライン。7c-2）を on / off
///        （対応していない GPU では Warn が 1 回出て、絵は変わらない）。SaveDemo（F6）で保存し、LoadDemo（F7）で読み戻す（セーブの見本）。
///        BackToTitle（Backspace、パッドの Back）で、画面を暗くしてから TitleScene へ移る（見本の流れ。TitleScene の StartDemo（Enter、パッドの X）→ LoadingScene の
///        裏読み → DemoScene。LoadingScene から来たときは黒から明るくする。最初の DemoScene は OnLoad で ScreenFade を作らず（撮る絵を変えない）、BackToTitle のときに
///        透明で作ってから暗くする。8e の ④）。
///        Move（矢印キー、十字キー、左スティック。Axis2D の見本）で手前の橙の点光源を XZ の面で動かす（入力の無いフレームは動かさない）。MainCamera は動かさない
///        （場面を見回すのは Debug の Scene の窓。操作は README の「カメラの操作」。8c-2b）。下の真ん中の UI のボタンを左クリックすると、左上の板と字を出し入れする。
class DemoScene final : public Engine::Scene {
public:
    /// @brief DemoScene が使う形の Mesh を作る（大きさは DemoScene.cpp の定数。Scene からは GraphicsDevice に届かないので、GameMain が呼んで渡す）。
    /// @return 1 つでも作れなければ std::nullopt（Error は MeshPrimitives と Mesh が出す）
    [[nodiscard]] static std::optional<DemoMeshes> TryCreateMeshes(Engine::GraphicsDevice& device);

    /// @brief DemoScene の OnLoad が読む資産の列（LoadingScene が裏読みで頼む。8e の ④）。
    /// @return OnLoad の Load* と同じパス（テクスチャ 9、Model 7、モーション 1、音 3。シェーダーと字体は裏で読まない）。OnLoad とずれたら、その物だけ OnLoad が
    ///         同期で読む（止まるが壊れない）
    [[nodiscard]] static std::vector<Engine::AssetRequest> CollectPreloadRequests();

    /// @param meshes       コードで作る形の Mesh（TryCreateMeshes で作り、GameMain の SceneFlow から受け取る）
    /// @param litShader    標準の Lit シェーダー
    /// @param toonShader   標準の Toon シェーダー（手前の 2 つの Toon の球、PMX の球と人形、形の見本の円柱に使う）
    /// @param pbrShader    標準の Pbr シェーダー（PBR の見本に使う。9e1b）
    /// @param flow         見本の流れの Scene を作る口（借用。GameMain が持ち、この Scene より長く生きる。BackToTitle で TitleScene を作り、UI の字体を借りる）
    /// @param shouldFadeIn 黒から明るくするか（LoadingScene から来たとき true。最初の DemoScene は false で、OnLoad で ScreenFade を作らない（撮る絵を変えない））
    DemoScene(DemoMeshes meshes, std::shared_ptr<Engine::Shader> litShader, std::shared_ptr<Engine::Shader> toonShader, std::shared_ptr<Engine::Shader> pbrShader,
        const SceneFlow& flow, bool shouldFadeIn);
    ~DemoScene() override;

private:
    void OnLoad() override;
#if ENGINE_DEBUG_TOOLS
    /// @brief □（停止）で作り直す DemoScene（暗くしてから始める演出は無し。8c-2b）。
    [[nodiscard]] std::unique_ptr<Engine::Scene> CreateFreshCopy() const override;
#endif
    void OnUpdate(float deltaTime) override;

    /// @brief 親の下に、自分の軸の周りに回る子の立方体を作る。
    /// @return 作った子の立方体（音の見本で、うなりの AudioSource を付ける）
    Engine::GameObject& CreateChildCube(Engine::GameObject& parent);

    /// @brief Rigidbody と Collider を付けた立方体を作って投げ上げ、m_thrownCube に覚える。
    void CreateThrownCube();

    /// @brief 投げた立方体の通り道に、Trigger の板を作る（重なっている間だけ色が変わる）。
    void CreateTriggerGate();

    /// @brief 右の床（静的な Collider）と、その上に落として積み重ねる箱を作り、箱を m_stackBoxes に覚える。
    void CreateStack();

    /// @brief 傾けたカプセルの静的な Collider を作り、同じ半径と高さのカプセルの Mesh を付ける。
    void CreateTiltedCapsule();

    /// @brief Assets/Models/Marker/Marker.obj のモデルを LoadModel で 2 つ置く（Mesh は共有し、Material は物ごと）。
    void CreateMarkers();

    /// @brief LoadModel で読んだモデルを描く GameObject を 1 つ作る（Marker と球と人形に使う）。
    /// @param name     GameObject の名前
    /// @param position 置く位置
    /// @param model    LoadModel で読んだモデル（Mesh と Material を MeshRenderer へ移す）
    /// @return 作った GameObject
    Engine::GameObject& CreateModelObject(std::string name, const Engine::Vector3& position, Engine::Model model);

    /// @brief 格子の箱を作る（立方体の Mesh に Assets/Textures/Lattice.png を貼り、切り抜きと両面にして回す）。
    void CreateLatticeCube();

    /// @brief ガラスの箱の組を作る（回る空の親の下に、A が 1 未満の赤と青の箱を 1 つずつ置く）。
    void CreateGlassPair();

    /// @brief ガラスの箱を 1 つ作る（立方体の Mesh に、色だけの Material を付ける）。
    /// @param parent        親（ガラスの箱の組）
    /// @param name          GameObject の名前
    /// @param localPosition 親から見た位置
    /// @param color         基本色（A が 1 未満なら、透明のパスで混ぜて描く）
    void CreateGlassBox(Engine::GameObject& parent, std::string name, const Engine::Vector3& localPosition, const Engine::Vector4& color);

    /// @brief Assets/Models/ToonBall/ToonBall.obj の球を LoadModel で 3 つ置く（Lit の球と、トゥーン、スフィア、輪郭線を入れた 2 つの Toon の球）。
    void CreateToonBalls();

    /// @brief Assets/Models/PmxBall/PmxBall.pmx の球を、Toon のシェーダーで LoadModel して置く（材質の値は .pmx から入る）。
    void CreatePmxBall();

    /// @brief Assets/Models/PmxDoll/PmxDoll.pmx の人形を、Toon のシェーダーで LoadModel して置き、Animator でコードのポーズを付け、
    ///        BoneSwing でほかの骨を揺らす。
    Engine::GameObject& CreatePmxDoll(std::string name, const Engine::Vector3& position);

    /// @brief glTF の見本（8f）: Assets/Models/GltfCrate/GltfCrate.glb の箱と、Assets/Models/GltfPair/GltfPair.gltf の親子の 2 つの物を、Lit のシェーダーで
    ///        LoadModel して、空の親 GltfSamples の子として、右上のガラスの箱の組の下に 0.7 倍で並べ、親を m_gltfSamples に覚える（既定では親を止めておく）。
    void CreateGltfSamples();

    /// @brief PBR の見本（粗さ × 金属の球の列、出っ張りの板とその下で回る glTF の箱、発光の球。標準の Pbr シェーダー）を、空の親 PbrSamples の子として上の帯に並べ、親を m_pbrSamples に
    ///        覚える（既定では親を止めておく。操作 TogglePbrSamples（B）で出す・消す。9e1b）。
    void CreatePbrSamples();
    /// @brief 地形の見本（カメラの奥の 64 m 四方の丘と、川の線で彫った小川。TerrainComponent。標準の Terrain のシェーダーで、4 つの層と重ね表示）を作り、m_terrainSample に覚える
    ///        （既定では止めておく。操作 ToggleTerrainSample（J）で出す・消す。9e2n）。その子に、草木の見本（VegetationSample。VegetationComponent。小川の水際の石
    ///        （変種 3 × LOD 2）と、斜面の低木。置き場所は TryCreateMeshes が決まりで散らした物）も置く（地形の見本と一緒に出る・消える。9e2n の b②）。
    void CreateTerrainSample();

    /// @brief 地形の見本の小川に沿った川霧（天気の見た目の w3）: 小川の 3 つの区間に、流れの向きに伸ばした霧の箱（Engine::FogVolumeComponent）を、地形の見本の子に置く
    ///        （地形と一緒に J で出る・消える）。
    void CreateStreamFog(Engine::GameObject& terrain);

    /// @brief 地形の見本の斜面の野火（天気の見た目の w5）: 燃える点の列を、Engine::FireLightComponent に渡す（橙のちらつく光と火の粉。地形と一緒に J で出る・消える）。
    void CreateWildfire(Engine::GameObject& terrain);

    /// @brief 地形の見本の小川の滝つぼの水しぶき（R の水しぶき）: 滝の印の点のすぐ下流に、Engine::WaterSprayComponent の出どころを 1 つ置く（しずく・密なしぶき・泡の輪・霧。
    ///        地形と一緒に J で出る・消える）。
    void CreateStreamSpray(Engine::GameObject& terrain);

    /// @brief 計算の見本（9e4）: 計算の自己確かめ（ComputeSelfCheck。いつも置く）と、熱の広がりを色で描く板（HeatGridSample。Assets/Shaders/HeatGridPS.hlsl を Engine の
    ///        LitVS と組んで AssetManager::LoadShader で読む）を置き、板の空の親を m_computeSamples に覚える（既定では親を止めておく。操作 ToggleComputeSamples（H）で出す・消す）。
    void CreateComputeSamples();

    /// @brief 粒の見本: 加算の火花（上へ噴いて落ちる）と、アルファの煙（大きくなりながら昇る）の ParticleEmitter を、回る親の立方体の上の奥に置く。
    void CreateParticles();

    /// @brief 点光源とスポットの見本: 橙の点光源（PointLight）を手前の 3 つの球の少し上の前に、青白いスポット（SpotLight）を人形の右の
    ///        影の地面の上に置く（どちらも影を落とさず、動かさない）。太陽（Sun）より後に作るので、平行光源は太陽のまま。
    void CreatePunctualLights();

    /// @brief たくさんの光の見本（9e5a）: 空の GameObject ManyLights に ManyLightsSample（小さな色の点光源を、箱の中に決まった数だけ子として作って回す）を付け、
    ///        m_manyLights に覚える（既定では止めておく。操作 ToggleManyLights（I）で出す・消す。光は、最初に動かしたときに作る）。
    void CreateManyLights();

    /// @brief 暗い部屋の見本（9e5c）: 空の GameObject DarkRoom の子に、カメラを囲む窓の無い部屋（6 枚の壁）、床の上の箱、カメラの横の懐中電灯（スポット）を置き、
    ///        m_darkRoom に覚える（既定では止めておく。操作 ToggleDarkRoom（N）で出す・消す。出す間は、カメラの自動の露出と夜の青みを入れる）。
    void CreateDarkRoom();

    /// @brief 暗い部屋の見本を出す間の、カメラ（MainCamera）の自動の露出と夜の青みを入れる・戻す（9e5c。出すとき on と強さ 0.8、消すとき off と 0）。
    void ApplyDarkRoomCamera(bool isDarkRoomActive);

    /// @brief 音の見本を置く: カメラに AudioListener、BgmPlayer に BGM の AudioSource、子の立方体に 3D のうなりの AudioSource
    ///        （うなりを回る子の立方体に付けるのは、カメラの左右を回って聞こえ、3D の音だと分かるようにするため）。
    ///        操作 Beep の効果音の音を m_beepSound に読む。
    void CreateAudioDemo(Engine::GameObject& camera, Engine::GameObject& humSource);

    /// @brief 形の見本: MeshPrimitives の球、円柱（Toon と輪郭線）、トーラス（回す）を、人形と右の床の間の地面に並べる。
    void CreateShapeSamples();

    /// @brief 影を受ける地面（平面の Mesh。描くだけで、Collider は付けない）を、手前の球と人形と Marker の下に敷く（投げる立方体の落ちる左は避ける）。
    void CreateShadowGround();

    /// @brief 画面の 2D の UI の見本: 下の帯、その上の真ん中のボタン（UiToggleButton で左上の板と字を出し入れする）、左上の板、右上の回したアイコンの
    ///        UiImage と、題名、ボタンの字、板の字の UiText を置く。
    void CreateUiDemo();

    /// @brief UI の 9 スライスと入れ子の見本（9e4b）: 右の真ん中に、自作の枠の絵（Assets/Textures/Ui/PanelFrame.png）を 9 スライスで伸ばしたパネルを置き、
    ///        その UI の子に、題名の字、回って薄くなったり戻ったりする四角（UiSpinSample）とその字、押すと回る四角を出し入れするボタン（UiToggleButton）とその字を
    ///        置く。どれも空の親 UiSamples の子で、親を m_uiSamples に覚える（既定では親を止めておく。操作 ToggleUiSamples（U）で出す・消す）。
    void CreateUiSamples();

    /// @brief 操作 SaveDemo（F6）: 積む箱の位置と回転と、経過時間を、SaveStore で demo_save.json に書く（セーブの見本。8b。カメラは書かない。8c-2b）。
    void SaveDemoState();

    /// @brief 操作 LoadDemo（F7）: demo_save.json を SaveStore で読み、積む箱と経過時間を戻す（版 1 だけを読む。箱は速度を 0 にして置き直す。前のセーブの "camera" は読まない。8c-2b）。
    void LoadDemoState();

    /// @brief 操作 CycleTimeOfDay（K）: 時刻の見本の段を 1 つ進める（既定 → 朝 → 昼 → 夕方 → 夜 → 既定。9e2w の a⑥）。既定から出るときに Sun の光と MainCamera の空の値を
    ///        控え、既定に戻るときに控えた値へ戻す。
    void CycleTimeOfDay();
    /// @brief 操作 CycleClouds（Y）: MainCamera の空の雲の量を、0 → 0.35 → 0.7 → 0.95 → 0 と回す（9e2w の b⑤。K の時刻の見本と組み合わせて見る）。
    void CycleClouds();
    /// @brief 操作 CycleWeather（P）: Scene の天気を、晴れ → 雨 → 雪 → 霧 → 雨雲の下だけの雨（カメラの右前の円）→ 雷雨 → 晴れと回す（天気の見た目の w2・w4）。
    void CycleWeather();
    /// @brief 雷雨の段の間、決まった間ごとに、カメラから離れた乱数の点へ雷を落とす（天気の見た目の w4）。
    void UpdateThunderstorm(float deltaTime);

    /// @brief 時刻の見本で替える前の値（既定の段の値。CycleTimeOfDay が既定から出るときに控える）。
    struct TimeOfDaySaved {
        Engine::Quaternion m_sunRotation;
        Engine::Vector3 m_lightColor;
        float m_lightIntensity = 1.0f;
        Engine::Vector3 m_ambientColor;
        bool m_hasSunDirection = false;
        float m_sunElevation = 0.0f;
        float m_sunAzimuth = 0.0f;
        bool m_isMoonEnabled = false;
        float m_moonElevation = 0.0f;
        float m_moonAzimuth = 0.0f;
    };

    /// @brief 積み重ねる箱の数。
    static constexpr std::size_t kStackBoxCount = 3;

    DemoMeshes m_meshes;
    std::shared_ptr<Engine::Shader> m_litShader;
    std::shared_ptr<Engine::Shader> m_toonShader;
    std::shared_ptr<Engine::Shader> m_pbrShader;
    const SceneFlow* m_flow = nullptr;     ///< 借用（GameMain が持つ。8e の ④）
    bool m_shouldFadeIn = false;           ///< OnLoad で、黒から明るくし始めるか（LoadingScene から来たとき。8e の ④）
    Engine::SceneTransition m_transition{ *this }; ///< LoadingScene から来たときに黒から明るくし、BackToTitle で暗くしてから TitleScene へ移る手順（8e の ④）
    Engine::GameObjectHandle m_mainCamera; ///< 操作 TogglePost（G）で ポストの見本の値を入れる・戻し、ToggleAmbientOcclusion（O）で遮蔽（AO）を on / off するカメラ
    Engine::GameObjectHandle m_litBall;    ///< 操作 ToggleDissolve（T）で、Game のシェーダーの見本（DissolveSample）を on / off する左の Lit の球（8h）
    Engine::GameObjectHandle m_pointLight; ///< 操作 Move（矢印キー、十字キー、左スティック）で XZ の面を動かす橙の点光源（8a の Axis2D の見本）
    Engine::GameObjectHandle m_thrownCube;
    std::array<Engine::GameObjectHandle, kStackBoxCount> m_stackBoxes;
    Engine::GameObjectHandle m_gltfSamples;               ///< 操作 ToggleGltfSamples（M）で止める・動かす、glTF の見本の空の親（8f）
    Engine::GameObjectHandle m_terrainSample;             ///< 操作 ToggleTerrainSample（J）で止める・動かす、地形の見本（9e2n）
    Engine::GameObjectHandle m_pbrSamples;                ///< 操作 TogglePbrSamples（B）で止める・動かす、PBR の見本の空の親（9e1b）
    Engine::GameObjectHandle m_computeSamples;            ///< 操作 ToggleComputeSamples（H）で止める・動かす、計算の見本（熱の広がりの板）の空の親（9e4）
    Engine::GameObjectHandle m_uiSamples;                 ///< 操作 ToggleUiSamples（U）で止める・動かす、UI の 9 スライスと入れ子の見本の空の親（9e4b）
    Engine::GameObjectHandle m_sun;                       ///< 平行光源（Sun）。操作 CycleTimeOfDay（K）で向きと色を替える（9e2w の a⑥）
    std::size_t m_weatherStage = 0;                       ///< 天気の見本の今の段（0 = 晴れ。CycleWeather）
    float m_lightningTimer = 0.0f;                        ///< 雷雨の段の、次の雷までの秒
    std::uint32_t m_lightningRandom = 12345u;             ///< 雷雨の段の乱数の状態（雷の向きと距離と間）
    Engine::WeatherAreaId m_weatherAreaId = 0;            ///< 天気の見本の雨雲の下の降る場所（0 なら無し）
    std::size_t m_cloudStage = 0;                         ///< 雲の見本の今の段（0 = 雲なし。CycleClouds）
    std::size_t m_timeOfDayStage = 0;                     ///< 時刻の見本の今の段（0 = 既定（見本の前の値）、1 朝、2 昼、3 夕方、4 夜）
    TimeOfDaySaved m_timeOfDaySaved;                      ///< 既定の段の値の控え（段が 0 でない間だけ意味がある）
    Engine::GameObjectHandle m_darkRoom;                  ///< 操作 ToggleDarkRoom（N）で止める・動かす、暗い部屋の見本（壁、箱、懐中電灯。9e5c）
    Engine::GameObjectHandle m_manyLights;                ///< 操作 ToggleManyLights（I）で止める・動かす、たくさんの光の見本（ManyLightsSample と、その子の光。9e5a）
    std::shared_ptr<const Engine::SoundClip> m_beepSound; ///< 操作 Beep（Space、パッドの A）で鳴らす効果音（読めなければ nullptr で、鳴らない）
    float m_elapsedSeconds = 0.0f;                        ///< 読み込んでからの経過時間（秒。時間の倍率あり。セーブの見本の値。操作 LoadDemo（F7）で戻る）

    // 操作の持ち手（OnLoad で GameActions.h の名前で引く。登録は GameMain::RegisterInputActions。キーとボタンは直に見ない。FW12-INP-001）
    Engine::InputActionId m_beepAction;
    Engine::InputActionId m_togglePostAction;
    Engine::InputActionId m_toggleAmbientOcclusionAction;
    Engine::InputActionId m_toggleDissolveAction;
    Engine::InputActionId m_toggleGltfSamplesAction;
    Engine::InputActionId m_togglePbrSamplesAction;
    Engine::InputActionId m_toggleEnvironmentLightingAction;
    Engine::InputActionId m_toggleComputeSamplesAction;
    Engine::InputActionId m_toggleTerrainSampleAction;
    Engine::InputActionId m_toggleUiSamplesAction;
    Engine::InputActionId m_toggleManyLightsAction;
    Engine::InputActionId m_cycleTimeOfDayAction;
    Engine::InputActionId m_toggleDarkRoomAction;
    Engine::InputActionId m_cycleCloudsAction;
    Engine::InputActionId m_cycleWeatherAction;
    Engine::InputActionId m_saveDemoAction;
    Engine::InputActionId m_loadDemoAction;
    Engine::InputActionId m_moveAction;
    Engine::InputActionId m_backToTitleAction; ///< 見本の流れの BackToTitle（8e の ④）
#if ENGINE_DEBUG_TOOLS
    Engine::InputActionId m_toggleDebugLinesAction;
#endif
};
