#pragma once

#include <cstdint>

/// @brief テストの Scene の種類（TestSceneCatalog の並びと同じ順。Debug のプロジェクトの窓の「場面」の「テスト」に、この順で並ぶ）。
/// @note  テストの Scene は、要件ごとに 1 つ作り、その要件に要る物だけを置く（FW12-SCN-001）。名前は <要件>TestScene。
enum class TestSceneId : std::uint8_t {
    PathTrace,       ///< パストレースの試験（白い炉と積分球。答えの決まった場面。パストレースの PT3）
    MaterialEdit,    ///< MaterialEditTestScene（Material の資産の編集。エンジン化の E2 の R1〜R7）
    PunctualShadow,  ///< 点の光とスポットの影、光の模様（9 の段の 9e5b。PunctualShadowTestScene）
    InputRebind,     ///< InputRebindTestScene（キーの割り当ての Engine の手順。「Esc でオプション」の 1 回目の X2）
    ObjectCreate,    ///< ObjectCreateTestScene（物を作った直後の名前の欄。エディターの作ると名前の C1）
    Inertialization, ///< 動きの切り替えの慣性化（左が混ぜ、右が慣性化。Backlog 21。9 の段のレーン M）
    WorldText,       ///< WorldTextTestScene（3D 空間の字。隠れる・隠さない、画面で一定と世界の大きさ、地の板と遠さで消す。レーン M）
    TreeShadow,      ///< TreeShadowTestScene（木の影。レイの影に草木の影の絵を重ねる。T1 の形 M）
    PathTraceEnvironment, ///< パストレースの環境の重点と光の選び（光の引き方 3 つの比べと、光 32 個。パストレースの PT4）
    Taa,             ///< TaaTestScene（TAA。縁の多い細い物・止まった物と動く物・スキンの人形・粒と、縁の取り方の切り替え。Backlog 17 の t2）
    RenderBaseline,  ///< RenderBaselineTestScene（描画の基準の絵。DemoScene の既定の配置の main の視点と、描画の設定違いの見せ方 main_*）
    ScriptReload,    ///< ScriptReloadTestScene（スクリプトの読み直しと保存の自動の反映。Spinner の付いた立方体。エンジン化の E4 ②③）
    ArmBody,         ///< ArmBodyTestScene（腕を体から出す押し出し。人形は手元の素材なので、手の確かめの写しだけが差分で足す。レーン M）
    FixedOutput,     ///< FixedOutputTestScene（固定の出力。640x360 で描いて窓へ点のまま引き伸ばす。マウスの位置の印。Game02 の D-017）
    Count,
};
