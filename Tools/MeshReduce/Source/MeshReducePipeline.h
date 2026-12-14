#pragma once

#include <optional>

#include "MeshReduceSettings.h"
#include "ReduceReport.h"

namespace MeshReduce {
    class TextureShrinker;

    /// @brief 1 つのモデルを軽くする（読む → 焼き込みと溶接 → テクスチャの枚のまとめ → 島の色のにじませ → 三角形を減らす → 見比べの絵 → 詰める →
    ///        画像を縮める → 材質を直す → GLB に書く。段の中身は Tools/MeshReduce/README.md の「1 回の実行の段」）。
    /// @param settings 設定（入力と出力のパス、目標、画像の上限、向き、長さ、粗さなど）
    /// @param shrinker 画像を縮める物（Initialize 済み）
    /// @return できなければ std::nullopt（Error のログに理由を出す）。できたら、数・誤差・大きさ・画像・時間・注意の報告
    /// @note  出力は 1 つの節が 1 つのメッシュ（<名前>_LOD0）を持つ形。部分は材質ごとに 1 つで、使う頂点だけを詰める。
    ///        光を当てない印の材質は、--keep-unlit が無ければ、印を外して金属 0・粗さ --roughness の PBR にする（両面はそのまま）。
    ///        出力のファイルは、一時ファイルに書いてから名前を替える（Engine::TryWriteFileAtomically）。
    [[nodiscard]] std::optional<ReduceResult> TryReduceModel(const ReduceSettings& settings, const TextureShrinker& shrinker);
} // namespace MeshReduce
