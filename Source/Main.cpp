#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <vector>

#include <Windows.h>
#include <shellapi.h>

#include "Engine/Core/Application.h"
#include "Engine/Core/GameEntry.h"
#include "Engine/Core/GameModule.h"
#include "Engine/Platform/UserDataFolder.h"
#include "Engine/Utility/CommandLineOption.h"
#include "Engine/Utility/DebugLanguage.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"
#include "Game/GameVersion.h"

namespace {
    /// @brief 実行ファイルのあるフォルダ。
    std::filesystem::path GetExecutableDirectory() {
        std::wstring path(MAX_PATH, L'\0');
        for (;;) {
            const DWORD length = ::GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
            if (length < path.size()) {
                path.resize(length);
                break;
            }
            path.resize(path.size() * 2);
        }
        return std::filesystem::path(path).parent_path();
    }

    /// @brief 設定とセーブの置き場所を替える環境変数（手元の道具（LT12 の app_log.py と snap_shot.sh）が、空の一時のフォルダを渡す。
    ///        手元の settings.json を読まず、書かないため）。
    constexpr wchar_t kUserDataDirectoryVariable[] = L"FW12_USER_DATA_DIR";

    /// @brief Scene の切り替えの前後で VRAM の 1 行をファイルのログに書く環境変数（値が 1 のときだけ。LT12 の plan_v/check_v13.sh が渡す。Backlog 13）。
    constexpr wchar_t kGpuMemoryLogVariable[] = L"FW12_VRAM_LOG";

    /// @brief フレームの流れの測りの 1 行を 1 秒ごとにファイルのログに書く環境変数（値が 1 のときだけ。LT12 の plan_v/measure_v14.sh が渡す。Backlog 14）。
    constexpr wchar_t kFrameLatencyLogVariable[] = L"FW12_LATENCY_LOG";

    /// @brief 環境変数の値（無いか空なら std::nullopt）。
    std::optional<std::wstring> TryGetEnvironmentVariable(const wchar_t* name) {
        const DWORD length = ::GetEnvironmentVariableW(name, nullptr, 0);
        if (length <= 1) {
            return std::nullopt; // 無い（0）か、空（終わりの 0 だけの 1）
        }
        std::wstring value(length, L'\0');
        const DWORD written = ::GetEnvironmentVariableW(name, value.data(), length);
        if (written == 0 || written >= length) {
            return std::nullopt;
        }
        value.resize(written);
        return value;
    }

    /// @brief 性能と描画の回帰テストの組のファイル（.json）と出力のフォルダを渡す環境変数（Backlog の 11。手元の道具（LT12 の regress.sh）が渡す。
    ///        両方あるときだけ回帰テストとして走る（Engine::RegressionRun。全構成）。無ければ何も変わらない）。
    constexpr wchar_t kRegressionCaseVariable[] = L"FW12_REGRESSION_CASE";
    constexpr wchar_t kRegressionOutputVariable[] = L"FW12_REGRESSION_OUT";

    /// @brief PSO のディスクのキャッシュを切る環境変数（値が 0 のときだけ切る。12。測りと壊す確かめ用）。
    constexpr wchar_t kPipelineCacheVariable[] = L"FW12_PIPELINE_CACHE";
    constexpr wchar_t kAssetCacheVariable[] = L"FW12_ASSET_CACHE";

#if ENGINE_DEBUG_TOOLS
    /// @brief D3D12 の GPU ベースの検証を入れる環境変数（値が 1 のときだけ入れる。無いときと、ほかの値のときは切る）。手元の確かめの道具
    ///        （LT12 の app_log.py）が 1 を渡す（バリアの漏れなど、GPU ベースの検証にしか出ない誤りを見落とさないため）。
    constexpr wchar_t kGpuBasedValidationVariable[] = L"FW12_GPU_BASED_VALIDATION";

    /// @brief Development 構成で D3D12 のデバッグレイヤーを入れる環境変数（値が 1 のときだけ入れる。Debug 構成はいつも入れる。エンジン化の E0 ③）。
    constexpr wchar_t kD3D12DebugLayerVariable[] = L"FW12_D3D12_DEBUG_LAYER";

    /// @brief D3D12 のデバッグレイヤーを入れるか（Debug 構成はいつも。Development 構成は、環境変数 FW12_D3D12_DEBUG_LAYER が 1 のときだけ）。
    bool IsD3D12DebugLayerRequested() {
#if defined(ENGINE_D3D12_DEBUG_LAYER_BY_DEFAULT) && ENGINE_D3D12_DEBUG_LAYER_BY_DEFAULT
        return true;
#else
        const std::optional<std::wstring> value = TryGetEnvironmentVariable(kD3D12DebugLayerVariable);
        return value.has_value() && *value == L"1";
#endif
    }

    /// @brief 起動のときの再生と停止を決める環境変数（8c-2b）。手元の確かめの道具（LT12 の app_log.py）が、場面が動く形で走らせるために渡す。
    constexpr wchar_t kPlayOnStartVariable[] = L"FW12_PLAY_ON_START";

    /// @brief 起動のときに再生で始めるか（環境変数 FW12_PLAY_ON_START が 1 のときだけ再生で始める。無いときと、ほかの値のときは停止（編集）で始める）。
    bool IsPlayOnStartRequested() {
        const std::optional<std::wstring> value = TryGetEnvironmentVariable(kPlayOnStartVariable);
        return value.has_value() && *value == L"1";
    }

    /// @brief 保存したら裏で Game をビルドする形を切る環境変数（エンジン化の E4 ③）。LT12 の確かめ（起動の確かめ、測り）が、ビルドの鍵の外で MSBuild を走らせないために 0 を渡す。
    constexpr wchar_t kScriptAutoBuildVariable[] = L"FW12_SCRIPT_AUTO_BUILD";

    /// @brief 保存したら裏で Game をビルドしてよいか（環境変数 FW12_SCRIPT_AUTO_BUILD が 0 のときだけ切る。無いときと、ほかの値のときは settings.json に従う）。
    bool IsScriptAutoBuildAllowed() {
        const std::optional<std::wstring> value = TryGetEnvironmentVariable(kScriptAutoBuildVariable);
        return !(value.has_value() && *value == L"0");
    }

    /// @brief 確かめ用: 停止の間、このフレームの数ごとにスクリプトを読み直す（LT12 の確かめが、キーを押さずに差し替えを回す。エンジン化の E4 ②）
    constexpr wchar_t kScriptReloadFramesVariable[] = L"FW12_SCRIPT_RELOAD_FRAMES";

    std::uint32_t ReadScriptReloadFrames() {
        const std::optional<std::wstring> value = TryGetEnvironmentVariable(kScriptReloadFramesVariable);
        if (!value.has_value()) {
            return 0;
        }
        try {
            const unsigned long frames = std::stoul(*value);
            return frames <= 100000UL ? static_cast<std::uint32_t>(frames) : 0u;
        }
        catch (const std::exception&) {
            return 0;
        }
    }

    /// @brief GPU ベースの検証を入れるか（環境変数 FW12_GPU_BASED_VALIDATION が 1 か）。
    bool IsGpuBasedValidationRequested() {
        const std::optional<std::wstring> value = TryGetEnvironmentVariable(kGpuBasedValidationVariable);
        return value.has_value() && *value == L"1";
    }

    /// @brief 起動の引数（実行ファイルの名前を除く）。GetCommandLineW を CommandLineToArgvW で分ける（分けられなければ空）。
    std::vector<std::wstring> GetCommandLineArguments() {
        std::vector<std::wstring> arguments;
        int count = 0;
        LPWSTR* const argv = ::CommandLineToArgvW(::GetCommandLineW(), &count);
        if (argv == nullptr) {
            return arguments;
        }
        for (int index = 1; index < count; ++index) {
            arguments.emplace_back(argv[index]);
        }
        ::LocalFree(argv);
        return arguments;
    }
#endif

    /// @brief 設定とセーブの置き場所（FW12-SAV-002）。環境変数 FW12_USER_DATA_DIR があればそのフォルダ、無ければ %LOCALAPPDATA% の下の
    ///        ゲームの名前（GameVersion::kGameName。8i）のフォルダ（配った物を書けない所に置いても動き、利用者ごとに分かれる）。
    ///        %LOCALAPPDATA% を引けなければ、実行ファイルの隣の UserData。
    std::filesystem::path MakeUserDataDirectory(const std::filesystem::path& executableDirectory) {
        if (const std::optional<std::wstring> overridden = TryGetEnvironmentVariable(kUserDataDirectoryVariable)) {
            return std::filesystem::path(*overridden);
        }
        if (const std::optional<std::filesystem::path> localAppData = Engine::TryGetLocalAppDataFolder()) {
            return *localAppData / GameVersion::kGameName;
        }
        return executableDirectory / "UserData";
    }

    /// @brief Game のモジュールを用意する（エンジン化の E4 ②。Engine/Core/GameModule.h）。エディターの構成は、実行ファイルの隣の Game.dll を写して読み
    ///        （スクリプトを読み直せる）、Release は静的にリンクした入口を使う。
    /// @return 用意できなければ std::nullopt（Error のログを出す）
    std::optional<Engine::GameModule> FindGameEntry([[maybe_unused]] const std::filesystem::path& executableDirectory) {
#if ENGINE_SPLIT_MODULES
        return Engine::GameModule::CreateFromLibrary(executableDirectory / L"Game.dll");
#else
        return Engine::GameModule::CreateLinked(&FW12_CreateGame, &FW12_DestroyGame);
#endif
    }
} // namespace

int WINAPI wWinMain(_In_ HINSTANCE instance, [[maybe_unused]] _In_opt_ HINSTANCE previousInstance, [[maybe_unused]] _In_ PWSTR commandLine, _In_ int cmdShow) {
    Engine::ApplicationSettings settings;
    settings.m_instance = instance;
    settings.m_cmdShow = cmdShow;
    // 窓の題名とゲームの名前と版は Game/GameVersion.h に 1 か所で書く（配る台本 Tools/Package/Package-Release.ps1 も読む。8i）
    settings.m_window.m_title = GameVersion::kGameTitle;
    // ログのファイルの頭の行（9e4b）に出す名前と版
    settings.m_gameName = GameVersion::kGameName;
    settings.m_gameVersion = GameVersion::kGameVersion;
    const std::filesystem::path executableDirectory = GetExecutableDirectory();
    settings.m_engineAssetRoot = executableDirectory / "EngineAssets";
    settings.m_projectAssetRoot = executableDirectory / "Assets";
    // スクリーンショット（F9）の書く先。実行ファイルの隣に書く（Build/ の中なので、git には入らない）
    settings.m_screenshotDirectory = executableDirectory / "Screenshots";
    // 設定（settings.json）とセーブの書く先。%LOCALAPPDATA%\<GameVersion::kGameName>\（このリポジトリでは DirectX12_Framework。
    // 環境変数 FW12_USER_DATA_DIR で替えられる。README の「セーブとロード」）
    settings.m_userDataDirectory = MakeUserDataDirectory(executableDirectory);
    // Scene の切り替えの前後の VRAM の 1 行（環境変数 FW12_VRAM_LOG が 1 のときだけ。ログのファイルに書く。Backlog 13）
    {
        const std::optional<std::wstring> value = TryGetEnvironmentVariable(kGpuMemoryLogVariable);
        settings.m_shouldLogGpuMemory = value.has_value() && *value == L"1";
    }
    // フレームの流れの測りの 1 行（環境変数 FW12_LATENCY_LOG が 1 のときだけ。ログのファイルに 1 秒ごとに書く。Backlog 14）
    {
        const std::optional<std::wstring> value = TryGetEnvironmentVariable(kFrameLatencyLogVariable);
        settings.m_shouldLogFrameLatency = value.has_value() && *value == L"1";
    }
    // 性能と描画の回帰テスト（Backlog の 11。README の「性能と描画の回帰テスト」）。窓は前に出さず、大きさを変えない（組の大きさのまま測る）
    if (const std::optional<std::wstring> casePath = TryGetEnvironmentVariable(kRegressionCaseVariable)) {
        settings.m_regressionCasePath = *casePath;
    }
    if (const std::optional<std::wstring> outputDirectory = TryGetEnvironmentVariable(kRegressionOutputVariable)) {
        settings.m_regressionOutputDirectory = *outputDirectory;
    }
    // PSO のディスクのキャッシュ（12。README の「PSO のディスクのキャッシュ」）。環境変数 FW12_PIPELINE_CACHE が 0 のときだけ切る
    if (const std::optional<std::wstring> pipelineCache = TryGetEnvironmentVariable(kPipelineCacheVariable)) {
        settings.m_isPipelineCacheEnabled = *pipelineCache != L"0";
    }
    // 画像の変換の置き場（Backlog の 18。README の「画像の変換の置き場」）。環境変数 FW12_ASSET_CACHE が 0 のときだけ切る
    if (const std::optional<std::wstring> assetCache = TryGetEnvironmentVariable(kAssetCacheVariable)) {
        settings.m_isAssetCacheEnabled = *assetCache != L"0";
    }
    const bool isRegressionRun = !settings.m_regressionCasePath.empty() || !settings.m_regressionOutputDirectory.empty();
    if (isRegressionRun) {
        settings.m_cmdShow = SW_SHOWNOACTIVATE;
        settings.m_window.m_isResizable = false;
    }
    // 全画面で始めるかの既定（9z。settings.json が無いときと、その項目が無いときだけ使う）は、ゲームが GameVersion.h で決める。確かめの道具の起動
    // （FW12_USER_DATA_DIR。窓の項目の無い settings.json を置くことがある）と回帰テストでは使わず、いつも窓を既定にする
    settings.m_window.m_isFullscreen =
        GameVersion::kIsFullscreenByDefault && !isRegressionRun && !TryGetEnvironmentVariable(kUserDataDirectoryVariable).has_value();
#if ENGINE_DEBUG_TOOLS
    // ImGui の窓の配置は、実行ファイルの隣に保存する（Build/ の中なので、git には入らない）
    settings.m_imGuiIniPath = executableDirectory / "imgui.ini";
    // デバッグ表示の言語の既定（settings.json が無いとき（初回）だけ使う。2 回目からは settings.json の debug.language の値で、実行中に「デバッグ」窓の
    // 一番下の「言語 / Language」で切り替えて終えると残る。8b）
    settings.m_debugLanguage = Engine::DebugLanguage::Japanese;
    // D3D12 の GPU ベースの検証（デバッグレイヤーの上に、GPU 側でバリアと資源の状態とディスクリプタの誤りを見つける）は、ふだんは切る（重い。RTX では、
    // パイプラインを初めて使うときに検証入りのシェーダーを作ってドライバーがコンパイルするので、最初のフレームが約 15 秒止まる）。環境変数
    // FW12_GPU_BASED_VALIDATION が 1 のときだけ入れる（README の「D3D12 のデバッグレイヤー」）。デバッグレイヤーは Debug でいつも入れ、
    // Development（最適化ありでエディターを使う構成）では、環境変数 FW12_D3D12_DEBUG_LAYER が 1 のときだけ入れる（速さのため。エンジン化の E0 ③）
    settings.m_isGpuBasedValidationEnabled = IsGpuBasedValidationRequested();
    settings.m_isD3D12DebugLayerEnabled = IsD3D12DebugLayerRequested();
    // 起動のときに開く Scene（起動の引数 --scene=<名前>。名前から Scene を引くのは Game。README の「テストの Scene と起動の Scene」）。引数の形の誤りは、
    // ログのファイルを開いた後（Application::Initialize の後）に Error で出す
    std::string commandLineError;
    if (const std::optional<std::wstring> sceneName = Engine::TryFindCommandLineOption(GetCommandLineArguments(), L"scene", &commandLineError)) {
        settings.m_startupSceneName = Engine::WideToUtf8(*sceneName);
    }
    // 起動のときの Scene の見せ方（起動の引数 --scene-variant=<名前>。描画の基準の RenderBaselineTestScene の視点など。名前を引くのは Game の Scene。
    // 回帰テストでは、組のファイルの variant が先に効く）。誤りは --scene の誤りの後ろにつなぐ
    std::string variantError;
    if (const std::optional<std::wstring> variantName = Engine::TryFindCommandLineOption(GetCommandLineArguments(), L"scene-variant", &variantError)) {
        settings.m_startupSceneVariant = Engine::WideToUtf8(*variantName);
    }
    if (!variantError.empty()) {
        commandLineError += commandLineError.empty() ? variantError : " " + variantError;
    }
    // 起動のときの再生と停止（8c-2b）。停止の間は、Scene と Component を進めず、音を止める（「デバッグ」の画面の一番上の帯の再生で動かす）
    settings.m_shouldStartPlaying = IsPlayOnStartRequested() || isRegressionRun; // 回帰テストはいつも再生で始める（場面が動く形で測る）
    settings.m_scriptReloadTestFrames = ReadScriptReloadFrames();
    // 保存したら裏で Game をビルドするか（E4 ③）。環境変数で切ったとき、回帰テスト、読み直しの確かめ（FW12_SCRIPT_RELOAD_FRAMES）の間は切る（確かめの中で鍵の外のビルドを走らせない）
    settings.m_isScriptAutoBuildAllowed = IsScriptAutoBuildAllowed() && !isRegressionRun && settings.m_scriptReloadTestFrames == 0;
    // シェーダーの読み直し（F5）で読む、リポジトリの元の .hlsl のフォルダ。実行ファイルは Build/<Platform>/<Configuration>/ にある（Directory.Build.props の OutDir）ので、
    // 3 段上がリポジトリ。exe を別の所に写すと見つからない（頼んだときに Error）
    settings.m_engineShaderSourceDirectory = (executableDirectory / ".." / ".." / ".." / "EngineAssets" / "Shaders").lexically_normal();
    // 資産の窓のテクスチャの読み直しも、リポジトリの元の Assets を読む（実行ファイルの隣の Assets は、ビルドのときに写した物）
    settings.m_projectAssetSourceDirectory = (executableDirectory / ".." / ".." / ".." / "Assets").lexically_normal();
    // プロジェクトの窓（8c-3）の木も、リポジトリの元の Assets と EngineAssets を出す（実行ファイルの隣は、ビルドが写した物）
    settings.m_engineAssetSourceDirectory = (executableDirectory / ".." / ".." / ".." / "EngineAssets").lexically_normal();
    // プロジェクトの窓の木の Source（コードをダブルクリックでエディターで開く。9 の段のレーン J）
    settings.m_projectCodeSourceDirectory = (executableDirectory / ".." / ".." / ".." / "Source").lexically_normal();
    // プロジェクトの窓の「作る > C++ の Component」（作った物の名前の C4）: 雛形は Source/Game/Components に書き、Game.vcxproj に足す。分類は "Game"
    settings.m_componentCodeDirectory = (executableDirectory / ".." / ".." / ".." / "Source" / "Game" / "Components").lexically_normal();
    // 木の Source/Game の下のフォルダを右クリックしたときは、そのフォルダに書く（E4 ⑤）
    settings.m_componentCodeRoot = (executableDirectory / ".." / ".." / ".." / "Source" / "Game").lexically_normal();
    settings.m_componentProjectFile = (executableDirectory / ".." / ".." / ".." / "Game.vcxproj").lexically_normal();
    settings.m_componentCategory = "Game";
#endif

    Engine::Application application;
    if (!application.Initialize(settings)) {
        return 1;
    }
#if ENGINE_DEBUG_TOOLS
    if (!commandLineError.empty()) {
        ENGINE_LOG_ERROR(std::format("failed: the command line: {}", commandLineError));
    }
#endif
    // Game は Game のモジュール（エディターの構成では Game.dll）が作り、同じモジュールが消す（エンジン化の E4）
    std::optional<Engine::GameModule> gameModule = FindGameEntry(executableDirectory);
    if (!gameModule.has_value()) {
        application.Finalize();
        return 1;
    }
    const int exitCode = application.Run(*gameModule);
    application.Finalize();
    return exitCode;
}
