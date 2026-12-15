#pragma once

namespace Engine {
    /// @brief 画面の大きさ（Scene 層と Game が、アスペクト、UI の置き場所、マウスの位置からのレイに使う。EngineServices::GetViewport。8c-1）。
    /// @note  Release は窓のクライアント領域、Debug は出力の大きさ（Game の窓の的。RenderSystem::GetOutputWidth）。Application が毎フレーム、Scene の更新の前に決める。
    ///        マウスの位置（Input::GetMousePosition）も同じ画面の画素で読む（Debug は Game の窓の絵の左上が原点。Input::SetPointerOffset）。
    ///        メインのカメラの「固定の出力の大きさ」（Game02 の D-017）が効いている間は、画面の大きさはその大きさ（場面と字と絵をその大きさで描き、窓へ点のまま引き伸ばす）で、
    ///        マウスの位置もその画素で読む（窓の中の絵の矩形から直す）。窓の大きさは m_windowWidth / m_windowHeight。
    ///        窓の無い使い手（Tests12 の harness）では 0 × 0 のことがある（読む側は 0 を断る）。Release で最小化しても、Window が最小化の大きさを渡さないので前の大きさのまま。Scene 層と Game は、窓の大きさでなくこれを読む（FW12-ARC-007）。
    struct ViewportInfo {
        int m_width = 0;        ///< 幅（画素）
        int m_height = 0;       ///< 高さ（画素）
        int m_windowWidth = 0;  ///< 窓の幅（画素。Release は窓のクライアント領域、Debug は Game の窓の的。固定の出力（Game02 の D-017）の間だけ m_width と違う）
        int m_windowHeight = 0; ///< 窓の高さ（同じ）
    };
} // namespace Engine
