#pragma once

// 設定の型と、向きの列挙とその読み書きの関数を置く（CPP-HDR-005 から外す訳: 設定の段のヘッダにし、設定の型と、設定だけが使う列挙を一緒に置くため）。

#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace MeshReduce {
    /// @brief 入力のモデルの軸の向き（--up の上の向きと、--forward の前の向き）。
    enum class AxisDirection : std::uint8_t {
        PositiveX,
        NegativeX,
        PositiveY,
        NegativeY,
        PositiveZ,
        NegativeZ,
    };

    /// @brief 軸の向きの文字（"+X"、"-z" など。符号は必ず付け、大文字小文字は問わない）を読む。
    /// @return 読めなければ std::nullopt
    [[nodiscard]] inline std::optional<AxisDirection> TryParseAxisDirection(std::string_view text) {
        if (text.size() != 2 || (text[0] != '+' && text[0] != '-')) {
            return std::nullopt;
        }
        const bool isPositive = text[0] == '+';
        switch (text[1]) {
        case 'X':
        case 'x': return isPositive ? AxisDirection::PositiveX : AxisDirection::NegativeX;
        case 'Y':
        case 'y': return isPositive ? AxisDirection::PositiveY : AxisDirection::NegativeY;
        case 'Z':
        case 'z': return isPositive ? AxisDirection::PositiveZ : AxisDirection::NegativeZ;
        default: return std::nullopt;
        }
    }

    /// @brief 軸の向きを "+X" の形の文字にする（報告用）。
    [[nodiscard]] inline std::string_view ToString(AxisDirection direction) {
        switch (direction) {
        case AxisDirection::PositiveX: return "+X";
        case AxisDirection::NegativeX: return "-X";
        case AxisDirection::PositiveY: return "+Y";
        case AxisDirection::NegativeY: return "-Y";
        case AxisDirection::PositiveZ: return "+Z";
        case AxisDirection::NegativeZ: return "-Z";
        }
        return "?";
    }

    /// @brief 2 つの軸の向きが同じ軸（符号は問わない）か（上と前に同じ軸は使えない）。
    [[nodiscard]] inline bool IsSameAxis(AxisDirection a, AxisDirection b) {
        return static_cast<int>(a) / 2 == static_cast<int>(b) / 2;
    }

    /// @brief 1 つのモデルを軽くする設定（コマンドラインの 1 回か、一括の表の 1 行。使い方は README.md）。
    struct ReduceSettings final {
        std::filesystem::path m_inputPath;                                      ///< 入力の GLB
        std::filesystem::path m_outputPath;                                     ///< 出力の GLB（--info のときは空）
        std::optional<std::uint32_t> m_targetTriangleCount;                     ///< 全体の三角形の目標の数（--triangles）
        std::optional<float> m_targetRatio;                                     ///< 目標を、減らす前（捨てた部分と溶接で点か線になった三角形を除いた後）の三角形の数の割合で（--ratio。0 より大きく 1 以下）
        float m_maxError = std::numeric_limits<float>::infinity();              ///< 縮めの誤差の上限（--max-error。位置のずれと、重みを掛けた UV のずれを合わせた縮めの重さの平方根。境界の箱の対角線に対する割合。Engine の簡略化の m_maxError と同じ）
        float m_uvErrorWeight = 1.0f;                                           ///< UV のずれの重み（--uv-error-weight。0〜1000000。Engine の簡略化の m_uvErrorWeight。大きいほど UV の島を守り、減り方は少ない）
        std::uint32_t m_maxTextureSize = 2048;                                  ///< 画像の長い辺の上限（--texture。0 なら縮めない）
        int m_jpegQuality = 90;                                                 ///< 色の画像を JPEG で書くときの質（--jpeg-quality。1〜100）
        std::optional<double> m_length;                                         ///< いちばん長い向きを合わせる長さ（--length。m）
        std::optional<double> m_referenceSize;                                  ///< 捨てた部分（見本の立方体）の長い辺を合わせる長さ（--reference-size。m。--length と一緒には使えない）
        AxisDirection m_up = AxisDirection::PositiveY;                          ///< 入力の上の向き（--up。+Y に向け直す）
        AxisDirection m_forward = AxisDirection::PositiveZ;                     ///< 入力の前の向き（--forward。+Z に向け直す）
        float m_roughness = 0.5f;                                               ///< 光を当てない印を外して PBR にする材質の粗さ（--roughness。0〜1。元から PBR の材質と、--keep-unlit のときは使わない）
        bool m_isUnlitKept = false;                                             ///< 光を当てない印を残すか（--keep-unlit）
        bool m_isPageMergeEnabled = true;                                       ///< テクスチャだけが違う材質の部分を 1 つにし、枚を 1 枚の絵にまとめるか（--no-merge-pages で false）
        std::uint32_t m_dilatePixels = 8;                                       ///< テクスチャの島の色を隙間へにじませる画素の数（--dilate。0 なら にじませない）
        std::uint32_t m_uvExtrapolationPixels = 0;                              ///< 簡略化が足す頂点の UV を、島の外へ出してよい幅（画素。--uv-extrapolation。既定 0 は島の外を読まない）
        bool m_isUvClampedToIsland = true;                                      ///< 出してよい幅を超える UV を、縮めをやめる代わりに島の側へ寄せるか（既定は寄せる。--no-uv-clamp で寄せずに縮めをやめる）
        std::vector<std::string> m_droppedMaterialNames;                        ///< 捨てる部分の材質の名前（--drop-material。UTF-8。写真の色と大きさの見本の立方体など）
        std::string m_name;                                                     ///< 出力の node と mesh の名前の元（--name。UTF-8。空なら出力のファイル名。終わりの _LOD<数> は外してから kLodSuffix を付ける）
        std::filesystem::path m_reportPath;                                     ///< 報告の JSON を書くファイル（--report。空なら書かない）
        std::filesystem::path m_previewPath;                                    ///< 元と軽くした形の見比べの絵（PNG）を書くファイル（--preview。空なら描かない）
    };

    /// @brief 出力の node と mesh の名前に付ける、LOD の名前の約束の段 0（一番細かい段）の接尾辞。約束（同じ親の下の node の <名前>_LOD0、_LOD1 …）と、
    ///        それを段に分けて読む glTF の読み手は DOD-2a の ⑤（LodGroup は名前を読まない）。
    inline constexpr std::string_view kLodSuffix = "_LOD0";
} // namespace MeshReduce
