// 素材の道具 MeshReduce の入口（コマンドラインの引数と一括の表を読み、1 つずつ軽くして、報告を出す）。使い方は Tools/MeshReduce/README.md。

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <exception>
#include <system_error>
#include <vector>

#include <Windows.h>

#include "Engine/Platform/ComApartment.h"
#include "Engine/Utility/FileWrite.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/StringConvert.h"
#include "GlbDocument.h"
#include "GlbFlatten.h"
#include "MeshReduceJobs.h"
#include "MeshReducePipeline.h"
#include "MeshReduceSettings.h"
#include "ReduceReport.h"
#include "TextureShrinker.h"

namespace {
    /// @brief 終了コード: 全部できた。
    constexpr int kExitSuccess = 0;
    /// @brief 終了コード: 読めない・書けないなど、どれかのモデルでできなかった。
    constexpr int kExitFailure = 1;
    /// @brief 終了コード: 引数の誤り。
    constexpr int kExitUsage = 2;

    /// @brief 標準出力に UTF-8 の文を出す（コンソールは SetConsoleOutputCP(CP_UTF8) で UTF-8 にしてある。ファイルへの書き換えでもバイトのまま）。
    void PrintOut(std::string_view text) {
        std::fwrite(text.data(), 1, text.size(), stdout);
        std::fflush(stdout);
    }

    /// @brief 標準エラーに UTF-8 の文を出す。
    void PrintError(std::string_view text) {
        std::fwrite(text.data(), 1, text.size(), stderr);
        std::fflush(stderr);
    }

    /// @brief --info と一緒に書ける設定（焼き込みの報告に使う、向き・長さ・見本の大きさ・捨てる材質）。ほかは使わないので、黙って捨てずに誤りにする。
    constexpr std::array<std::string_view, 5> kInfoOptions{ "--up", "--forward", "--length", "--reference-size", "--drop-material" };

    /// @brief --jobs と一緒に書ける設定（ほかの設定は表の defaults か各モデルに書く。黙って捨てずに誤りにする）。
    constexpr std::array<std::string_view, 1> kJobsOptions{ "--report" };

    /// @brief 使い方（--help と、引数の誤りのとき）。
    constexpr std::string_view kUsage =
        "MeshReduce: 重いモデルの GLB を、ゲームで使える重さに軽くする（DirectX12_Framework の素材の道具）\n"
        "\n"
        "使い方:\n"
        "  MeshReduce.exe <入力.glb> <出力.glb> [設定...]  1 つのモデルを軽くする\n"
        "  MeshReduce.exe --info <入力.glb> [向きと大きさの設定...]  中身を調べて報告する（書き出さない。一緒に書けるのは --up --forward --length\n"
        "                                                  --reference-size --drop-material だけ）\n"
        "  MeshReduce.exe --jobs <表.json> [--report <報告.json>]  表のモデルをまとめて軽くする（ほかの設定は表に書く）\n"
        "  MeshReduce.exe --help                           この説明\n"
        "\n"
        "設定:\n"
        "  --triangles <数>      全体の三角形の目標の数\n"
        "  --ratio <割合>        目標を、減らす前（捨てた部分と溶接で点か線になった三角形を除いた後）の三角形の数の割合で\n"
        "                        （0 より大きく 1 以下。--triangles と一緒には使えない）\n"
        "  --max-error <値>      縮めの誤差の上限（位置のずれと、--uv-error-weight を掛けた UV のずれを合わせた物。境界の箱の対角線に\n"
        "                        対する割合。これを超える縮めはしない。既定は上限なし）\n"
        "  --uv-error-weight <値> UV のずれの重み（0〜1000000。既定 1。大きいほど UV の島の形と縁を守り、減り方は少ない）\n"
        "  --texture <画素>      画像の長い辺の上限（0〜16384。既定 2048。0 で縮めない）\n"
        "  --jpeg-quality <値>   色の画像を JPEG で書くときの質（1〜100。既定 90）\n"
        "  --length <m>          いちばん長い向きの長さを、この長さ（m）に合わせる\n"
        "  --reference-size <m>  捨てた部分（--drop-material の見本の立方体）の長い辺を、この長さ（m）に合わせる（--length と一緒には使えない）\n"
        "  --up <軸>             入力の上の向き（+X -X +Y -Y +Z -Z。既定 +Y）。+Y に向け直す\n"
        "  --forward <軸>        入力の前の向き（既定 +Z）。+Z（glTF の前）に向け直す\n"
        "  --roughness <値>      光を当てない印を外して PBR にする材質の粗さ（0〜1。既定 0.5。元から PBR の材質と --keep-unlit では使わない）\n"
        "  --keep-unlit          光を当てない印（KHR_materials_unlit）を残す（既定は外して PBR にする）\n"
        "  --no-merge-pages      テクスチャだけが違う材質の部分を 1 つにまとめない（既定はまとめて、枚を 1 枚の絵に並べる）\n"
        "  --dilate <画素>       テクスチャの島の色を、隙間へこの画素の数だけにじませる（0〜64。既定 8。0 で にじませない）\n"
        "  --uv-extrapolation <画素> 簡略化が足す頂点の UV を、島の外へ出してよい幅（0〜64。既定 0。島の外を読まない）\n"
        "  --no-uv-clamp         出してよい幅を超える UV を島の側へ寄せず、その縮めをやめる（既定は寄せる。寄せないと写真のモデルは目標まで減りにくい）\n"
        "  --drop-material <名前> この名前の材質の部分を捨てる（何度でも。写真の色と大きさの見本の立方体など）\n"
        "  --name <名前>         出力の node と mesh の名前の元（既定は出力のファイル名）。終わりの _LOD<数> は外してから <名前>_LOD0 にする\n"
        "  --report <報告.json>  報告を JSON でも書く\n"
        "  --preview <絵.png>    元と軽くした形を同じ向きから描いた見比べの絵を書く（左が元、右が軽くした形。上の段が正面、下の段が斜め上）\n"
        "\n"
        "--max-error、--uv-error-weight、--uv-extrapolation、--no-uv-clamp は、--triangles か --ratio で減らすときだけ効く。\n";

    /// @brief コマンドラインで頼まれたこと。
    enum class CommandKind : std::uint8_t {
        Help,   ///< 説明を出す
        Info,   ///< 中身を調べて報告する
        Reduce, ///< 1 つのモデルを軽くする
        Jobs,   ///< 表のモデルをまとめて軽くする
    };

    /// @brief 読んだコマンドライン。
    struct CommandLine final {
        CommandKind m_kind = CommandKind::Help;
        MeshReduce::ReduceSettings m_settings; ///< Info と Reduce の設定
        std::filesystem::path m_jobsPath;      ///< Jobs の表
    };

    /// @brief 数の引数（整数）を読む。
    [[nodiscard]] std::optional<long long> TryParseInteger(std::string_view text) {
        long long value = 0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{} || end != text.data() + text.size()) {
            return std::nullopt;
        }
        return value;
    }

    /// @brief 数の引数（小数。有限の値だけ）を読む。
    [[nodiscard]] std::optional<double> TryParseNumber(std::string_view text) {
        double value = 0.0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{} || end != text.data() + text.size() || !std::isfinite(value)) {
            return std::nullopt;
        }
        return value;
    }

    /// @brief 引数の誤りの文を作る（使い方の頭に出す）。
    [[nodiscard]] std::string MakeUsageError(std::string_view message) {
        return std::format("引数の誤り: {}\n\n", message);
    }

    /// @brief コマンドラインを読む。
    /// @param args     プログラムの名前を除いた引数（UTF-16）
    /// @param outError 誤りのときの文（使い方の頭に出す）
    /// @return 読めなければ std::nullopt
    [[nodiscard]] std::optional<CommandLine> TryParseCommandLine(std::span<const std::wstring_view> args, std::string& outError) {
        CommandLine commandLine;
        if (args.empty()) {
            return commandLine; // 説明を出す
        }
        std::vector<std::filesystem::path> positionals;
        std::vector<std::string> givenOptions; // --info と --jobs のほかに書いた設定（--info と --jobs が使わない物を誤りにするため）
        std::size_t commandCount = 0;          // --info と --jobs の数
        bool hasRatio = false;
        bool hasTriangles = false;
        for (std::size_t i = 0; i < args.size(); ++i) {
            const std::string arg = Engine::WideToUtf8(args[i]);
            if (!arg.starts_with("--")) {
                positionals.emplace_back(args[i]);
                continue;
            }
            if (arg == "--help") {
                commandLine.m_kind = CommandKind::Help;
                return commandLine;
            }
            if (arg == "--info" || arg == "--jobs") {
                ++commandCount;
            } else {
                givenOptions.push_back(arg);
            }
            if (arg == "--keep-unlit") {
                commandLine.m_settings.m_isUnlitKept = true;
                continue;
            }
            if (arg == "--no-uv-clamp") {
                commandLine.m_settings.m_isUvClampedToIsland = false;
                continue;
            }
            if (arg == "--no-merge-pages") {
                commandLine.m_settings.m_isPageMergeEnabled = false;
                continue;
            }
            // ここから下は値を 1 つ取る
            if (i + 1 >= args.size()) {
                outError = MakeUsageError(std::format("{} の後に値が無い", arg));
                return std::nullopt;
            }
            const std::wstring_view wideValue = args[++i];
            const std::string value = Engine::WideToUtf8(wideValue);
            MeshReduce::ReduceSettings& settings = commandLine.m_settings;
            if (arg == "--info") {
                commandLine.m_kind = CommandKind::Info;
                settings.m_inputPath = std::filesystem::path(wideValue);
            } else if (arg == "--jobs") {
                commandLine.m_kind = CommandKind::Jobs;
                commandLine.m_jobsPath = std::filesystem::path(wideValue);
            } else if (arg == "--triangles") {
                const std::optional<long long> count = TryParseInteger(value);
                if (!count.has_value() || *count < 1 || *count > 0xFFFFFFFFLL) {
                    outError = MakeUsageError(std::format("--triangles は 1 以上の整数にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_targetTriangleCount = static_cast<std::uint32_t>(*count);
                hasTriangles = true;
            } else if (arg == "--ratio") {
                const std::optional<double> ratio = TryParseNumber(value);
                if (!ratio.has_value() || *ratio <= 0.0 || *ratio > 1.0) {
                    outError = MakeUsageError(std::format("--ratio は 0 より大きく 1 以下にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_targetRatio = static_cast<float>(*ratio);
                hasRatio = true;
            } else if (arg == "--max-error") {
                const std::optional<double> maxError = TryParseNumber(value);
                if (!maxError.has_value() || *maxError < 0.0) {
                    outError = MakeUsageError(std::format("--max-error は 0 以上にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_maxError = static_cast<float>(*maxError);
            } else if (arg == "--uv-error-weight") {
                const std::optional<double> weight = TryParseNumber(value);
                if (!weight.has_value() || *weight < 0.0) {
                    outError = MakeUsageError(std::format("--uv-error-weight は 0 以上にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_uvErrorWeight = static_cast<float>(*weight);
            } else if (arg == "--dilate") {
                const std::optional<long long> dilate = TryParseInteger(value);
                if (!dilate.has_value() || *dilate < 0 || *dilate > 64) {
                    outError = MakeUsageError(std::format("--dilate は 0〜64 の整数にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_dilatePixels = static_cast<std::uint32_t>(*dilate);
            } else if (arg == "--uv-extrapolation") {
                const std::optional<long long> pixels = TryParseInteger(value);
                if (!pixels.has_value() || *pixels < 0 || *pixels > 64) {
                    outError = MakeUsageError(std::format("--uv-extrapolation は 0〜64 の整数にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_uvExtrapolationPixels = static_cast<std::uint32_t>(*pixels);
            } else if (arg == "--texture") {
                const std::optional<long long> size = TryParseInteger(value);
                if (!size.has_value() || *size < 0 || *size > 16384) {
                    outError = MakeUsageError(std::format("--texture は 0〜16384 の整数にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_maxTextureSize = static_cast<std::uint32_t>(*size);
            } else if (arg == "--jpeg-quality") {
                const std::optional<long long> quality = TryParseInteger(value);
                if (!quality.has_value() || *quality < 1 || *quality > 100) {
                    outError = MakeUsageError(std::format("--jpeg-quality は 1〜100 の整数にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_jpegQuality = static_cast<int>(*quality);
            } else if (arg == "--length") {
                const std::optional<double> length = TryParseNumber(value);
                if (!length.has_value() || *length <= 0.0) {
                    outError = MakeUsageError(std::format("--length は 0 より大きい長さ（m）にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_length = *length;
            } else if (arg == "--reference-size") {
                const std::optional<double> size = TryParseNumber(value);
                if (!size.has_value() || *size <= 0.0) {
                    outError = MakeUsageError(std::format("--reference-size は 0 より大きい長さ（m）にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_referenceSize = *size;
            } else if (arg == "--up" || arg == "--forward") {
                const std::optional<MeshReduce::AxisDirection> direction = MeshReduce::TryParseAxisDirection(value);
                if (!direction.has_value()) {
                    outError = MakeUsageError(std::format("{} は +X -X +Y -Y +Z -Z のどれかにする（{}）", arg, value));
                    return std::nullopt;
                }
                (arg == "--up" ? settings.m_up : settings.m_forward) = *direction;
            } else if (arg == "--roughness") {
                const std::optional<double> roughness = TryParseNumber(value);
                if (!roughness.has_value() || *roughness < 0.0 || *roughness > 1.0) {
                    outError = MakeUsageError(std::format("--roughness は 0〜1 にする（{}）", value));
                    return std::nullopt;
                }
                settings.m_roughness = static_cast<float>(*roughness);
            } else if (arg == "--name") {
                if (value.empty()) {
                    outError = MakeUsageError("--name に空の名前は渡せない");
                    return std::nullopt;
                }
                settings.m_name = value;
            } else if (arg == "--drop-material") {
                settings.m_droppedMaterialNames.push_back(value);
            } else if (arg == "--report") {
                settings.m_reportPath = std::filesystem::path(wideValue);
            } else if (arg == "--preview") {
                settings.m_previewPath = std::filesystem::path(wideValue);
            } else {
                outError = MakeUsageError(std::format("知らない設定 {}", arg));
                return std::nullopt;
            }
        }

        if (commandCount > 1) {
            outError = MakeUsageError("--info と --jobs は、どちらか 1 つを 1 回だけ書く");
            return std::nullopt;
        }
        // --info と --jobs は、使わない設定を黙って捨てずに誤りにする（書き間違いや、効くと思った設定が効かないことを防ぐ）
        if (commandLine.m_kind == CommandKind::Info || commandLine.m_kind == CommandKind::Jobs) {
            const bool isJobs = commandLine.m_kind == CommandKind::Jobs;
            const std::span<const std::string_view> allowed = isJobs ? std::span<const std::string_view>(kJobsOptions) : std::span<const std::string_view>(kInfoOptions);
            std::string rejected;
            for (const std::string& option : givenOptions) {
                if (std::find(allowed.begin(), allowed.end(), option) == allowed.end()) {
                    rejected += (rejected.empty() ? "" : " ") + option;
                }
            }
            if (!rejected.empty()) {
                outError = MakeUsageError(isJobs ? std::format("--jobs と一緒に書けるのは --report だけ（ほかの設定は表の defaults か各モデルに書く）: {}", rejected)
                                                 : std::format("--info と一緒に書けるのは --up --forward --length --reference-size --drop-material だけ: {}", rejected));
                return std::nullopt;
            }
        }
        if (hasTriangles && hasRatio) {
            outError = MakeUsageError("--triangles と --ratio は一緒に使えない");
            return std::nullopt;
        }
        // 組み合わせの決まり（一括の表と同じ）
        std::string validationError;
        if (!MeshReduce::TryValidateSettings(commandLine.m_settings, validationError)) {
            outError = MakeUsageError(validationError);
            return std::nullopt;
        }
        switch (commandLine.m_kind) {
        case CommandKind::Info:
        case CommandKind::Jobs:
            if (!positionals.empty()) {
                outError = MakeUsageError("--info と --jobs には、ほかのファイルを並べない");
                return std::nullopt;
            }
            break;
        case CommandKind::Help:
        case CommandKind::Reduce:
            if (positionals.size() != 2) {
                outError = MakeUsageError(std::format("入力と出力の GLB を 1 つずつ渡す（{} 個あった）", positionals.size()));
                return std::nullopt;
            }
            commandLine.m_kind = CommandKind::Reduce;
            commandLine.m_settings.m_inputPath = positionals[0];
            commandLine.m_settings.m_outputPath = positionals[1];
            break;
        }
        return commandLine;
    }

    /// @brief 1 つのモデルを軽くする。標準ライブラリの例外（大きなモデルのメモリ不足など）も、できなかった扱いにする（一括の残りを続け、まとめと報告を書くため）。
    /// @return できなければ std::nullopt（例外のときは、標準エラーにその旨を出す）
    [[nodiscard]] std::optional<MeshReduce::ReduceResult> TryReduceModelCatching(const MeshReduce::ReduceSettings& settings, const MeshReduce::TextureShrinker& shrinker) {
        try {
            return MeshReduce::TryReduceModel(settings, shrinker);
        } catch (const std::exception& exception) {
            PrintError(std::format("例外で止まった（{}）: {}\n", exception.what(), Engine::PathToUtf8(settings.m_inputPath)));
        } catch (...) {
            PrintError(std::format("知らない例外で止まった: {}\n", Engine::PathToUtf8(settings.m_inputPath)));
        }
        return std::nullopt;
    }

    /// @brief 報告の JSON を書く（一時ファイルに書いてから名前を替える）。
    /// @return 書けたら true（書けなければ標準エラーに理由を出す）
    [[nodiscard]] bool TryWriteReport(const std::filesystem::path& path, const Engine::JsonValue& json) {
        Engine::FileWriteError error;
        if (!Engine::TryWriteFileAtomically(path, Engine::WriteJson(json), {}, &error)) {
            PrintError(std::format("報告を書けない: {}（{}）\n", Engine::PathToUtf8(path), Engine::DescribeFileWriteError(error)));
            return false;
        }
        return true;
    }

} // namespace

int wmain(int argc, wchar_t* argv[]) {
    // 説明と報告の日本語を、コンソールで読めるように UTF-8 で出す
    ::SetConsoleOutputCP(CP_UTF8);

    std::vector<std::wstring_view> args;
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    std::string error;
    const std::optional<CommandLine> commandLine = TryParseCommandLine(args, error);
    if (!commandLine.has_value()) {
        PrintError(error);
        PrintError(kUsage);
        return kExitUsage;
    }
    if (commandLine->m_kind == CommandKind::Help) {
        PrintOut(kUsage);
        return kExitSuccess;
    }

    // COM（WIC の画像の読み書きに要る。窓を持たないので MTA。壊すときに戻す）
    Engine::ComApartment com;
    if (!com.Initialize(Engine::ComApartmentKind::MultiThreaded)) {
        PrintError("COM を初期化できない（理由は上のログ）\n");
        return kExitFailure;
    }

    if (commandLine->m_kind == CommandKind::Info) {
        const std::filesystem::path& inputPath = commandLine->m_settings.m_inputPath;
        const std::optional<MeshReduce::GlbModel> model = MeshReduce::TryReadGlb(inputPath);
        if (!model.has_value()) {
            PrintError(std::format("読めなかった: {}\n", Engine::PathToUtf8(inputPath)));
            return kExitFailure;
        }
        PrintOut(MeshReduce::FormatModelInfo(Engine::PathToUtf8(inputPath), *model));
        // 焼き込みと溶接の結果も見せる（向き、長さ、捨てる材質の設定を使う。動く物のモデルは焼き込めないので、その旨だけ）
        MeshReduce::FlattenStats stats;
        const std::optional<MeshReduce::FlatMesh> mesh = MeshReduce::TryFlattenModel(*model, commandLine->m_settings, stats);
        if (mesh.has_value()) {
            PrintOut(MeshReduce::FormatFlattenInfo(stats, *mesh, commandLine->m_settings));
        } else {
            PrintOut("  焼き込みと溶接: できない（理由は標準エラーのログ）\n");
        }
        return kExitSuccess;
    }

    if (commandLine->m_kind == CommandKind::Jobs) {
        std::string jobsError;
        const std::optional<std::vector<MeshReduce::ReduceSettings>> jobs = MeshReduce::TryReadJobs(commandLine->m_jobsPath, jobsError);
        if (!jobs.has_value()) {
            PrintError(std::format("一括の表が読めない: {}\n", jobsError));
            return kExitFailure;
        }
        MeshReduce::TextureShrinker shrinker;
        if (!shrinker.Initialize()) {
            PrintError("画像の読み書き（WIC）を始められない\n");
            return kExitFailure;
        }
        Engine::JsonValue results = Engine::JsonValue::MakeArray();
        std::string summary = "まとめ:\n";
        std::size_t failureCount = 0;
        for (std::size_t i = 0; i < jobs->size(); ++i) {
            const MeshReduce::ReduceSettings& job = (*jobs)[i];
            const std::string inputText = Engine::PathToUtf8(job.m_inputPath);
            PrintOut(std::format("[{}/{}] ", i + 1, jobs->size()));
            const std::optional<MeshReduce::ReduceResult> result = TryReduceModelCatching(job, shrinker);
            if (!result.has_value()) {
                ++failureCount;
                PrintOut(std::format("{}\n  → できなかった（理由は標準エラーのログ）\n", inputText));
                Engine::JsonValue failed = Engine::JsonValue::MakeObject();
                failed.Set("input", inputText);
                failed.Set("output", Engine::PathToUtf8(job.m_outputPath));
                failed.Set("failed", true);
                results.Add(std::move(failed));
                summary += std::format("  {}: できなかった\n", inputText);
                continue;
            }
            PrintOut(MeshReduce::FormatReduceResult(*result));
            results.Add(MeshReduce::MakeReduceResultJson(*result));
            summary += std::format("  {}: 三角形 {} → {}、ファイル {} → {}、{:.1f} 秒\n", result->m_name, MeshReduce::FormatCount(result->m_input.m_triangleCount),
                                   MeshReduce::FormatCount(result->m_outputTriangleCount), MeshReduce::FormatMegabytes(result->m_inputBytes),
                                   MeshReduce::FormatMegabytes(result->m_outputBytes), result->m_secondsTotal);
        }
        shrinker.Finalize();
        summary += std::format("  {} 件のうち、できた {}、できなかった {}\n", jobs->size(), jobs->size() - failureCount, failureCount);
        PrintOut(summary);
        if (!commandLine->m_settings.m_reportPath.empty()) {
            Engine::JsonValue report = Engine::JsonValue::MakeObject();
            report.Set("format", "MeshReduceReport");
            report.Set("version", 1);
            report.Set("results", std::move(results));
            if (!TryWriteReport(commandLine->m_settings.m_reportPath, report)) {
                return kExitFailure;
            }
        }
        return failureCount == 0 ? kExitSuccess : kExitFailure;
    }

    // 1 つのモデルを軽くする
    MeshReduce::TextureShrinker shrinker;
    if (!shrinker.Initialize()) {
        PrintError("画像の読み書き（WIC）を始められない\n");
        return kExitFailure;
    }
    const MeshReduce::ReduceSettings& settings = commandLine->m_settings;
    const std::optional<MeshReduce::ReduceResult> result = TryReduceModelCatching(settings, shrinker);
    shrinker.Finalize();
    if (!result.has_value()) {
        PrintError(std::format("軽くできなかった: {}（理由は上のログ）\n", Engine::PathToUtf8(settings.m_inputPath)));
        return kExitFailure;
    }
    PrintOut(MeshReduce::FormatReduceResult(*result));
    if (!settings.m_reportPath.empty() && !TryWriteReport(settings.m_reportPath, MeshReduce::MakeReduceResultJson(*result))) {
        return kExitFailure;
    }
    return kExitSuccess;
}
