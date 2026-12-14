#include "MeshReduceJobs.h"

#include <cmath>
#include <format>

#include "Engine/Graphics/MeshSimplifier.h"
#include "Engine/Utility/FileRead.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/StringConvert.h"

namespace MeshReduce {
    namespace {
        /// @brief 整数の値を読む（数で、小数が無く、範囲の中なら値）。
        [[nodiscard]] std::optional<double> TryGetInteger(const Engine::JsonValue& value, double minimum, double maximum) {
            const double number = value.GetNumber(std::nan(""));
            if (!value.IsNumber() || number != std::floor(number) || number < minimum || number > maximum) {
                return std::nullopt;
            }
            return number;
        }

        /// @brief 数の値を読む（数で、有限で、範囲の中なら値）。
        [[nodiscard]] std::optional<double> TryGetRangedNumber(const Engine::JsonValue& value, double minimum, double maximum, bool isMinimumExclusive) {
            const double number = value.GetNumber(std::nan(""));
            if (!value.IsNumber() || !std::isfinite(number) || number > maximum || number < minimum || (isMinimumExclusive && number == minimum)) {
                return std::nullopt;
            }
            return number;
        }

        /// @brief 一括の表の 1 つのオブジェクト（defaults か jobs の 1 項目）の値を、設定に重ねる。
        /// @param isDefaults defaults か（defaults には、モデルごとに違う物（input、output、name）を書けない）
        /// @param where      誤りの文に出す場所（"defaults"、"jobs[2]"）
        [[nodiscard]] bool TryApplyObject(const Engine::JsonValue& object, const std::filesystem::path& baseFolder, bool isDefaults, std::string_view where,
                                          ReduceSettings& settings, std::string& outError) {
            const Engine::JsonObject* members = object.FindObject();
            if (members == nullptr) {
                outError = std::format("{} がオブジェクトでない", where);
                return false;
            }
            // 同じ項目の中で、一緒に使えない 2 つを両方書いたら誤り（defaults との間は、項目に書いた方が勝つ）
            if (object.Find("triangles") != nullptr && object.Find("ratio") != nullptr) {
                outError = std::format("{} に triangles と ratio を一緒に書けない", where);
                return false;
            }
            if (object.Find("length") != nullptr && object.Find("referenceSize") != nullptr) {
                outError = std::format("{} に length と referenceSize を一緒に書けない", where);
                return false;
            }
            for (const Engine::JsonMember& member : *members) {
                const std::string& key = member.m_key;
                const Engine::JsonValue& value = member.m_value;
                const std::string at = std::format("{}.{}", where, key);
                if (key == "input" || key == "output" || key == "name" || key == "preview") {
                    if (isDefaults) {
                        outError = std::format("{} は defaults に書けない（モデルごとに書く）", at);
                        return false;
                    }
                    if (!value.IsString() || value.GetString().empty()) {
                        outError = std::format("{} は空でない文字列にする", at);
                        return false;
                    }
                    if (key == "name") {
                        settings.m_name = std::string(value.GetString());
                        continue;
                    }
                    const std::optional<std::filesystem::path> path = Engine::TryUtf8ToPath(value.GetString());
                    if (!path.has_value()) {
                        outError = std::format("{} のパスが読めない", at);
                        return false;
                    }
                    const std::filesystem::path full = path->is_absolute() ? *path : baseFolder / *path;
                    (key == "input" ? settings.m_inputPath : key == "output" ? settings.m_outputPath : settings.m_previewPath) = full.lexically_normal();
                } else if (key == "triangles") {
                    const std::optional<double> count = TryGetInteger(value, 1.0, 4294967295.0);
                    if (!count.has_value()) {
                        outError = std::format("{} は 1 以上の整数にする", at);
                        return false;
                    }
                    settings.m_targetTriangleCount = static_cast<std::uint32_t>(*count);
                    settings.m_targetRatio.reset(); // defaults の割合より、この項目の数を使う
                } else if (key == "ratio") {
                    const std::optional<double> ratio = TryGetRangedNumber(value, 0.0, 1.0, true);
                    if (!ratio.has_value()) {
                        outError = std::format("{} は 0 より大きく 1 以下にする", at);
                        return false;
                    }
                    settings.m_targetRatio = static_cast<float>(*ratio);
                    settings.m_targetTriangleCount.reset(); // defaults の数より、この項目の割合を使う
                } else if (key == "maxError") {
                    const std::optional<double> maxError = TryGetRangedNumber(value, 0.0, 1e30, false);
                    if (!maxError.has_value()) {
                        outError = std::format("{} は 0 以上にする", at);
                        return false;
                    }
                    settings.m_maxError = static_cast<float>(*maxError);
                } else if (key == "uvErrorWeight") {
                    const std::optional<double> weight = TryGetRangedNumber(value, 0.0, static_cast<double>(Engine::kMaxMeshSimplifyUvErrorWeight), false);
                    if (!weight.has_value()) {
                        outError = std::format("{} は 0〜1000000 にする", at);
                        return false;
                    }
                    settings.m_uvErrorWeight = static_cast<float>(*weight);
                } else if (key == "texture") {
                    const std::optional<double> size = TryGetInteger(value, 0.0, 16384.0);
                    if (!size.has_value()) {
                        outError = std::format("{} は 0〜16384 の整数にする", at);
                        return false;
                    }
                    settings.m_maxTextureSize = static_cast<std::uint32_t>(*size);
                } else if (key == "dilate") {
                    const std::optional<double> dilate = TryGetInteger(value, 0.0, 64.0);
                    if (!dilate.has_value()) {
                        outError = std::format("{} は 0〜64 の整数にする", at);
                        return false;
                    }
                    settings.m_dilatePixels = static_cast<std::uint32_t>(*dilate);
                } else if (key == "uvExtrapolation") {
                    const std::optional<double> pixels = TryGetInteger(value, 0.0, 64.0);
                    if (!pixels.has_value()) {
                        outError = std::format("{} は 0〜64 の整数にする", at);
                        return false;
                    }
                    settings.m_uvExtrapolationPixels = static_cast<std::uint32_t>(*pixels);
                } else if (key == "jpegQuality") {
                    const std::optional<double> quality = TryGetInteger(value, 1.0, 100.0);
                    if (!quality.has_value()) {
                        outError = std::format("{} は 1〜100 の整数にする", at);
                        return false;
                    }
                    settings.m_jpegQuality = static_cast<int>(*quality);
                } else if (key == "length") {
                    const std::optional<double> length = TryGetRangedNumber(value, 0.0, 1e30, true);
                    if (!length.has_value()) {
                        outError = std::format("{} は 0 より大きい長さ（m）にする", at);
                        return false;
                    }
                    settings.m_length = *length;
                    settings.m_referenceSize.reset(); // defaults の見本の大きさより、この項目の長さを使う
                } else if (key == "referenceSize") {
                    const std::optional<double> size = TryGetRangedNumber(value, 0.0, 1e30, true);
                    if (!size.has_value()) {
                        outError = std::format("{} は 0 より大きい長さ（m）にする", at);
                        return false;
                    }
                    settings.m_referenceSize = *size;
                    settings.m_length.reset(); // defaults の長さより、この項目の見本の大きさを使う
                } else if (key == "up" || key == "forward") {
                    const std::optional<AxisDirection> direction = value.IsString() ? TryParseAxisDirection(value.GetString()) : std::nullopt;
                    if (!direction.has_value()) {
                        outError = std::format("{} は \"+X\" \"-X\" \"+Y\" \"-Y\" \"+Z\" \"-Z\" のどれかにする", at);
                        return false;
                    }
                    (key == "up" ? settings.m_up : settings.m_forward) = *direction;
                } else if (key == "roughness") {
                    const std::optional<double> roughness = TryGetRangedNumber(value, 0.0, 1.0, false);
                    if (!roughness.has_value()) {
                        outError = std::format("{} は 0〜1 にする", at);
                        return false;
                    }
                    settings.m_roughness = static_cast<float>(*roughness);
                } else if (key == "keepUnlit" || key == "mergePages" || key == "uvClamp") {
                    if (!value.IsBool()) {
                        outError = std::format("{} は true か false にする", at);
                        return false;
                    }
                    (key == "keepUnlit" ? settings.m_isUnlitKept : key == "mergePages" ? settings.m_isPageMergeEnabled : settings.m_isUvClampedToIsland) = value.GetBool();
                } else if (key == "dropMaterials") {
                    const Engine::JsonArray* names = value.FindArray();
                    if (names == nullptr) {
                        outError = std::format("{} は文字列の配列にする", at);
                        return false;
                    }
                    settings.m_droppedMaterialNames.clear(); // defaults の並びを、この項目の並びで置き換える
                    for (const Engine::JsonValue& name : *names) {
                        if (!name.IsString()) {
                            outError = std::format("{} は文字列の配列にする", at);
                            return false;
                        }
                        settings.m_droppedMaterialNames.emplace_back(name.GetString());
                    }
                } else {
                    outError = std::format("{} は知らない鍵（書き間違いでないか確かめる）", at);
                    return false;
                }
            }
            return true;
        }
    } // namespace

    bool TryValidateSettings(const ReduceSettings& settings, std::string& outError) {
        if (settings.m_targetTriangleCount.has_value() && settings.m_targetRatio.has_value()) {
            outError = "三角形の目標の数と割合は一緒に使えない";
            return false;
        }
        if (settings.m_targetTriangleCount.has_value() && *settings.m_targetTriangleCount < 1) {
            outError = "三角形の目標の数は 1 以上にする";
            return false;
        }
        if (settings.m_targetRatio.has_value() && !(*settings.m_targetRatio > 0.0f && *settings.m_targetRatio <= 1.0f)) {
            outError = "目標の割合は 0 より大きく 1 以下にする";
            return false;
        }
        if (!(settings.m_maxError >= 0.0f)) {
            outError = "誤差の上限は 0 以上にする";
            return false;
        }
        // 簡略化は上限より大きい重みを黙って上限にするので、コマンドラインも一括の表も同じ範囲で断る
        if (!(settings.m_uvErrorWeight >= 0.0f && settings.m_uvErrorWeight <= Engine::kMaxMeshSimplifyUvErrorWeight)) {
            outError = "UV のずれの重みは 0〜1000000 にする";
            return false;
        }
        if (settings.m_maxTextureSize > 16384) {
            outError = "画像の長い辺の上限は 0〜16384 にする";
            return false;
        }
        if (settings.m_dilatePixels > 64) {
            outError = "にじませる画素の数は 0〜64 にする";
            return false;
        }
        if (settings.m_uvExtrapolationPixels > 64) {
            outError = "UV を島の外へ出してよい幅は 0〜64 画素にする";
            return false;
        }
        if (settings.m_jpegQuality < 1 || settings.m_jpegQuality > 100) {
            outError = "JPEG の質は 1〜100 にする";
            return false;
        }
        if (settings.m_length.has_value() && !(std::isfinite(*settings.m_length) && *settings.m_length > 0.0)) {
            outError = "長さは 0 より大きくする";
            return false;
        }
        if (settings.m_referenceSize.has_value() && !(std::isfinite(*settings.m_referenceSize) && *settings.m_referenceSize > 0.0)) {
            outError = "見本の大きさは 0 より大きくする";
            return false;
        }
        if (settings.m_length.has_value() && settings.m_referenceSize.has_value()) {
            outError = "長さ合わせ（--length）と見本の大きさ合わせ（--reference-size）は一緒に使えない";
            return false;
        }
        if (settings.m_referenceSize.has_value() && settings.m_droppedMaterialNames.empty()) {
            outError = "見本の大きさ合わせ（--reference-size）には、見本の部分を捨てる --drop-material が要る";
            return false;
        }
        if (IsSameAxis(settings.m_up, settings.m_forward)) {
            outError = std::format("上（{}）と前（{}）に同じ軸は使えない", ToString(settings.m_up), ToString(settings.m_forward));
            return false;
        }
        if (!(settings.m_roughness >= 0.0f && settings.m_roughness <= 1.0f)) {
            outError = "粗さは 0〜1 にする";
            return false;
        }
        return true;
    }

    std::optional<std::vector<ReduceSettings>> TryParseJobs(std::string_view text, const std::filesystem::path& baseFolder, std::string& outError) {
        Engine::JsonParseError parseError;
        const std::optional<Engine::JsonValue> root = Engine::TryParseJson(text, &parseError);
        if (!root.has_value()) {
            outError = std::format("JSON が読めない（{}）", Engine::DescribeJsonParseError(parseError));
            return std::nullopt;
        }
        const Engine::JsonObject* members = root->FindObject();
        if (members == nullptr) {
            outError = "表がオブジェクトでない";
            return std::nullopt;
        }
        for (const Engine::JsonMember& member : *members) {
            if (member.m_key != "format" && member.m_key != "version" && member.m_key != "defaults" && member.m_key != "jobs") {
                outError = std::format("{} は知らない鍵（format、version、defaults、jobs だけ）", member.m_key);
                return std::nullopt;
            }
        }
        if (root->GetMemberString("format") != kJobsFormat || root->GetMemberInt("version", -1) != kJobsVersion) {
            outError = std::format("format が \"{}\"、version が {} でない", kJobsFormat, kJobsVersion);
            return std::nullopt;
        }
        ReduceSettings defaults;
        if (const Engine::JsonValue* json = root->Find("defaults"); json != nullptr) {
            if (!TryApplyObject(*json, baseFolder, true, "defaults", defaults, outError)) {
                return std::nullopt;
            }
        }
        const Engine::JsonValue* jobs = root->Find("jobs");
        if (jobs == nullptr || jobs->FindArray() == nullptr || jobs->GetSize() == 0) {
            outError = "jobs が無いか、空";
            return std::nullopt;
        }
        std::vector<ReduceSettings> result;
        for (std::size_t i = 0; i < jobs->GetSize(); ++i) {
            const std::string where = std::format("jobs[{}]", i);
            ReduceSettings settings = defaults;
            if (!TryApplyObject(*jobs->At(i), baseFolder, false, where, settings, outError)) {
                return std::nullopt;
            }
            if (settings.m_inputPath.empty() || settings.m_outputPath.empty()) {
                outError = std::format("{} に input と output が無い", where);
                return std::nullopt;
            }
            std::string error;
            if (!TryValidateSettings(settings, error)) {
                outError = std::format("{}: {}", where, error);
                return std::nullopt;
            }
            result.push_back(std::move(settings));
        }
        return result;
    }

    std::optional<std::vector<ReduceSettings>> TryReadJobs(const std::filesystem::path& path, std::string& outError) {
        const std::optional<std::string> text = Engine::TryReadFile(path);
        if (!text.has_value()) {
            outError = std::format("表を開けない: {}", Engine::PathToUtf8(path));
            return std::nullopt;
        }
        return TryParseJobs(*text, path.parent_path(), outError);
    }
} // namespace MeshReduce
