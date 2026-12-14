#pragma once

#include <optional>
#include <string_view>

#include "Engine/Platform/InputActions.h"
#include "Engine/Utility/Assert.h"

/// @brief Game の操作の名前（GameMain::OnInitialize が InputActions に登録し、Scene と Component は OnLoad / OnStart で FindAction で引く。8a の見本）。
/// @note  名前はここにだけ書く（登録する所と引く所で同じ定数を使い、文字の食い違いを無くす）。キーとパッドの割り当ては GameMain::RegisterInputActions に
///        だけ書き、Game のほかのコードはキーとボタンを直に見ない（FW12-INP-001）。
namespace GameActions {
    inline constexpr std::string_view kPlayMap = "Play";     ///< 組: ゲームの中の操作（効果音、跳ねる、ポストの見本、遮蔽、溶ける見本、glTF の見本、デモの保存と読み込み、点光源を動かす）
    inline constexpr std::string_view kSystemMap = "System"; ///< 組: ゲームの外の操作（終わる、撮る、デバッグの線、シェーダーの読み直し）
    inline constexpr std::string_view kFlowMap = "Flow";     ///< 組: 見本の流れ（DemoScene → TitleScene → LoadingScene → DemoScene）の操作（8e の ④）

    inline constexpr std::string_view kBeep = "Beep";                                           ///< 短い効果音（Space、パッドの A）
    inline constexpr std::string_view kHop = "Hop";                                             ///< 奥の左のマーカーが跳ねて 1 回転する（C、パッドの B）
    inline constexpr std::string_view kTogglePost = "TogglePost";                               ///< ポストの見本の値を入れる・戻す（G）
    inline constexpr std::string_view kToggleAmbientOcclusion = "ToggleAmbientOcclusion";       ///< MainCamera の遮蔽（AO）を on / off（O）
    inline constexpr std::string_view kToggleDissolve = "ToggleDissolve";                       ///< 左の Lit の球を Game のシェーダーの見本（溶ける）に切り替える・戻す（T。8h）
    inline constexpr std::string_view kToggleGltfSamples = "ToggleGltfSamples";                 ///< glTF の見本（.glb の箱と、.gltf の親子の 2 つの物）を出す・消す（M。8f）
    inline constexpr std::string_view kToggleEnvironmentLighting = "ToggleEnvironmentLighting"; ///< MainCamera の空から作る環境の光を on / off（L。9e1c）
    inline constexpr std::string_view kTogglePbrSamples = "TogglePbrSamples";                   ///< PBR の見本（粗さ × 金属の球の列、出っ張りの板とその下で回る glTF の箱、発光の球）を出す・消す（B。9e1b）
    inline constexpr std::string_view kToggleComputeSamples = "ToggleComputeSamples";           ///< Game の計算シェーダーの見本（64 × 64 の格子の熱の広がりを色で出す板）を出す・消す（H。9e4）
    inline constexpr std::string_view kToggleTerrainSample = "ToggleTerrainSample";             ///< 地形の見本（カメラの奥の丘。TerrainComponent。9e2n）を出す・消す（J）
    inline constexpr std::string_view kToggleUiSamples = "ToggleUiSamples";                     ///< UI の 9 スライスと入れ子の見本（枠のパネル、入れ子のボタンと字、回って薄くなる子）を出す・消す（U。9e4b）
    inline constexpr std::string_view kToggleManyLights = "ToggleManyLights";                   ///< たくさんの光の見本（小さな色の点光源。既定 1,024 個）を出す・消す（I。9e5a）
    inline constexpr std::string_view kCycleTimeOfDay = "CycleTimeOfDay";                       ///< 時刻の見本: 既定 → 朝 → 昼 → 夕方 → 夜（月）→ 既定と段を回す（K。9e2w の a⑥）
    inline constexpr std::string_view kToggleDarkRoom = "ToggleDarkRoom";                       ///< 暗い部屋の見本（カメラを囲む窓の無い部屋と懐中電灯。カメラの自動の露出と夜の青みを入れる）を出す・消す（N。9e5c）
    inline constexpr std::string_view kCycleWeather = "CycleWeather";                           ///< 天気の見本: 晴れ → 雨 → 雪 → 霧 → 雨雲の下だけの雨 → 雷雨 → 晴れと回す（P。天気の見た目の w2・w4）
    inline constexpr std::string_view kCycleClouds = "CycleClouds";                             ///< 雲の見本: 雲の量を 0 → 0.35 → 0.7 → 0.95 → 0 と回す（Y。9e2w の b⑤）
    inline constexpr std::string_view kSaveDemo = "SaveDemo";                                   ///< 積む箱と経過時間を demo_save.json に保存する（F6。8b のセーブの見本）
    inline constexpr std::string_view kLoadDemo = "LoadDemo";                                   ///< demo_save.json を読み戻す（F7。8b のセーブの見本）
    inline constexpr std::string_view kMove = "Move";                                           ///< 橙の点光源を XZ の面で動かす（矢印キー、十字キー、左スティック。Axis2D）
    inline constexpr std::string_view kQuit = "Quit";                                           ///< 終わる（Esc。Release だけ）
    inline constexpr std::string_view kScreenshot = "Screenshot";                               ///< 画面を PNG に撮る（F9、パッドの Start）
    inline constexpr std::string_view kToggleFullscreen = "ToggleFullscreen";                   ///< 全画面（枠なしの最大化）にするか戻す（F11。Debug と Release。Alt+Enter は Engine（Window）が受ける。8d）
    inline constexpr std::string_view kToggleDebugLines = "ToggleDebugLines";                   ///< デバッグの線を出す・消す（F1。Debug だけ）
    inline constexpr std::string_view kReloadShaders = "ReloadShaders";                         ///< Engine の標準のシェーダーと Game のシェーダーを元の .hlsl から読み直す（F5。Debug だけ）
    inline constexpr std::string_view kStartDemo = "StartDemo";                                 ///< TitleScene から LoadingScene へ（Enter、パッドの X。8e の ④）
    inline constexpr std::string_view kBackToTitle = "BackToTitle";                             ///< DemoScene と LoadingScene から TitleScene へ（Backspace、パッドの Back。8e の ④）

    // 撮影用の Scene（Source/Game/Photo/。ポートフォリオの写真）の操作。組 Photo は撮影の Scene の間だけ有効（PhotoController が替える）。
    // 数字のキーは、DirectX11_Framework の撮影用の Scene と同じ（その Scene の見せ方を 1 つずつ切り替える。テンキーの数字は使わない）
    inline constexpr std::string_view kPhotoMap = "Photo";                  ///< 組: 撮影用の Scene の見せ方の切り替えとカメラの操作
    inline constexpr std::string_view kPhotoVariant1 = "PhotoVariant1";     ///< その Scene の見せ方の切り替えの 1 つ目（1）
    inline constexpr std::string_view kPhotoVariant2 = "PhotoVariant2";     ///< その Scene の見せ方の切り替えの 2 つ目（2）
    inline constexpr std::string_view kPhotoVariant3 = "PhotoVariant3";     ///< その Scene の見せ方の切り替えの 3 つ目（3）
    inline constexpr std::string_view kPhotoVariant5 = "PhotoVariant5";     ///< その Scene の見せ方の切り替えの 5 つ目（5）
    inline constexpr std::string_view kPhotoVariant4 = "PhotoVariant4";     ///< その Scene の見せ方の切り替えの 4 つ目（4）
    inline constexpr std::string_view kPhotoNextCamera = "PhotoNextCamera"; ///< カメラを、用意した次の置き場所へ（C）
    inline constexpr std::string_view kTestMap = "Tests";                   ///< 組: テストの Scene（Source/Game/Scenes/Tests/）の操作（FW12-SCN-001）
    inline constexpr std::string_view kTestCamera1 = "TestCamera1";         ///< テストの Scene のカメラの 1 つ目の置き場所へ（1）
    inline constexpr std::string_view kTestCamera2 = "TestCamera2";         ///< テストの Scene のカメラの 2 つ目の置き場所へ（2）
    inline constexpr std::string_view kTestVariant1 = "TestVariant1";       ///< テストの Scene の形の切り替えの 1 つ目（1）
    inline constexpr std::string_view kTestVariant2 = "TestVariant2";       ///< テストの Scene の形の切り替えの 2 つ目（2）
    inline constexpr std::string_view kTestVariant3 = "TestVariant3";       ///< テストの Scene の形の切り替えの 3 つ目（3）
    inline constexpr std::string_view kTestVariant4 = "TestVariant4";       ///< テストの Scene の形の切り替えの 4 つ目（4）
    inline constexpr std::string_view kTestNextCamera = "TestNextCamera";   ///< テストの Scene のカメラを、用意した次の置き場所へ（C）

    /// @brief 名前から操作の持ち手を引く（Scene の OnLoad と Component の OnStart で 1 回。毎フレーム引かない）。
    /// @param actions 引く InputActions
    /// @param name    操作の名前（この名前空間の定数）
    /// @return 持ち手。GameMain::RegisterInputActions で登録していない名前なら、アサートで知らせて無効の持ち手（読むと InputActions がアサートで知らせ、false か 0）
    [[nodiscard]] inline Engine::InputActionId Find(const Engine::InputActions& actions, std::string_view name) {
        const std::optional<Engine::InputActionId> action = actions.FindAction(name);
        ENGINE_ASSERT(action.has_value(), "An input action is not registered (GameMain::RegisterInputActions).");
        return action.value_or(Engine::InputActionId{});
    }
} // namespace GameActions
