#pragma once

// 報告の型と、報告の文と JSON を作る関数を置く（CPP-HDR-005 から外す訳: 報告の段のヘッダにし、型と作る関数を一緒に見られるようにするため）。

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Engine/Utility/Json.h"
#include "GlbDocument.h"
#include "GlbFlatten.h"
#include "MeshReduceSettings.h"
#include "TextureAtlas.h"
#include "TextureDilate.h"

namespace MeshReduce {
    /// @brief モデルの中身の数（メッシュに書かれた物を 1 回ずつ数える。節が同じメッシュを 2 回使っても 1 回）。
    struct ModelCounts final {
        std::size_t m_meshCount = 0;
        std::size_t m_primitiveCount = 0;
        std::size_t m_vertexCount = 0;
        std::size_t m_triangleCount = 0;
        std::size_t m_materialCount = 0;
        std::size_t m_imageCount = 0;
        std::size_t m_imageBytes = 0; ///< 画像のファイルのバイトの合計
    };

    /// @brief モデルの中身を数える。
    [[nodiscard]] ModelCounts CountModel(const GlbModel& model);

    /// @brief 数を 3 桁ごとのコンマで区切った文字にする（1234567 は "1,234,567"）。
    [[nodiscard]] std::string FormatCount(std::size_t value);

    /// @brief バイト数を MB（小数 1 桁。1 MB = 1,000,000 バイト）の文字にする。
    [[nodiscard]] std::string FormatMegabytes(std::uintmax_t bytes);

    /// @brief --info の報告（部分、材質、画像、拡張、断る物の印）を作る（UTF-8、行の終わりは LF）。
    /// @param pathText 入力のパス（UTF-8）
    [[nodiscard]] std::string FormatModelInfo(std::string_view pathText, const GlbModel& model);

    /// @brief 焼き込みと溶接の報告（向き、捨てた部分、溶接の前後の数、材質のまとめ、箱の大きさ、サブメッシュごとの数と箱）を作る（--info の後ろに足す）。
    [[nodiscard]] std::string FormatFlattenInfo(const FlattenStats& stats, const FlatMesh& mesh, const ReduceSettings& settings);

    /// @brief 1 つの画像の報告（元と書き出しの形式・大きさ・バイト）。
    struct ImageReport final {
        int m_sourceIndex = 0;      ///< 元の images の番号
        std::string m_name;         ///< 元の images の name
        std::string m_sourceMimeType;
        std::uint32_t m_sourceWidth = 0;
        std::uint32_t m_sourceHeight = 0;
        std::size_t m_sourceBytes = 0;
        std::string m_mimeType;
        std::uint32_t m_width = 0;
        std::uint32_t m_height = 0;
        std::size_t m_bytes = 0;
        bool m_isReencoded = false; ///< 縮めて書き直したか（false は元のバイトのまま）
        bool m_isColor = false;     ///< 色の絵として使うか
    };

    /// @brief 1 つのモデルを軽くした結果の報告（数、誤差、大きさ、画像、時間、注意）。
    struct ReduceResult final {
        std::string m_inputText;                            ///< 入力のパス（UTF-8）
        std::string m_outputText;                           ///< 出力のパス（UTF-8）
        std::string m_name;                                 ///< 節とメッシュの名前（<名前>_LOD0）
        std::uintmax_t m_inputBytes = 0;                    ///< 入力のファイルの大きさ
        ModelCounts m_input;                                ///< 入力の数
        FlattenStats m_flatten;                             ///< 焼き込みと溶接の数
        std::vector<PageMergeReport> m_pageMerges;          ///< テクスチャの枚をまとめた組
        std::vector<DilateReport> m_dilates;                ///< テクスチャの島の色をにじませた画像
        std::optional<std::uint32_t> m_targetTriangleCount; ///< 三角形の目標（--triangles か、--ratio から決めた数）
        bool m_isSimplified = false;                        ///< 簡略化で減らしたか
        float m_simplifyError = 0.0f;                       ///< 簡略化の誤差（境界の箱の対角線に対する割合）
        std::size_t m_addedVertexCount = 0;                 ///< 簡略化が縮めた先に足した頂点の数（継ぎ目を動かすとき）
        std::uint32_t m_uvExtrapolationPixels = 0;          ///< 足す頂点の UV を島の外へ出してよい幅（画素。--uv-extrapolation）
        std::uint32_t m_uvExtrapolationTextureSize = 0;     ///< その幅を UV の単位にするときに割った、書き出す絵のいちばん長い辺（画素。テクスチャが無ければ 0）
        float m_maxUvExtrapolation = 0.0f;                  ///< 簡略化に渡した、足す頂点の UV が島から出てよい距離（UV の単位。テクスチャが無ければ +inf）
        bool m_isUvClamped = false;                         ///< 出てよい距離を超える UV を、縮めをやめる代わりに島の側へ寄せたか（--no-uv-clamp で false）
        std::size_t m_outputPrimitiveCount = 0;
        std::size_t m_outputVertexCount = 0;
        std::size_t m_outputTriangleCount = 0;
        std::size_t m_outputMaterialCount = 0;
        std::uint64_t m_cacheMissesBefore = 0;              ///< 書き出す三角形の、並べ替えの前の頂点キャッシュの外れの数（16 の FIFO の模型。Engine の ComputeVertexCacheStats）
        std::uint64_t m_cacheMissesAfter = 0;               ///< 同じ（並べ替えの後。書き出した順）
        std::size_t m_convertedUnlitCount = 0;              ///< 光を当てない印を外して PBR にした材質の数
        std::vector<ImageReport> m_images;
        std::array<double, 3> m_boundsMin{};                ///< 書き出した形の箱の小さい角（m）
        std::array<double, 3> m_boundsMax{};                ///< 書き出した形の箱の大きい角（m）
        std::uintmax_t m_outputBytes = 0;                   ///< 出力のファイルの大きさ
        std::vector<std::string> m_notes;                   ///< 注意（日本語）
        std::string m_previewText;                          ///< 書いた見比べの絵のパス（UTF-8。描かなければ空）
        double m_secondsPreview = 0.0;                      ///< 見比べの絵を描いた時間
        double m_secondsRead = 0.0;
        double m_secondsFlatten = 0.0;
        double m_secondsPages = 0.0;                        ///< テクスチャの枚のまとめ
        double m_secondsDilate = 0.0;                       ///< テクスチャの島の色のにじませ
        double m_secondsSimplify = 0.0;
        double m_secondsTextures = 0.0;                     ///< 詰めと画像と材質
        double m_secondsWrite = 0.0;
        double m_secondsTotal = 0.0;
    };

    /// @brief 軽くした結果の報告（コンソール用。UTF-8、行の終わりは LF）を作る。
    [[nodiscard]] std::string FormatReduceResult(const ReduceResult& result);

    /// @brief 軽くした結果の報告の JSON（--report。一括の報告の 1 項目）を作る。鍵は英語。
    [[nodiscard]] Engine::JsonValue MakeReduceResultJson(const ReduceResult& result);
} // namespace MeshReduce
