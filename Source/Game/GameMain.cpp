#include "Game/GameMain.h"

#include <chrono>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "Engine/Core/Application.h"
#include "Engine/Graphics/Resources/AssetManager.h"
#include "Engine/Platform/Input.h"
#include "Engine/Platform/InputActions.h"
#include "Engine/Render/RenderSystem.h"
#include "Engine/Scene/SceneManager.h"
#include "Engine/Scene/World.h"
#include "Engine/Utility/Logger.h"
#include "Game/GameActions.h"
#include "Game/Photo/PhotoController.h"
#include "Game/Photo/PhotoKit.h"
#include "Game/Photo/PhotoSakuraAssets.h"
#include "Game/Photo/PhotoWaterAssets.h"
#include "Game/Photo/PhotoScene.h"
#include "Game/Photo/PhotoSceneCatalog.h"
#include "Game/SampleUi.h"
#include "Game/SceneFlow.h"
#include "Game/Scenes/Tests/RenderBaselineTerrainView.h"
#include "Game/Scenes/Tests/TestSceneCatalog.h"
#include "Game/Scenes/Tests/TestSceneHelp.h"
#include "Game/Scenes/Tests/TreeShadowTestTrees.h"
#include "Game/Scenes/DemoScene.h"

#if ENGINE_DEBUG_TOOLS
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>

#include "Engine/DebugTools/DebugImGuiSystem.h"
#include "Engine/DebugTools/EditorMenu.h"
#include "Engine/DebugTools/ProjectPanel.h"
#include "Engine/Platform/Window.h"
#include "Engine/Graphics/GraphicsDevice.h"
#include "Engine/Graphics/ShaderCompiler.h"
#include "Engine/Platform/Audio/AudioSystem.h"
#include "Engine/Platform/SaveStore.h"
#include "Engine/Platform/Time.h"
#include "Engine/Platform/UserDataFolder.h"
#include "Engine/Render/FrameTimings.h"
#include "Engine/Scene/QualitySettings.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/Math/Vector2.h"
#include "Engine/Utility/StringConvert.h"
#include "ThirdParty/imgui/imgui.h"

namespace {
    /// @brief 撮影用の Scene の説明の文（Scene の名前、数字のキーの説明、今の状態、カメラの置き場所、キー）。Game の窓の絵の左上に重ねる（配置の頼み 2026-11-25 の問 D3 の A。
    ///        前は「デバッグ」の窓の撮影の▷）。撮影用の Scene でなければ空。
    /// @param controller   撮影用の Scene の司令
    /// @param renderSystem 視錐台のカリングの数（DemoLodScene）を読む
    [[nodiscard]] std::string MakePhotoOverlayText(const PhotoController& controller, const Engine::RenderSystem& renderSystem, Engine::DebugLanguage language) {
        const PhotoScene* scene = controller.FindActiveScene();
        if (scene == nullptr) {
            return {};
        }
        // Scene の名前と数字のキーの説明と、切り替えた後の状態（Scene が日本語で持つので、言語によらず同じ）
        std::string text = Engine::WideToUtf8(scene->GetHeading());
        if (!scene->GetKeyHelp().empty()) {
            text += "\n" + Engine::WideToUtf8(scene->GetKeyHelp());
        }
        if (!scene->GetStatusText().empty()) {
            text += std::format("\n{}: {}", Engine::SelectDebugText(language, "今の状態", "State"), Engine::WideToUtf8(scene->GetStatusText()));
        }
        // 視錐台のカリングを切り替える撮影の Scene（DemoLodScene）: 絵は同じなので、メインの視点の描く数と切った数を出す（前の Draw の数）
        if (scene->GetRenderOverrides().m_isFrustumCullingEnabled.has_value()) {
            const Engine::FrustumCullingStats& stats = renderSystem.GetFrustumCullingStats();
            text += std::format("\n{}: {} / {}（{} {}）", Engine::SelectDebugText(language, "視錐台のカリング 描く数 / 物の数", "Frustum culling drawn / objects"), stats.m_visibleCount,
                stats.m_objectCount, Engine::SelectDebugText(language, "切った数", "culled"), stats.m_objectCount - stats.m_visibleCount);
        }
        // 遮蔽のカリングを切り替える撮影の Scene（DemoOcclusionScene）: メインの視点の候補と、段ごとに描いた数と、遮蔽で外した数を出す（数フレーム前。DOD-2 の ⑧'）
        if (scene->GetRenderOverrides().m_isOcclusionCullingEnabled.has_value()) {
            const Engine::OcclusionStats& occlusion = renderSystem.GetOcclusionStats();
            text += std::format("\n{}: {} / {} / {} / {}", Engine::SelectDebugText(language, "遮蔽 候補 / 1 段目 / 2 段目 / 外した", "Occlusion candidates / phase 1 / phase 2 / occluded"),
                occlusion.m_candidateCount, occlusion.m_phase1Count, occlusion.m_phase2Count, occlusion.m_occludedCount);
        }
        text += std::format("\n{}: {} / {}", Engine::SelectDebugText(language, "カメラの置き場所", "Camera preset"), scene->GetCameraPoseIndex() + 1, scene->GetCameraPoseCount());
        // Debug の F9 は Game の窓の中身（最後の的）を撮るので、デバッグの線（光の範囲など）は写るが、この説明は写らない
        text += Engine::SelectDebugText(language, "\n1〜5: 見せ方の切り替え、C: カメラの置き場所、F9: 撮る（この説明は写らない。線は写るので帯の Gizmos を切る）",
            "\n1-5: switch the variants, C: camera preset, F9: shoot (this help is not captured; turn off Gizmos on the toolbar, lines are)");
        return text;
    }

    /// @brief テストの Scene の説明の文（今の Scene に TestSceneHelp があれば、その文。無ければ空）。Game の窓の絵の左上に、撮影用の Scene の説明と同じく重ねる。
    /// @param scene 今の Scene（無ければ nullptr）
    [[nodiscard]] std::string MakeTestSceneOverlayText(const Engine::Scene* scene) {
        if (scene == nullptr) {
            return {};
        }
        // 最初の 1 つだけ読む（テストの Scene は 1 つだけ付ける）
        auto helps = scene->GetComponents<TestSceneHelp>();
        return helps.begin() != helps.end() ? Engine::WideToUtf8((*helps.begin())->GetText()) : std::string();
    }
} // namespace
#endif

GameMain::GameMain() = default;

GameMain::~GameMain() = default;

namespace {
    /// @brief 最初の Scene の名前（回帰テストの組の scene と、起動の引数 --scene=<名前>）で使える、見本の流れの Scene の名前（撮影用の Scene は
    ///        PhotoSceneCatalog の名前、テストの Scene は TestSceneCatalog の名前）。
    constexpr std::string_view kDemoSceneName = "DemoScene";
    constexpr std::string_view kTitleSceneName = "TitleScene";
    constexpr std::string_view kLoadingSceneName = "LoadingScene";

    /// @brief 撮影用の Scene の名前から種類を引く（無ければ std::nullopt）。
    std::optional<PhotoSceneId> FindPhotoSceneIdByName(std::string_view name) {
        for (const PhotoSceneInfo& info : GetPhotoSceneInfos()) {
            if (info.m_name == name) {
                return info.m_id;
            }
        }
        return std::nullopt;
    }

    /// @brief テストの Scene の名前から種類を引く（無ければ std::nullopt）。
    std::optional<TestSceneId> FindTestSceneIdByName(std::string_view name) {
        for (const TestSceneInfo& info : GetTestSceneInfos()) {
            if (info.m_name == name) {
                return info.m_id;
            }
        }
        return std::nullopt;
    }

    /// @brief 最初の Scene にできる名前か（見本の流れの 3 つ、撮影用の Scene、テストの Scene）。
    bool IsKnownSceneName(std::string_view name) {
        return name == kDemoSceneName || name == kTitleSceneName || name == kLoadingSceneName || FindPhotoSceneIdByName(name).has_value() ||
               FindTestSceneIdByName(name).has_value();
    }

    /// @brief 最初の Scene にできる名前を、, でつないだ文（知らない名前の Error に添える）。
    std::string JoinKnownSceneNames() {
        std::string text = std::format("{}, {}, {}", kTitleSceneName, kLoadingSceneName, kDemoSceneName);
        for (const PhotoSceneInfo& info : GetPhotoSceneInfos()) {
            text += std::format(", {}", info.m_name);
        }
        for (const TestSceneInfo& info : GetTestSceneInfos()) {
            text += std::format(", {}", info.m_name);
        }
        return text;
    }
} // namespace

bool GameMain::OnInitialize(Engine::Application& application) {
    m_application = &application;
    // 性能と描画の回帰テスト（Backlog の 11）の最初の Scene の名前を、何も作る前に確かめる（作った後に false を返すと、持っている Mesh を壊れたデバイスに返しに行くため）
    const std::string* const regressionSceneName = application.FindRegressionSceneName();
    if (regressionSceneName != nullptr && !IsKnownSceneName(*regressionSceneName)) {
        ENGINE_LOG_ERROR(std::format("failed: the regression test scene \"{}\" is unknown (known scenes: {}).", *regressionSceneName, JoinKnownSceneNames()));
        return false;
    }
    // 最初の Scene の名前: 回帰テストの組の名前、無ければ起動の引数 --scene=<名前>（Debug と Development だけ）。どちらも無ければ DemoScene
    const std::string* startupSceneName = regressionSceneName;
#if ENGINE_DEBUG_TOOLS
    if (startupSceneName == nullptr) {
        startupSceneName = application.FindStartupSceneName();
        if (startupSceneName != nullptr && !IsKnownSceneName(*startupSceneName)) {
            ENGINE_LOG_ERROR(std::format("failed: the startup scene \"{}\" (--scene) is unknown; it starts with {} (known scenes: {}).", *startupSceneName, kDemoSceneName,
                JoinKnownSceneNames()));
            startupSceneName = nullptr;
        }
        else if (startupSceneName != nullptr) {
            ENGINE_LOG_INFO(std::format("GameMain: it starts with the scene {} (--scene).", *startupSceneName));
        }
    }
#endif
    // 見せ方の名前（回帰テストの組の variant、起動の引数 --scene-variant）を読むのはテストの Scene だけ。ほかの Scene に付けたら誤り（回帰テストは失敗にする。
    // 書き間違いで既定の見せ方のまま撮らないため）
    if (const std::string* const variant = application.FindSceneVariant();
        variant != nullptr && (startupSceneName == nullptr || !FindTestSceneIdByName(*startupSceneName).has_value())) {
        ENGINE_LOG_ERROR(std::format("failed: the scene variant \"{}\" is only for a test scene (the first scene is {}).", *variant,
            startupSceneName != nullptr ? *startupSceneName : std::string(kDemoSceneName)));
        if (regressionSceneName != nullptr) {
            return false;
        }
    }
    // Game の操作を登録する（Scene より先。DemoScene、TitleScene、LoadingScene と HopSequence は OnLoad / OnStart で名前から引く）
    RegisterInputActions(application.GetInputActions());
#if ENGINE_DEBUG_TOOLS
    // 「ゲームのデバッグ」の窓の場所は、従来の配置では右の下（インスペクターの下。8c-1）、ほかの配置では見る物のタブ（4 列では前に出す。ID は題名の ### の後ろ。
    // 前の名前「デバッグ」の ID のまま、imgui.ini の配置を引き継ぐ）
    application.GetDebugImGuiSystem().RegisterDefaultDock("Debug", Engine::DebugDockArea::RightBottom);
    // メニューの帯の「窓」に、Game の窓（「ゲームのデバッグ」と ImGui のデモ）を足す（Engine の窓の後。エンジン化の E0b の問 M5 の A）
    Engine::EditorMenu& editorMenu = application.GetDebugImGuiSystem().GetEditorMenu();
    editorMenu.AddItem({ .m_menu = Engine::EditorMenuKind::Window, .m_label = "ゲームのデバッグ", .m_labelEnglish = "Game debug", .m_order = 200, .m_hasSeparatorBefore = true,
        .m_onSelected = [this] { m_isDebugWindowVisible = !m_isDebugWindowVisible; }, .m_isChecked = [this] { return m_isDebugWindowVisible; } });
    editorMenu.AddItem({ .m_menu = Engine::EditorMenuKind::Window, .m_label = "ImGui のデモ", .m_labelEnglish = "ImGui demo", .m_order = 210,
        .m_onSelected = [this] { m_isImGuiDemoVisible = !m_isImGuiDemoVisible; }, .m_isChecked = [this] { return m_isImGuiDemoVisible; } });
#endif
    // 立方体などの形（MeshPrimitives）はファイルではないので、コードで作って SceneFlow に渡す（ファイルの資産は AssetManager で読む）
    std::optional<DemoMeshes> meshes = DemoScene::TryCreateMeshes(application.GetGraphicsDevice());
    if (!meshes.has_value()) {
        return false;
    }
    // 地形の見本（J）の Material に使う、標準の Terrain のシェーダー（層の塗り分け。9e2n）
    meshes->m_terrainShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::Terrain);
    // 撮影用の Scene の形も、SceneFlow を作る前に作る（失敗して false を返すと OnFinalize は呼ばれず、GameMain は Application の Finalize
    // （GraphicsDevice を壊す）の後に壊れるので、ここより後で失敗すると、SceneFlow が持つ Mesh が壊れたデバイスに返しに行く）
    std::optional<PhotoMeshes> photoMeshes = TryCreatePhotoMeshes(application.GetGraphicsDevice());
    if (!photoMeshes.has_value()) {
        return false;
    }
    const std::shared_ptr<Engine::Shader>& litShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::Lit);
    const std::shared_ptr<Engine::Shader>& toonShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::Toon);
    const std::shared_ptr<Engine::Shader>& pbrShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::Pbr);
    // 見本の UI の字体（3 つの Scene が使う。SceneFlow が持つので、Scene を切り替えても字のアトラスを作り直さない。無い PC では Error が 1 回出て nullptr）
    std::shared_ptr<Engine::Font> uiFont = application.GetAssetManager().LoadFont(SampleUi::kFontFamily);
    // 見本の流れ（DemoScene → TitleScene → LoadingScene → DemoScene）の Scene を作る口。最初の Scene は DemoScene（黒から明るくしない。撮る絵と確かめの道を変えない。8e の ④）
    m_sceneFlow = std::make_unique<SceneFlow>(std::move(*meshes), litShader, toonShader, pbrShader, std::move(uiFont));
    // 最初の Scene が撮影用かテストの Scene のときは、撮影の材料を作った後に、その Scene を最初の Scene にする（下）
    if (startupSceneName == nullptr || *startupSceneName == kDemoSceneName) {
        application.GetWorld().GetSceneManager().Request(m_sceneFlow->CreateDemo(false));
    }
    else if (*startupSceneName == kTitleSceneName) {
        application.GetWorld().GetSceneManager().Request(m_sceneFlow->CreateTitle());
    }
    else if (*startupSceneName == kLoadingSceneName) {
        application.GetWorld().GetSceneManager().Request(m_sceneFlow->CreateLoading());
    }
    // 撮影用の Scene（ポートフォリオの写真）の材料と、比べのキーの司令。Scene はプロジェクトの窓の「場面」から選ぶ（Debug だけ）
    m_photoKit = std::make_unique<PhotoKit>(PhotoKit{ std::move(*photoMeshes), litShader, toonShader, pbrShader, m_sceneFlow->GetUiFont() });
    m_photoKit->m_terrainShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::Terrain);
    m_photoKit->m_mtoonShader = application.GetRenderSystem().GetStandardShader(Engine::StandardShader::MToon);
    // 桜とたき火の Scene の材料は重いので、その Scene を初めて開いたときに 1 回だけ作る（PhotoKit が持つので、GraphicsDevice より先に手放す）。
    // Release でも作る（2026-12-11。Release の重さを測り、最初の Scene にもできるように。前は Debug と Development だけで、Release は平らな地面で開いた）
    m_photoKit->m_loadSakuraAssets = [&device = application.GetGraphicsDevice(), cache = std::shared_ptr<const PhotoSakuraAssets>(), hasTried = false]() mutable {
        if (!hasTried) {
            hasTried = true;
            const auto start = std::chrono::steady_clock::now();
            if (std::optional<PhotoSakuraAssets> assets = TryCreatePhotoSakuraAssets(device)) {
                cache = std::make_shared<const PhotoSakuraAssets>(std::move(*assets));
                ENGINE_LOG_INFO(std::format("GameMain: created the DemoSakuraScene assets in {} ms.", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
            }
            else {
                ENGINE_LOG_WARN("GameMain: the terrain, tree and grass of the photo scene DemoSakuraScene could not be created; it uses a flat ground instead.");
            }
        }
        return cache;
    };
#if ENGINE_DEBUG_TOOLS
    // 水面と滝の Scene の材料も、その Scene を初めて開いたときに 1 回だけ作る
    m_photoKit->m_loadWaterAssets = [&device = application.GetGraphicsDevice(), cache = std::shared_ptr<const PhotoWaterAssets>(), hasTried = false]() mutable {
        if (!hasTried) {
            hasTried = true;
            if (std::optional<PhotoWaterAssets> assets = TryCreatePhotoWaterAssets(device)) {
                cache = std::make_shared<const PhotoWaterAssets>(std::move(*assets));
            }
            else {
                ENGINE_LOG_WARN("GameMain: the terrain and stream of the photo scene DemoWaterScene could not be created; it uses a flat ground instead.");
            }
        }
        return cache;
    };
#endif
    // 木の影のテストの Scene の木も、その Scene を初めて開いたときに 1 回だけ作る（Release でも重さを測るので、どの構成でも入れる。T1）
    m_photoKit->m_loadTreeShadowTrees = [&device = application.GetGraphicsDevice(), cache = std::shared_ptr<const TreeShadowTestTrees>(), hasTried = false]() mutable {
        if (!hasTried) {
            hasTried = true;
            if (std::optional<TreeShadowTestTrees> trees = TryCreateTreeShadowTestTrees(device)) {
                cache = std::make_shared<const TreeShadowTestTrees>(std::move(*trees));
            }
        }
        return cache;
    };
    // 描画の基準の場面の地形の視点の材料も、その見せ方を初めて開いたときに 1 回だけ作る（Release でも基準の絵を撮るので、どの構成でも入れる）
    m_photoKit->m_loadRenderBaselineTerrain = [&device = application.GetGraphicsDevice(), cache = std::shared_ptr<const RenderBaselineTerrainAssets>(),
                                                  hasTried = false]() mutable {
        if (!hasTried) {
            hasTried = true;
            if (std::optional<RenderBaselineTerrainAssets> assets = TryCreateRenderBaselineTerrainAssets(device)) {
                cache = std::make_shared<const RenderBaselineTerrainAssets>(std::move(*assets));
            }
        }
        return cache;
    };
    m_photoController = std::make_unique<PhotoController>();
    m_photoController->Initialize(application.GetInputActions());
    if (startupSceneName != nullptr) {
        if (const std::optional<PhotoSceneId> photoSceneId = FindPhotoSceneIdByName(*startupSceneName)) {
            application.GetWorld().GetSceneManager().Request(CreatePhotoScene(*photoSceneId, PhotoContext{ m_photoKit.get(), m_photoController.get() }));
        }
        else if (const std::optional<TestSceneId> testSceneId = FindTestSceneIdByName(*startupSceneName)) {
            const std::string* const variant = application.FindSceneVariant();
            application.GetWorld().GetSceneManager().Request(CreateTestScene(*testSceneId, TestContext{ m_photoKit.get(), variant != nullptr ? *variant : std::string() }));
        }
    }
#if ENGINE_DEBUG_TOOLS
    // 撮影用の Scene の間だけ、説明と状態を Game の窓の左上に重ねる（Game の窓の帯の「説明」で消せる。F9 の写真には写らない。問 D3 の A）。OnFinalize で外す
    application.SetGameViewOverlayTextSource([this](Engine::DebugLanguage language) {
        std::string text = m_photoController != nullptr ? MakePhotoOverlayText(*m_photoController, m_application->GetRenderSystem(), language) : std::string();
        // テストの Scene の間は、その Scene の説明（TestSceneHelp）を出す（FW12-SCN-001）
        if (text.empty()) {
            text = MakeTestSceneOverlayText(m_application->GetWorld().GetSceneManager().FindCurrent());
        }
        return text;
    });
#endif
#if ENGINE_DEBUG_TOOLS
    // プロジェクトの窓の「場面（C++ のクラス）」に、見本の流れの 3 つを並べる（「この場面に切り替える」で、作った Scene を SceneManager::Request に渡す。
    // 切り替えの予約が残っている間は押せない。8c-3）。項目の関数は m_sceneFlow と SceneManager を借りるので、OnFinalize で消す
    Engine::SceneManager& sceneManager = application.GetWorld().GetSceneManager();
    const auto canSwitch = [&sceneManager] { return !sceneManager.HasPendingRequest(); };
    Engine::ProjectPanel& projectPanel = application.GetProjectPanel();
    projectPanel.AddSceneItem({ std::string(kTitleSceneName), "Source/Game/Scenes/TitleScene.h", [this, &sceneManager] { sceneManager.Request(m_sceneFlow->CreateTitle()); }, canSwitch });
    projectPanel.AddSceneItem({ std::string(kLoadingSceneName), "Source/Game/Scenes/LoadingScene.h", [this, &sceneManager] { sceneManager.Request(m_sceneFlow->CreateLoading()); }, canSwitch });
    projectPanel.AddSceneItem({ std::string(kDemoSceneName), "Source/Game/Scenes/DemoScene.h", [this, &sceneManager] { sceneManager.Request(m_sceneFlow->CreateDemo(false)); }, canSwitch });
    // 撮影用の Scene（Source/Game/Scenes/Demo/）を、見本の流れの後に「撮影」の組として並べる（最初は畳んでおく。FW12-SCN-002）
    for (const PhotoSceneInfo& info : GetPhotoSceneInfos()) {
        const PhotoSceneId id = info.m_id;
        projectPanel.AddSceneItem({ .m_name = std::string(info.m_name), .m_definitionPath = std::string(info.m_definitionPath),
            .m_switchTo = [this, &sceneManager, id] { sceneManager.Request(CreatePhotoScene(id, PhotoContext{ m_photoKit.get(), m_photoController.get() })); },
            .m_canSwitch = canSwitch, .m_groupLabel = "撮影", .m_groupLabelEnglish = "Photo" });
    }
    // テストの Scene（Source/Game/Scenes/Tests/）を「テスト」の組として並べる（最初から開いておく。FW12-SCN-001）
    for (const TestSceneInfo& info : GetTestSceneInfos()) {
        const TestSceneId id = info.m_id;
        projectPanel.AddSceneItem({ .m_name = std::string(info.m_name), .m_definitionPath = std::string(info.m_definitionPath),
            .m_switchTo = [this, &sceneManager, id] { sceneManager.Request(CreateTestScene(id, TestContext{ m_photoKit.get() })); }, .m_canSwitch = canSwitch,
            .m_groupLabel = "テスト", .m_groupLabelEnglish = "Tests", .m_isGroupOpenByDefault = true });
    }
#endif
    return true;
}

#if ENGINE_DEBUG_TOOLS
void GameMain::OnBeforeSaveSettings() {
    // 撮影用の Scene が変えた RenderSystem の設定（MSAA の数など）を元に戻してから書く（settings.json に撮影用の値を残さない。撮影用の Scene の間なら、
    // 次のフレームの PhotoController::Update がかけ直す）
    if (m_photoController != nullptr) {
        m_photoController->RestoreRenderSettings(*m_application);
    }
}
#endif

void GameMain::OnFinalize() {
    // 撮影用の Scene が変えた RenderSystem の設定（MSAA の数など）を戻してから保存する（撮影の比べの値を settings.json に残さない）
    if (m_photoController != nullptr) {
        m_photoController->RestoreRenderSettings(*m_application);
    }
    // 設定（窓の大きさ、音量、言語など）を、利用者のフォルダの settings.json に残す（書く時は Game が決める。8b。書けなければ Error のログ）
    m_application->SaveSettings();
#if ENGINE_DEBUG_TOOLS
    // プロジェクトの窓の場面の項目は、m_sceneFlow と SceneManager を借りているので、先に消す（Game の窓の説明の文の関数も、m_photoController を借りるので外す）
    m_application->GetProjectPanel().ClearSceneItems();
    m_application->SetGameViewOverlayTextSource({});
#endif
    // 見本の流れの口が持つ DemoScene の材料（形の Mesh とシェーダー）と UI の字体を手放す（Scene は World の Finalize で下りた後。AssetManager と
    // GraphicsDevice の Finalize の前。8e の ④）
    m_sceneFlow.reset();
    // 撮影用の Scene の材料も同じ時に手放す（撮影の Scene は World の Finalize で下りた後なので、司令の登録も外れている）
    m_photoKit.reset();
    m_photoController.reset();
    m_application = nullptr;
}

void GameMain::RegisterInputActions(Engine::InputActions& actions) {
    // 名前は GameActions.h の定数、割り当てはここにだけ書く（FW12-INP-001）。Scene と Component は FindAction で名前から持ち手を引く
    const Engine::InputActionMapId play = actions.AddMap(GameActions::kPlayMap);
    const Engine::InputActionMapId system = actions.AddMap(GameActions::kSystemMap);
    const Engine::InputActionMapId flow = actions.AddMap(GameActions::kFlowMap);

    // Play: ゲームの中の操作（DemoScene と HopSequence が読む）
    const Engine::InputActionId beep = actions.AddAction(play, GameActions::kBeep, Engine::InputActionKind::Button);
    actions.AddBinding(beep, Engine::InputBinding::FromKey(Engine::Key::Space));
    actions.AddBinding(beep, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::A));
    const Engine::InputActionId hop = actions.AddAction(play, GameActions::kHop, Engine::InputActionKind::Button);
    actions.AddBinding(hop, Engine::InputBinding::FromKey(Engine::Key::C));
    actions.AddBinding(hop, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::B));
    actions.AddBinding(actions.AddAction(play, GameActions::kTogglePost, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::G));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleAmbientOcclusion, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::O));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleDissolve, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::T));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleGltfSamples, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::M));
    actions.AddBinding(actions.AddAction(play, GameActions::kTogglePbrSamples, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::B));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleEnvironmentLighting, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::L));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleComputeSamples, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::H));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleTerrainSample, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::J));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleUiSamples, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::U));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleManyLights, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::I));
    actions.AddBinding(actions.AddAction(play, GameActions::kCycleTimeOfDay, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::K));
    actions.AddBinding(actions.AddAction(play, GameActions::kToggleDarkRoom, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::N));
    actions.AddBinding(actions.AddAction(play, GameActions::kCycleClouds, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Y));
    actions.AddBinding(actions.AddAction(play, GameActions::kCycleWeather, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::P));
    actions.AddBinding(actions.AddAction(play, GameActions::kSaveDemo, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::F6));
    actions.AddBinding(actions.AddAction(play, GameActions::kLoadDemo, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::F7));
    // Move（Axis2D）: 矢印キーと十字キーの複合（斜めは長さ 1 に収まる）と、左スティック。x は右、y は奥（上）が正
    const Engine::InputActionId move = actions.AddAction(play, GameActions::kMove, Engine::InputActionKind::Axis2D);
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::Right, Engine::InputAxisPart::PositiveX));
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::Left, Engine::InputAxisPart::NegativeX));
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::Up, Engine::InputAxisPart::PositiveY));
    actions.AddBinding(move, Engine::InputBinding::FromKey(Engine::Key::Down, Engine::InputAxisPart::NegativeY));
    actions.AddBinding(move, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::DPadRight, Engine::InputAxisPart::PositiveX));
    actions.AddBinding(move, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::DPadLeft, Engine::InputAxisPart::NegativeX));
    actions.AddBinding(move, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::DPadUp, Engine::InputAxisPart::PositiveY));
    actions.AddBinding(move, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::DPadDown, Engine::InputAxisPart::NegativeY));
    actions.AddBinding(move, Engine::InputBinding::FromGamepadStick(Engine::GamepadSide::Left));

    // System: ゲームの外の操作（GameMain と、DemoScene の ToggleDebugLines が読む）
    m_quitAction = actions.AddAction(system, GameActions::kQuit, Engine::InputActionKind::Button);
    actions.AddBinding(m_quitAction, Engine::InputBinding::FromKey(Engine::Key::Escape));
    // Screenshot: F12 は、デバッガーを付けていると止められるキーで、PrintScreen は WM_KEYDOWN が来ないので使わない
    m_screenshotAction = actions.AddAction(system, GameActions::kScreenshot, Engine::InputActionKind::Button);
    actions.AddBinding(m_screenshotAction, Engine::InputBinding::FromKey(Engine::Key::F9));
    actions.AddBinding(m_screenshotAction, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::Start));
    // ToggleFullscreen（F11。8d）: 全画面にするか戻す。Alt+Enter は Engine（Window）が受けるので、ここには割り当てない（Enter を使う StartDemo と重ならない）
    m_toggleFullscreenAction = actions.AddAction(system, GameActions::kToggleFullscreen, Engine::InputActionKind::Button);
    actions.AddBinding(m_toggleFullscreenAction, Engine::InputBinding::FromKey(Engine::Key::F11));
#if ENGINE_DEBUG_TOOLS
    actions.AddBinding(actions.AddAction(system, GameActions::kToggleDebugLines, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::F1));
    m_reloadShadersAction = actions.AddAction(system, GameActions::kReloadShaders, Engine::InputActionKind::Button);
    actions.AddBinding(m_reloadShadersAction, Engine::InputBinding::FromKey(Engine::Key::F5));
#endif

    // Flow: 見本の流れ（TitleScene、LoadingScene、DemoScene が読む。8e の ④）。パッドは Play と System と重ならないボタンにする
    const Engine::InputActionId startDemo = actions.AddAction(flow, GameActions::kStartDemo, Engine::InputActionKind::Button);
    actions.AddBinding(startDemo, Engine::InputBinding::FromKey(Engine::Key::Enter));
    actions.AddBinding(startDemo, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::X));
    const Engine::InputActionId backToTitle = actions.AddAction(flow, GameActions::kBackToTitle, Engine::InputActionKind::Button);
    actions.AddBinding(backToTitle, Engine::InputBinding::FromKey(Engine::Key::Backspace));
    actions.AddBinding(backToTitle, Engine::InputBinding::FromGamepadButton(Engine::GamepadButton::Back));

    // Photo: 撮影用の Scene の見せ方の切り替え（数字のキー 1〜5）とカメラ（C）。PhotoController が読み、撮影の Scene の間だけ有効にする。Play の組は
    // その間も有効なので C は Play の Hop にも数えられるが、Hop を読むのは DemoScene の HopSequence だけなので、撮影用の Scene では C はカメラにだけ効く
    const Engine::InputActionMapId photo = actions.AddMap(GameActions::kPhotoMap);
    actions.AddBinding(actions.AddAction(photo, GameActions::kPhotoVariant1, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit1));
    actions.AddBinding(actions.AddAction(photo, GameActions::kPhotoVariant2, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit2));
    actions.AddBinding(actions.AddAction(photo, GameActions::kPhotoVariant3, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit3));
    actions.AddBinding(actions.AddAction(photo, GameActions::kPhotoVariant4, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit4));
    actions.AddBinding(actions.AddAction(photo, GameActions::kPhotoVariant5, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit5));
    actions.AddBinding(actions.AddAction(photo, GameActions::kPhotoNextCamera, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::C));

    // Tests: テストの Scene の操作。読むのはテストの Scene だけ（撮影用の Scene と DemoScene の間は、読む物が居ないので効かない）。同じキーを違う名前に結んでいるが、
    // どの名前を読むかは開いているテストの Scene ごとに違う（カメラの置き場所 1・2 と、形の切り替えの 3・4 は PathTraceTestScene、形の切り替え 1〜4 とカメラ C は
    // PunctualShadowTestScene）
    const Engine::InputActionMapId tests = actions.AddMap(GameActions::kTestMap);
    actions.AddBinding(actions.AddAction(tests, GameActions::kTestCamera1, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit1));
    actions.AddBinding(actions.AddAction(tests, GameActions::kTestCamera2, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit2));
    actions.AddBinding(actions.AddAction(tests, GameActions::kTestVariant1, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit1));
    actions.AddBinding(actions.AddAction(tests, GameActions::kTestVariant2, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit2));
    actions.AddBinding(actions.AddAction(tests, GameActions::kTestVariant3, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit3));
    actions.AddBinding(actions.AddAction(tests, GameActions::kTestVariant4, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::Digit4));
    actions.AddBinding(actions.AddAction(tests, GameActions::kTestNextCamera, Engine::InputActionKind::Button), Engine::InputBinding::FromKey(Engine::Key::C));
}

void GameMain::OnUpdate([[maybe_unused]] float deltaTime) {
    // 操作は InputActions の名前で読む（キーとパッドの割り当ては RegisterInputActions にだけ書く。FW12-INP-001）
    const Engine::InputActions& actions = m_application->GetInputActions();
#if !ENGINE_DEBUG_TOOLS
    // Quit（Esc）: 今のフレームの終わりで終わる（Release だけ。エディターでは読まず、Esc で閉じも止まりもしない）
    if (actions.IsPressed(m_quitAction)) {
        m_application->RequestQuit();
    }
#endif
    // Screenshot（F9、パッドの Start）: 画面を PNG に撮る（実行ファイルの隣の Screenshots/。Debug と Release）
    if (actions.IsPressed(m_screenshotAction)) {
        m_application->RequestScreenshot();
    }
    // ToggleFullscreen（F11。8d）: 全画面（枠なしの最大化）にするか戻す（Debug と Release。Alt+Enter と同じ）
    if (actions.IsPressed(m_toggleFullscreenAction)) {
        m_application->SetFullscreen(!m_application->IsFullscreen());
    }
#if ENGINE_DEBUG_TOOLS
    // ReloadShaders（F5）: Engine の標準のシェーダーと Game のシェーダー（8h）を、元の .hlsl から読み直す（Debug だけ。「デバッグ」の窓の「シェーダー」の見出しのボタンと同じ）
    if (actions.IsPressed(m_reloadShadersAction)) {
        m_application->RequestShaderReload();
    }
#endif
    // 撮影用の Scene の数字のキー（見せ方の切り替え）と C（カメラ）、RenderSystem の設定（一時停止の間も、ここは毎フレーム呼ばれる）
    m_photoController->Update(*m_application);
}

#if ENGINE_DEBUG_TOOLS
// 「ゲームのデバッグ」の窓: Game の物だけを出す（Engine の物は、メニューの帯の「編集 > プロジェクトの設定」「窓 > 分析」「窓 > 描画」「ファイル」「資産」へ移した。
// 配置の頼み 2026-11-25 の ②。撮影用の Scene の説明は Game の窓に重ねる）。Game の物を足すときは、ここに見出しを足す
void GameMain::OnDebugGui() {
    Engine::DebugImGuiSystem& debugImGuiSystem = m_application->GetDebugImGuiSystem();
    const Engine::DebugLanguage language = debugImGuiSystem.GetLanguage();
    // 窓の題名とラベルは "<日本語>###<英語>" と "<英語>" で書く（ID は ### の後ろの英語なので、切り替えても窓の配置が変わらない。ID は前の名前の Debug のまま）
    // 窓を消している間（メニューの帯の「窓 > ゲームのデバッグ」か、窓の ×）は Begin も End も呼ばない
    const bool isDebugWindowShown = m_isDebugWindowVisible;
    if (isDebugWindowShown && ImGui::Begin(Engine::SelectDebugText(language, "ゲームのデバッグ###Debug", "Game debug###Debug"), &m_isDebugWindowVisible)) {
        ImGui::SeparatorText("DemoScene");
        ImGui::TextWrapped("%s", Engine::SelectDebugText(language, "SaveDemo（F6）: 保存、LoadDemo（F7）: 読み込み（利用者のフォルダ。「ファイル > 利用者のフォルダを開く」で開く）",
                                     "SaveDemo (F6): save, LoadDemo (F7): load (in the user data folder; File > Open user data folder)"));
        ImGui::TextWrapped("%s", Engine::SelectDebugText(language, "ToggleDissolve（T）: 左の Lit の球を Game のシェーダーの見本（溶ける）に切り替える",
                                     "ToggleDissolve (T): toggle the game shader sample (dissolve) on the left lit ball"));
        ImGui::TextDisabled("%s", Engine::SelectDebugText(language, "シェーダーの読み直しは F5 か「資産 > シェーダーを読み直す」（結果はログの窓）",
                                      "Reload shaders with F5 or Assets > Reload shaders (results in the Log window)"));
    }
    if (isDebugWindowShown) {
        ImGui::End();
    }
    if (m_isImGuiDemoVisible) {
        ImGui::ShowDemoWindow(&m_isImGuiDemoVisible);
    }
}
#endif
