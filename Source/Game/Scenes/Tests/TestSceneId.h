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
    Count,
};
