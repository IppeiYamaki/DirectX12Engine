# 開発の記録

段ごとに作った物と、確かめた結果の記録。README の「状態」の節に 2026-11-30 まで書いていた文を、変えずに移し、見出しだけを足した。

- 今の機能のまとめは、[README の「状態」](../README.md#状態) にある。ここの文は書いた時の物で、今の形と違う所がある。
- 文の中の「〜の節」は、README.md の節を指す。

## 今までの形（作り直しの 3〜7 段目のまとめ。2026-11-06 の時点）

作り直しの 6 段目（絵の比べと仕上げ）と、7 段目の 7a（DXC と SM 6.6、Bindless）と 7c-1（RayQuery の影）と 7b（メッシュシェーダーの輪郭線）と 7c-2（DXR の専用のパイプラインの遮蔽 AO）と 7d（描画の時間、計算のキュー、複数スレッドの記録、写しのキュー）まで済んだ（2026-11-06 の時点。3 段目の 0 準備と、レーン P の P-1 と P-2 と P-3 と、レーン R の R-1 と R-2 と R-3 と、レーン T の T-1 と T-2 が済み、6 段目で絵の比べと規範と設計の文書を作った）。D3D12 のデバイス・3 本のキュー（直接・計算・写し）・スワップチェーン（裏のバッファ 3 枚）・フェンス（フレームの重ね合わせ。キューごと）の上に、描くための土台（Engine で 1 本のルートシグネチャ（テクスチャは、b9 のルート定数の枡の番号で、シェーダーから見えるヒープを直に引く Bindless）、PSO のキャッシュ、アップロードのリングと定数、読み込み時の既定のヒープへの写し、遅延解放の列、既定のヒープの Mesh と基本形状、シェーダーから見える固定の枡のディスクリプタヒープ、テクスチャを既定のヒープへ写す道（CPU のミップ、写した後のバリア、枡 1 つの SRV）、描く部品（テクスチャの番号 0〜2）と OpaquePass・TransparentPass・SpritePass、描く先の的（`RenderTarget`）と資源の状態の遷移をまとめて出す部品（`ResourceStateTracker`））がある。その上に、FW11 の Scene 層（Scene・GameObject・Component・コルーチン・World・SceneManager）、物理、音（XAudio2）、カメラの操作、資産の読み込み（`AssetManager`）、デバッグの線（`DebugDraw` と `DebugLinePass`）、Debug の ImGui の土台と「デバッグ」の窓（ImGui の DX12 のバックエンド）、スクリーンショット（裏のバッファの読み戻し）、Debug のシェーダーの読み直し（PSO の作り直しと遅延解放）、Debug の階層とインスペクター（ギズモを含む）と資産の窓（テクスチャの縮小は、枡の GPU のハンドルを ImGui に渡す）、画面の 2D の UI と字（`UiImage`・`UiText`。四角の頂点はアップロードのリングから切り出す）、PMX の骨・モーフ・モーション・揺れもの（`Animator`。スキンの骨の行と頂点モーフの差分はアップロードのリングから切り出し、PSO の鍵の欄でスキンの版のシェーダーを選ぶ。揺れものは Jolt Physics）、影（段に分けたシャドウマップ。深度だけの的と、PS を置かない PSO）とポストエフェクト（場面の的、ブルーム、出口の色、FXAA。的の行き来は遷移のバリアでまとめる）、粒（`ParticleEmitter` と `ParticlePass`。粒ごとの頂点はアップロードのリングから、1 フレーム 16,384 粒まで切り出す）、空と輪郭線（`SkyPass` と `OutlinePass`。D3D11 のようにパスの終わりに状態を戻さない。倍率を持たない Mesh の輪郭線の 1.0 は、リングに 1 つ書いてストライド 0 で置く）を戻した。`GameMain` が予約した DemoScene の物を、Scene の MeshRenderer が `RenderQueue` に積み、影の絵を ShadowPass で描いてから、標準の OpaquePass、SkyPass、OutlinePass、TransparentPass、ParticlePass で場面の的に描き、カメラの AO が on なら AmbientOcclusionPass で遮蔽を掛け、PostEffectPass でブルームと出口の色を掛けて、その上に UI を SpritePass で重ねる（「動作確認の DemoScene」の節）。テクスチャ（`AssetManager::LoadTexture` と、OBJ と PMX の材質）を貼り、標準の Lit と Toon（点光源とスポットと、平行光源の影を含む）で描き、手続きの空と輪郭線も描く。窓の大きさの変更に追従する（カメラのアスペクトも）。Debug ではデバッグレイヤーを有効にし、デバッグレイヤーの文を Logger に流す（GPU ベースの検証は、環境変数 `FW12_GPU_BASED_VALIDATION=1` のときだけ入れる。8i の後）。アダプターは高性能の方を選び、名前をログに出す。Alt+Enter の排他の全画面は DXGI に任せない（`DXGI_MWA_NO_ALT_ENTER`。画面を持たない高性能のアダプターを選ぶノート PC では、DXGI の全画面が `DXGI ERROR #80` で失敗するため。全画面は、要るときに Window 側の枠なしの最大化として作る）。パスの GPU のマーカー（PIX のイベントの形。8i から印は自分で組む）と描画の時間（CPU の時計と GPU のタイムスタンプ）を付け、Debug ではデバイスが落ちたときに DRED の記録を出し、終了時に生き残りを報告する（「D3D12 のデバッグレイヤー（Debug）」の節）。

## 6 段目: DirectX11 版との絵の比べ

6 段目では、FW11（`bd2f4da`）と FW12 の DemoScene を、同じ内蔵の GPU で同じ 4 フレーム（0・43・60・120。1 フレーム 1/30 秒）撮って比べた。違いは、題名の字（DirectX11 と DirectX12）、ミップ（FW12 は CPU の 2×2 平均）と丸めの 2 以下の差、格子の箱の抜きの縁の数画素だけで、物が欠ける・色が違うなどの誤りは無かった。この絵を FW12 の絵の基準にした（手元の道具の置き場所 `DirectX12_Framework_LocalTests` の `tests/baseline/shots12`）。

## 7a: DXC と SM 6.6、Bindless

7 段目の 7a では、シェーダーを Windows SDK の DXC の SM 6.6（HLSL 2021。DXIL）でコンパイルするようにし（FXC の SM 5.0 から。Debug の読み直しとリフレクションも DXC）、テクスチャを Bindless で読むようにした（t0〜t6 のテーブル 7 本をやめ、b9 のルート定数に枡の番号を置き、シェーダーが `ResourceDescriptorHeap[番号]` で引く）。起動時に、アダプターが SM 6.6 と資源の結び付けの段 3 を持つかを確かめる。絵は 6 段目の基準と、丸めの差（最大 1、画素の約 0.016 %）だけが違ったので、DXC で撮った絵を 7a からの基準にした（`tests/baseline/shots12_7a`）。規範は GameDevHub の `Projects/DirectX12_Framework/project-rules.md`（FW12-*）、設計は同じフォルダの architecture.md にある。

## 7c-1: RayQuery の影

7 段目の 7c-1 では、平行光源の影を、シャドウマップの代わりに DXR のインラインのレイトレーシング（`RayQuery`）で付けられるようにした（LightComponent の `SetShadowTechnique(ShadowTechnique::RayTraced)`。既定はシャドウマップのままなので、絵の基準は変わらない）。場面の加速構造（Mesh ごとの BLAS、スキンの人形は計算シェーダーでスキンした位置の BLAS を毎フレーム更新、場面の TLAS を毎フレーム作り直す）を `RaytracingScene` がパスの前に作り、Lit と Toon のレイの影の版の PS が、画素から光の向きへの影線を TLAS に問い合わせる（切り抜きの Material は、候補の三角形の UV で基本色のアルファを読んで穴を開ける）。DXR の段 1.1 以上の GPU（この PC では RTX 4060）だけで、無い GPU（内蔵の Intel）では Warn を 1 回出してシャドウマップで描く。レイの影の絵の基準は `tests/baseline/shots12_7c_rt`（RTX）。

## 7b: メッシュシェーダーの輪郭線

7 段目の 7b では、輪郭線の殻を、頂点シェーダーの代わりにメッシュシェーダーで作れるようにした（`Material::SetOutlineTechnique(OutlineTechnique::MeshShader)`。既定は頂点シェーダーのままなので、絵の基準は変わらない）。Mesh を作るときに、インデックスを頂点 64・三角形 126 までのメッシュレットに分けて（`BuildMeshlets`。インデックスの順に区切る）1 本のバッファに持ち（`MeshletResources`）、メッシュシェーダー（`OutlineMS`。スキンの物は `OutlineSkinnedMS`）のグループ 1 つがメッシュレット 1 つの頂点を Bindless で読み、頂点シェーダーと同じ式で押し出して三角形を出す（入力アセンブラーは使わず、`DispatchMesh`）。メッシュシェーダーが引く物の番号は、ルート CBV b10（`MeshletCB`）で渡す。メッシュシェーダーの段 1 以上の GPU（この PC では RTX 4060）だけで、無い GPU（内蔵の Intel）では Warn を 1 回出して頂点シェーダーで描く。メッシュシェーダーの絵は、頂点シェーダーの絵とビットまで同じ（基準は `tests/baseline/shots12_7b_ms`（RTX））。機能の段に頼る描き方の決まり（レイの影と共通）は、規範 FW12-GPU-008 にした（「設計と規約」の節）。

## 7c-2: DXR のパイプラインの遮蔽（AO）

7 段目の 7c-2 では、DXR の専用のパイプライン（状態オブジェクト、シェーダーテーブル、`DispatchRays`）の見本として、遮蔽（AO。アンビエントオクルージョン）を足した（`CameraComponent::SetAmbientOcclusionEnabled`。既定は off なので、絵の基準は変わらない）。場面の物を描いた後、ポストエフェクトの前に、`AmbientOcclusionPass` が場面の的の深度から画素ごとの位置と法線を作り、レイ生成のシェーダーが短い光線を数本飛ばして（当たりのシェーダーは無く、ミスのシェーダーが「届いた」を返す）、届いた割合を R8 の的に書き、計算シェーダーでぼかして、掛け算のブレンドの全画面の三角形で場面の色に掛ける。場面の加速構造は 7c-1 の `RaytracingScene` と同じ TLAS で、インスタンスのマスクで影線（影を落とす物だけ）と遮蔽の光線（全部の物）を分ける。DXR の GPU（この PC では RTX 4060）だけで、無い GPU（内蔵の Intel）では Warn を 1 回出して off として描く。AO の絵の基準は `tests/baseline/shots12_7c2_ao`（RTX）。

## 7d: 描画の時間、キュー、複数スレッドの記録

7 段目の 7d では、描画を速くする D3D12 の形を 4 つ入れた。① 描画の時間（`FrameTimings`。区切りごとの CPU の時計と GPU のタイムスタンプ。「描画の確かめの道具」の節）、② 計算のキュー（レイの影と AO の加速構造（スキンの計算シェーダー、BLAS、TLAS）を COMPUTE のキューに先に出し、直接のキューが GPU 側の `Wait` で待つ。CPU は待たない）、③ 複数スレッドの記録（コマンドリストを前・影・場面・後の 4 本の束に分け、影の束をワーカーのスレッドが、場面の束を主が並べて記録して、`ExecuteCommandLists` に束の順でまとめて出す）、④ 写しのキュー（読み込みの写しを COPY のキューに出し、直接のキューが GPU 側で待ってからテクスチャを読む状態へ遷移させる。キューをまたぐ資源は COMMON を経由する）。どれも絵は変わらない（7 つの基準と全部ビットまで同じ）。DemoScene は小さいので Release の数はほとんど変わらず（記録は全部で 0.2 ms。計算のキューの重なりで、レイの影と AO の場面の GPU の直接のフレームが 0.3〜0.45 ms 短くなる）、GPU ベースの検証で記録が重い Debug では主の記録が 2.5 ms から 1.8 ms になった。詳しくは「複数スレッドの記録と計算のキュー」の節。決まりは規範 FW12-GPU-009〜011、解説は GameDevHub の `Knowledge/DirectX12/dx12-guide-multithreading.md`。

## 8h: Game のシェーダー

8 の段（ゲームを 1 本作る前に入れる物）の 8h では、Game が自分のシェーダーを持つ口（`AssetManager::LoadShader`）を入れた。Game の `Assets/Shaders/` の .hlsl を、標準のシェーダーと同じ規則（DXC の SM 6.6。名前の終わりで種類を決める）でビルドし（.cso は実行ファイルの隣の `Assets/Shaders/` に出し、元の .hlsl と .hlsli は写さない）、`Engine::ShaderDesc`（VS と PS の .hlsl。スキンの版とレイの影の版も置ける）を `LoadShader` に渡して受け取った Shader を Material に渡すと、MeshRenderer がそのシェーダーで描く。ルートシグネチャは Engine の 1 本のままで、Game のシェーダーも `Common.hlsli` の表に従い（register を足さない。表に無い番号を使う PSO は作れない。規範 FW12-GPU-001）、Game の値は Material の定数（`MaterialBuffer`）に足した自由な欄 `g_custom`（float4 を 4 つ。`Material::SetCustomParameter`）で渡す。Lit の光と影の式は、`LitPixel.hlsli` の `ShadeLitPixelPS` で使い回せる。Debug の F5 の読み直しは、標準と Game のシェーダーをまとめてコンパイルし、全部が通って C++（Game の物はビルドした .cso）と形が食い違わないときだけ入れ替える。見本は、DemoScene の左の Lit の球を、縁を光らせながら溶かしては戻す `DissolveSample`（T で on / off。既定は off）。既定の絵は変わらない（5 つの基準と全部ビットまで同じ）。見本の絵の基準は `tests/baseline/shots12_8h_dissolve`（RTX）。使い方は「資産（Assets）」の節の「Game のシェーダー（Assets/Shaders）」。

## 8b: 設定とセーブ

8 の段の 8b では、設定とセーブを書く・読む形を入れた。自作の JSON（`JsonValue`、`TryParseJson`、`WriteJson`。読めないときは行と桁を返す）を、`Engine::SaveStore`（`GetServices().GetSaveStore()`）が `{ format, version, data }` の包みにして、利用者のフォルダ（`%LOCALAPPDATA%\DirectX12_Framework\`）に原子的に書く（一時ファイルに書いて書き切ってから、`MoveFileExW` の 1 回の名前替えで置き換える。前の物は `.bak` に残す。本体が読めなければ `.bak` を読み、読めなかった本体は次の保存で `.broken` に退く）。Engine の設定ファイル `settings.json`（窓の大きさと全画面、VSync、音量 3 つ、デバッグ表示の言語）は、窓を作る前に読んで当て（無ければ既定の値で書く）、`Application::SaveSettings()` で書く（見本の GameMain は終了のときに書く）。DemoScene では、F6 でカメラと積む箱と経過時間を `demo_save.json` に書き、F7 で読み戻す。絵は変わらない（8h の見本の絵を含む 6 つの基準と全部ビットまで同じ）。決まりは規範 FW12-SAV-001（設定とセーブは format と version を持つ JSON として原子的に書く）と FW12-SAV-002（利用者のデータは利用者のフォルダにだけ書く）。使い方は「セーブとロード（JSON、設定ファイル、利用者のフォルダ）」の節。

## 8a: 名前付きの操作

8 の段の 8a では、入力の層 `Engine::InputActions`（名前付きの操作）を入れた。Game は「跳ぶ」「進む」のような操作を、キー・マウス・パッドの割り当てから分けて名前で読む（組、Button / Axis1D / Axis2D の操作、複数の割り当て、押された・離されたを 1 回にする決め方、「次に押された物を割り当てる」）。`Key` を全部のキー（97 個）に広げ、名前の表（`InputNames`）を足した。動作確認の DemoScene の操作は名前に替え（8h の T と 8b の F6 / F7 も `ToggleDissolve`、`SaveDemo`、`LoadDemo` にした）、パッドにも割り当て、矢印キーと十字キーと左スティックで点光源を動かす見本を足した（入力の無いフレームは動かさないので、絵は変わらない。8h の見本の絵を含む 6 つの基準と全部ビットまで同じ）。使い方は「入力」の節。決まりは規範 FW12-INP-001、解説は GameDevHub の `Knowledge/Engine/engine-guide-input-actions.md`。

## 8e: 裏の読み込みと切り替えの演出

8 の段の 8e では、資産を裏のスレッドで読み、済んでから Scene を切り替える形（裏の読み込みと切り替えの演出）を入れた。資産の読み込みを、ファイルを読んで解く CPU の段（`TryPrepareTextureData`、`TryPrepareMeshData`、`AssetDecoding` の `Decode*`）と、D3D12 の資源を作って写す GPU の段に分け、`AssetManager::RequestPreload` が CPU の段を働き手のスレッド（`AssetLoadWorker`。1 本。自分の COM（MTA）と WIC を持つ）に渡し、毎フレームの `AssetManager::Update` が届いた結果を主のスレッドで GPU の段にかける（1 フレームに 4 ms までを目安に、1 つの束にまとめる）。持ち手（`PreloadHandle`）で進み具合を見て、`Scene::RequestScene(scene, handle)` に渡すと、済むまで待ってから切り替わり、次の Scene の `OnLoad` の `Load*` はキャッシュに当たる。画面を黒で覆う標準の Component `Engine::ScreenFade` も足した。動作確認の DemoScene には、Backspace で TitleScene、Enter で LoadingScene（DemoScene の資産 13 件を裏で読み、バーと件数を出す）を通って DemoScene に戻る見本の流れを足した（最初の Scene は今までどおり DemoScene なので、絵は変わらない。8h の見本の絵を含む 6 つの基準と全部ビットまで同じ）。使い方は「裏の読み込みとシーンの切り替え」の節。決まりは規範 FW12-THR-001、解説は GameDevHub の `Knowledge/Engine/engine-guide-async-loading.md`。

## 8i: 配る道具

8 の段の 8i では、ゲームを人に渡す形を入れた。`Tools/Package/Package-Release.cmd`（か `.ps1`）が Release をビルドし、配る物だけ（exe、git が追跡している `Assets` と `EngineAssets` の資産、`NOTICES.txt`、`README.txt`。`Assets/Private` の素材と Debug の物は入れない）を集めて確かめ、zip にする。`NOTICES.txt` は `Tools/Package/Notices.txt`（外部のライブラリの著作権の表示と許諾文）から作り、台本は `Source/ThirdParty` のフォルダが全部 `Notices.txt` にあるかを確かめる（足りなければ止める）。ゲームの名前と版は `Source/Game/GameVersion.h` の 3 行（`kGameName`、`kGameTitle`、`kGameVersion`）で決め、exe と zip の名前、窓の題名、設定とセーブのフォルダの名前に使う。Release は C++ のランタイムを静的にリンクし（`/MT`）、パスの GPU のマーカーの印を WinPixEventRuntime の DLL を使わずに自分で組む（`GpuMarkerBlob`。RenderDoc の Event Browser には前と同じ名前が並ぶ）ので、配る物に DLL は無く、VC++ の再頒布パッケージの無い PC でも展開するだけで動く。8i の後の直しで、Debug の GPU ベースの検証を既定で切った（環境変数 `FW12_GPU_BASED_VALIDATION=1` で入れる。RTX では最初のフレームが約 15 秒止まるため）。使い方は「配る（Tools/Package）」の節。

## 8f: glTF 2.0

8 の段の 8f では、glTF 2.0 のモデル（`.gltf` と `.bin`、`.glb`）を、OBJ と PMX と同じ `AssetManager::LoadMesh` / `LoadModel` / `RequestPreload` で読めるようにした（読み手は自作の `Engine::TryParseGltf`。8b の自作の JSON と、`Engine::TryDecodeBase64` の上）。ノードの木の行列を頂点に焼き込み、右手系を左手系に直し、材質（基本色、基本色のテクスチャ、alphaMode と alphaCutoff、両面、発光の強さ）を Material に写す。`.glb` と data: の URI に埋め込んだ画像は、テクスチャのキャッシュに「モデルのパス#images/番号」の名前で入れ、裏読みでは形と一緒に働き手のスレッドで解く（`ImageLoader::TryLoadFromMemory`）。動作確認の DemoScene には、Blender 4.5 で作った 2 つの見本（`GltfCrate.glb` の箱と、`GltfPair.gltf` の親子の 2 つの物）を置き、M（`ToggleGltfSamples`）で出す・消す（起動したときは消してあるので、既定の絵は変わらない。見本を出した絵の基準を 1 つ足し、ほかの 6 つの基準と全部ビットまで同じ）。見本の流れの裏読みは 15 件になった。使い方は「資産（Assets）」の節の「モデル（glTF）」。

## 8c-1: Game の窓とドッキング

8 の段の 8c-1 では、Debug 構成の画面を、ドッキングできる ImGui の窓に分けた。場面は Debug だけの「最後の的」（`RenderTarget`。色 `Rgba8Unorm` と深度 `Depth24Stencil8` で、裏のバッファと同じ形式なので PSO の鍵は増えない）に描き、Game の窓（`GameViewPanel`）に `ImGui::Image` で出す（ImGui は SRC_ALPHA で混ぜるので、表示用の SRV は A を 1 に固定する）。パスは描く先が裏のバッファか最後の的かを知らずに「出力」に描き（`RenderContext::BindBackBuffer`）、画面の大きさも出力の大きさ（`RenderSystem::GetOutputWidth` / `GetOutputHeight`、記録の中は `RenderContext::m_outputWidth` / `m_outputHeight`）から読む。ImGuiPass はいつも最後に描き（`IRenderPass::IsDrawnLast`。`AddPass` はその前に足すので、Game のパスも Game の窓に出る）、最後の的を読む状態にしてから、本物の裏のバッファに ImGui の窓を描く。窓は階層・インスペクター・「デバッグ」・資産に Game とログを足した 6 つで、既定の配置（真ん中に Game、左に階層、右の上にインスペクター、右の下に「デバッグ」、下にログと資産のタブ）を作り、「既定の配置に戻す」で戻せる。Scene 層と Game は画面の大きさを `EngineServices::GetViewport()` から読み（Debug は Game の窓の中身の大きさ、Release は窓のクライアント領域）、マウスの位置は Game の窓の絵の左上からの画素になる（`Input::SetPointerOffset`）。Game の窓の絵の上で押したマウスは、全部離したフレームまでゲームの物（窓の外へ出ても続き、その間はキーもゲームへ）。ギズモは Game の窓の中に描く。8e の見本の流れ（TitleScene、LoadingScene のバー、画面を覆うフェード）も Game の窓の中に出る。ログの窓（Logger の Debug だけの溜め。最後の 1,000 行。行を選んでコピーできる）と、Game の窓の上の帯の時間の道具（一時停止と 1 フレーム進める。`Time::RequestStep`）も足した。F9 は、Debug では Game の窓の中身（最後の的）を撮る（読み戻しの元を `GraphicsDevice::RequestReadback` に広げた）。Release は今のまま（的を持たず、裏のバッファに直に描く）なので、絵は変わらない（8h と 8f の見本の絵を含む 7 つの基準と全部ビットまで同じ）。使い方は「Debug の画面」の節。決まりは規範 FW12-ARC-007、解説は GameDevHub の `Knowledge/DirectX12/dx12-guide-game-view-target.md`。

## 8c-2: Scene の窓

8 の段の 8c-2 では、Debug 構成の画面に Scene の窓（`SceneViewPanel`）を足した。編集用のカメラ（窓が持つ位置と向き。Scene の GameObject ではないので、階層に出ず、Scene を切り替えても残る）から見た場面を、ゲームのカメラと同じ描画の要求と光で、編集用の的にもう一度描いて出す（`RenderFrame::m_editorView`）。視点ごとに変わる物（FrameCB、影の段、透明の物と粒の並べ替え、出力の大きさと的、ポストエフェクトと AO の的）と、1 フレームに 1 回の物（光、頂点モーフの写し、場面の加速構造）を分け、パスは視点で変わる値を `RenderContext`（`GetView` と `m_viewFrame`）から読む。編集用の視点は、後の束で Game の視点のパスの後に主が順に記録し（束は増やさない）、影の絵は編集用の視点の段で描き直す。編集用のカメラは、カメラの操作（`SceneViewCameraController`）と同じ中身（新しい `Scene/SceneViewCameraMotion`）で動き（倍率を掛けない時間なので、一時停止の間も飛べる）、F と階層のダブルクリックは、Scene の窓が見えていれば編集用のカメラを寄せる。ギズモは Scene の窓が見えていれば Scene の窓に出し、デバッグの線は両方の窓に出す（Game の窓は上の帯のチェックで消せる）。見えている窓の視点だけを描く（既定の配置では Game と Scene が同じ場所のタブなので、描く量は 8c-1 と同じ）。窓を足した版を取り込んでも、手で直した配置は残り、足した窓だけが入る。インスペクターは、Component の間に線と余白を入れ、見出しの色を明るくした。カメラの操作で、注視点の距離がとても大きいときの平行移動の桁あふれも直した。Release の絵は変わらない（絵の比べの基準とビットまで同じ）。9aa を取り込んだ後は、多重サンプルの場面の的と解決の的も視点ごとに持ち、編集用の視点も同じサンプルの数で描く（基準は `shots12_9aa_*`）。使い方は「Debug の画面」の節の「Scene の窓」。

## 8c-2b: 再生と停止

8 の段の 8c-2b では、Debug 構成に再生と停止を足した。画面の一番上の帯（`PlayModeToolbar`。`DebugImGuiSystem::BeginMainToolbar` が、ドッキングの場所の前に場所を取る）の真ん中に ▷（再生）・□（停止）・‖（一時停止）・▷|（1 フレーム進める）を置き、Ctrl + P（再生と停止の行き来）、Ctrl + Shift + P（一時停止の行き来）、Ctrl + Alt + P（1 フレーム進める）でも押せる。状態は `PlayModeState`（停止・再生・一時停止）が持ち、Application がフレームの頭（Scene の切り替えの前）で、そのフレームにすることを決める。停止と一時停止の間は、Scene と Component の時間で進む物（FixedUpdate、物理、Update、コルーチン、LateUpdate）を呼ばず、OnStart と生成と破棄の反映だけを行い（`World::StartPending`。描く要求は出るので、場面は止まった形で見える）、音は全体を止める（`AudioSystem::SetPaused`）。Game の `OnUpdate`（見本の GameMain の Esc、F9、F5）はいつも呼ぶ。□ は、▷ を押した時の Scene をコードから作り直す（▷ のフレームに `Scene::CreateFreshCopy` で新しい物を取っておき、□ のフレームにその Scene への切り替えを予約する。見本の DemoScene・TitleScene・LoadingScene は `SceneFlow` から作り直す）。起動は停止で始まる（手元の確かめの台本は、環境変数 `FW12_PLAY_ON_START=1` で再生で始める）。Game の窓の上の帯の時間の道具（8c-1）は、一番上の帯へ移した。見本の DemoScene の MainCamera からは、カメラの操作（`SceneViewCameraController`）を外し（Debug と Release。Game の窓のカメラは置いた位置から動かない）、F と階層のダブルクリックは、いつも Scene の窓の編集用のカメラを寄せる（見本のセーブもカメラを書かない）。Release は帯も状態も無く、いつも再生で、絵も変わらない（`shots12_9aa_*` の基準とビットまで同じ）。使い方は「Debug の画面」の節の「再生と停止」。

## 8c-2c: 道具の帯とアイコン

8 の段の 8c-2c では、Debug 構成に道具の帯とアイコンを足した。帯の印は自作のアイコンの絵（`EngineAssets/Editor/Icons/` の PNG。29 個を 16 px と 32 px で。台本 `Tools/Icons/make_editor_icons.py` が図形から作る）で、`EditorIcons` が起動時に読み（読めない印は Warn を 1 回出して、文字か図形で出す）、Debug の出力にだけ写す（配る zip には入れない。`Package-Release.ps1` の確かめが断る）。一番上の帯の ▷ □ ‖ ▷| を印の絵にし、右の端に「既定の配置に戻す」を置いた（「デバッグ」の窓から移した）。Scene の窓には 3 つの帯を足した: 左に手（Q。絵の上の左ドラッグで平行移動し、ギズモを出さない）・移動（W）・回転（E）・拡大（R）、上にギズモを置く所（物の原点か、物と子孫の Mesh の箱の中心。中心で回すと、位置も中心の周りに回る）・軸の向き（X）・Ctrl の刻みの値、下にカメラの設定（8c-2 の上の帯の欄）・ポストエフェクト・デバッグの線（Scene の窓だけ）・格子（y = 0 の面。不透明の物に隠れる。新しい `EditorLinePass` が、遮蔽の後、ポストエフェクトの前に、編集用の視点にだけ描く）。道具の値（`SceneEditTools`）は Scene の窓の帯とインスペクターとキーで共有し、Q / W / E / R / X は、停止と一時停止の間はどの窓が前でも、再生の間は Scene の窓が前のときだけ効く（選んだ物が無くても）。Game の窓の上の帯は、Stats（FPS、フレームの時間、描く要求の数を絵の左上に重ねる）・Gizmos（デバッグの線）・音を消す（`AudioSystem::SetMuted`。主の音量の値は変えない）の印にし、階層の行の頭に物の種類の印、ログの窓の上の帯に重大度の印と行の数を出す。どの値も保存しない。Release は何も変わらない（`shots12_9aa_*` の基準とビットまで同じ）。使い方は「Debug の画面」の節の「道具の帯」。

## 8c-3: プロジェクトの窓

8 の段の 8c-3 では、Debug 構成にプロジェクトの窓を足した（`Engine::ProjectPanel`）。リポジトリの `Assets/` と `EngineAssets/` と利用者のフォルダ（設定とセーブ）をフォルダの木で出し（読み込んである資産の行に ●）、選んだファイルの種類・大きさ・更新日時・写し（実行ファイルの隣。ゲームが読む物）の状態・キャッシュの状態（持ち主と中身。テクスチャは縮小の絵）を見せる。操作は、場所を開く、パスをコピー（`Load*` と `ShaderDesc` に書く形）、テクスチャの読み直し、シェーダーの読み直し（F5 と同じ）、まだ読んでいない資産を試しに読む（ゲームと同じ裏読みの口。場面には置かない）、音を鳴らす、文字のファイルの中身を読むだけの欄に出す、の 7 つ。Game が並べた場面（C++ のクラス。今は見本の流れの 3 つ）も木に出て、選んで切り替えられる。ファイルを作る・消す・動かす・書き換えることはしない。資産の窓の glTF の埋め込みの画像の「読み直す」は押せなくした（`AssetCacheEntry::m_isEmbedded`）。Release は何も変わらない。使い方は「プロジェクトの窓（Debug）」の節。

## 8d: 全画面と DPI

8 の段の 8d では、全画面と DPI を入れた。全画面は枠なしの最大化（窓の枠を外して、窓のある画面いっぱいに広げる。DXGI の排他の全画面は使わない）で、F11（Game の操作 `ToggleFullscreen`）と Alt+Enter（Engine の窓がメッセージの一番先で受けるので、ゲームの Enter にならない）で切り替える。プロセスは Per-Monitor V2 の DPI に対応し（100 % より大きい画面でもぼけない）、窓の大きさは物理の画素で扱う（settings.json の幅と高さ = 描く画素）。Debug の ImGui は、窓のある画面の拡大率で字と余白と道具の印を広げる。VSync は実行中に切り替えられ、ティアリングを許す旗が使える PC では、切ると画面の更新を待たずに出す。settings.json に最大化（`window.maximized`）を足し、全画面・最大化・ふつうの大きさ・VSync を終えたときの値で残す。「デバッグ」の窓に見出し「画面」を足した。描く解像度の倍率は後の段。Release の絵は変わらない。使い方は「全画面と DPI」の節。

## 8g: 音の形式

8 の段の 8g では、読める音の形式を足した。WAV に加えて、MP3・FLAC・M4A（AAC）・WMA を、Windows の Media Foundation で解いて読む（`AssetManager::LoadSound` と、裏の前読みの `RequestPreload`。拡張子で、WAV の読み手か Media Foundation かを分ける。外部のライブラリは無し）。解き手は `Engine::MediaFoundationDecoder`（`IMFSourceReader` で、メモリの上のファイルのバイトを 16 ビットの PCM に解く。標本の周波数とチャンネルは元のまま）で、`AssetManager`（主のスレッド）と裏読みの働き手が 1 つずつ持ち、それぞれが `MFStartup` と `MFShutdown` を対で呼ぶ。Media Foundation の DLL は import せず、起動のときに System32 から読むので、Media Foundation の無い PC（Windows の N エディションで Media Feature Pack を入れていない物）でもアプリは起動し、WAV は鳴る（MP3 などは Error で案内する）。MP3 は、形式の決まりで頭と終わりに余り（無音）が付き、Media Foundation は切らないので、頭のタグ（LAME の続き）の数で切る（`Engine/Platform/Audio/Mp3GaplessInfo.h`。MP3 のフレームを数えた数と解いた長さが、タグの数と合うときだけ。合わなければ、切らずに Warn）。動作確認の DemoScene の BGM を、自作の MP3（`Assets/Sounds/DemoBgm.mp3`。22,050 Hz・モノラル・64 kbps。約 65 KB。前の WAV は約 350 KB）に替えた（解くと、元の WAV と同じ 176,400 フレーム = 8 秒で、ループのつなぎ目に無音が入らない）。既定の絵は変わらない（7 つの基準と全部ビットまで同じ）。使い方は「サウンド」の節。

## 9aa: アンチエイリアス（MSAA）

9 の段の 9aa では、縁のぎざぎざを消すアンチエイリアスを入れた。場面の的を多重サンプル（MSAA。既定 4x。`settings.json` の `graphics.msaa` と `RenderSystem::SetMsaaSampleCount`。1・2・4・8）にし、ポストエフェクトの前に、自作の全画面のシェーダーで 1 サンプルへ解決する（`SceneTargetPass::ResolveColor`。画面に出る色に合わせて平均するので、暗い輪郭線が太く見えたり、1 を超える明るい物の縁に段が残ったりしない）。物の輪郭と、輪郭線の殻の外の縁と本体との境が、ぼけずになめらかになる。遮蔽（AO）は、深度のサンプル 0 を 1 サンプルの深度の的へ写してから読む（`SceneTargetPass::ResolveDepth`）。切り抜きの Material は、多重サンプルの的ではアルファ・トゥ・カバレッジで描く（`ApplyAlphaCutoutPS`。穴の縁がなめらかになる）。多重サンプルでは消えない陰の中の硬い境（反射の硬い段、リムの段、トゥーンのランプ）は、画面の上の値の変化（`fwidth`）から、1 画素ほどの幅でつなぐ（1 サンプルの絵にも効く）。PSO の鍵に、サンプルの数（`PipelineStateKey::m_sampleCount`。今の描く先から取る）とアルファ・トゥ・カバレッジの印を足した。既定の絵が変わったので、LT12 の絵の基準は `shots12_9aa_*` に足した。使い方は「アンチエイリアス（MSAA）」の節。解説は GameDevHub の `Knowledge/DirectX12/dx12-guide-msaa.md`。

## 9m1: 骨の表とモーションの一般化

9 の段の 9m1 では、FBX と VRM のモデルを変換せずに読んで動かす段（9m）の土台として、骨の表とモーションを一般化した（この時点では読み手はまだ無く、FBX は 9m5、glTF のスキンとアニメは 9m2、VRM は 9m3 で足した）。骨の表（`ModelSkeleton`）に一般の骨の形（`ModelSkeletonKind::General`。休みのローカルの回転と位置、逆バインド行列）を、モーション（`MotionClip`）に小数のフレームのキーのクリップ（`MotionClipKind::Sampled`。キーの間は線形か段、名前は UTF-8）を足した。Animator の口は変えず、どちらの形の骨の表とクリップも同じ口で動かせる（VMD のクリップと小数のフレームのクリップの間でも `CrossFadeMotion` で混ぜられる）。骨のポーズ（`BoneLocalPose`）は、どちらの形でも休みの姿勢のモデルの軸の値にした（休みの回転を持つ骨でも、同じ値で同じ向きに動く）。PMX の骨の表と VMD のクリップの計算は前の式のままで、絵は変わらない。使い方は「資産（Assets）」の節の「骨の表とモーションの形（一般の骨、小数のフレームのクリップ）」。

## 9m5: FBX

9 の段の 9m5 では、FBX（バイナリの 7.x）のモデルとモーションを、変換せずに読めるようにした。`LoadModel` と `LoadMesh` が `.fbx` の形・スキンの重み・一般の骨の表・材質を、`LoadMotion` が `.fbx` のアニメ（小数のフレームのキーのクリップ）を読む（裏の前読みの `RequestPreload` も同じ）。読み手は自作で、外部のライブラリは足していない（zlib の解凍 `Utility/Inflate`、バイナリの木 `FbxBinary`、物の表 `FbxScene`、変換の式 `FbxTransform`、形と骨とモーションの組み立て `FbxParser`。`Inflate` は `Utility/`、ほかは `Graphics/Resources/` にあり、どれも d3d12 を含まない CPU の仕事）。描き方（スキン、影、輪郭線）とシェーダーは変えていない。使い方と読める範囲は「資産（Assets）」の節の「モデルとモーション（FBX）」。

## 9m2: glTF のスキンとアニメとモーフ

9 の段の 9m2 では、glTF のスキン・アニメ・モーフを読めるようにした。`LoadModel` と `LoadMesh` が、skin のある形か targets のある形かアニメの的のノードのある `.gltf` / `.glb` を、ノードを骨にした一般の骨の表と頂点の重みと頂点モーフの表を持つ形で読み、`LoadMotion` が `.gltf` / `.glb` の最初のアニメを小数のフレームのキーのクリップにする（裏の前読みの `RequestPreload` も同じ）。skin も targets もアニメも無いファイル（DemoScene の見本）は、前と同じくノードの行列を焼き込む形で、絵は変わらない。使い方と読める範囲は「資産（Assets）」の節の「モデル（glTF）」。

## 9m3: VRM 0.x

9 の段の 9m3 の①では、VRM 0.x（`.vrm`）を読めるようにした。`LoadModel` と `LoadMesh` が `.vrm` を glTF として読み、VRM 0.x のモデルの前（−Z）を、Z の符号を変えて +Z に向ける。拡張の meta（作者と利用の条件）を Info に出し、humanoid（人型の骨）を骨の表に結びつける（`Engine/Graphics/Resources/VrmExtensions`）。9m3 の②で、表情（`blendShapeMaster`）を、VRM 1.0 の名前のグループのモーフにした（0.x の名前でも引ける）。9m3 の③で、揺れもの（`secondaryAnimation`）を `Animator` で揺らせるようにした（`Animator::SetSpringBones`。自作の `SpringBoneSolver`）。9m3 の④で、MToon の材質の値を、Toon（陰のランプ、スフィア、リム）と PBR（金属 0・粗さ 1、発光、法線マップ）と輪郭線に写すようにした（MToon で描く形は 9m4 で足した）。使い方は「資産（Assets）」の節の「モデル（VRM 0.x）」。

## 9m6: 人型の移し

9 の段の 9m6 では、人型の移しを足した。Mixamo の FBX のモーションを、骨の名前と向きの決め方が違う VRoid の VRM に当てて動かせる（`SetMotion` などの口はそのまま）。読み手が骨とトラックに人型の骨の印（`Engine/Graphics/Animation/HumanoidBones`）を付け、`MotionBinding` が名前で当たらないトラックを人型の骨で当てる。使い方は「資産（Assets）」の節の「人型の移し」。

## 9m4: MToon

9 の段の 9m4 では、標準のシェーダーに MToon（`Engine::StandardShader::MToon`）を足した。VRM 0.x の MToon の値（光の色と陰の色の絵と境目、環境の光、マットキャップ、発光、法線マップ、輪郭線の光の混ぜ）で描く。「場面に置く」の自動の `.vrm` は MToon になる。使い方は「資産（Assets）」の節の「モデル（VRM 0.x）」。

## 9m7: 画面で資産を確かめる口

9 の段の 9m7 のうち、足した資産をコードを書かずに画面で確かめる口を先に入れた。Debug 構成のプロジェクトの窓で、形のファイル（`.fbx` も）を選んで「場面に置く」を押すと、今の場面に 1 つの物として置かれ、モーションとして読めるファイル（`.vmd`、`.fbx`、`.gltf`、`.glb`）を選んで「選んだ物に付ける」を押すと、階層で選んでいる物の Animator に付いてループで再生される。置いた物は場面の配置として保存されない（停止で場面を作り直すと消える）。「プロジェクトの窓（Debug）」の節。

## レーン J: ダブルクリックで開く

9 の段のレーン J では、Debug 構成のプロジェクトの窓を、Unity のプロジェクトの窓のようにダブルクリックで開けるようにした。木に `Source/`（C++ のコード）を足し、コード・シェーダー・文字のファイルはダブルクリックで既定のエディター（自動では一番新しい Visual Studio。vswhere で見つける）、テクスチャ・音・形・モーションは Windows の既定のアプリで開く。右クリックで、ほかのエディター（見つけた Visual Studio の版・VS Code・メモ帳）で開く、既定のエディターを替える（`settings.json` の `debug.codeEditor` に残る）、場所を開く、パスをコピーができる（詳細の「場所を開く」「パスをコピー」のボタンは右クリックに移した）。場面の一覧はダブルクリックで切り替わり、停止の間にインスペクター・ギズモ・「場面に置く」「選んだ物に付ける」で場面を変えていたら、変えた物が消えることを確かめてから切り替える（場面はまだファイルに保存できない）。Release は何も変わらない（`settings.json` の `debug` に `codeEditor` の欄が増えるだけ）。「プロジェクトの窓（Debug）」の節。

## DirectX11 版から写した機能の戻し方

FW11 から写した機能は、D3D12 の描画の層（Texture、Material、的、パス）ができた所から順にビルドに戻す（Mesh と基本形状は 2 の段で、RenderQueue・Material・Model と標準のパスの枠（OpaquePass）は 3 の段の 0 準備で戻した）。FW11 から写した .cpp は、3 の段のレーン P の P-3 で全部ビルドに入った（「ビルドの設定」の節）。各機能の節は、写したコードの説明としてそのまま残してある（D3D12 で変わった所は、各節の「D3D12 の形」や「1 フレームの数（FW12）」の項目に書いた）。

## 機能の一覧（ビルドに入った物）

ビルドに戻した物（括弧は戻した段かレーン）は次のとおり。

- Scene と描画（P-1。テクスチャと Lit / Toon は R-1）: Scene・GameObject・Component で組んだ 3D の物を描いて動かす
- 物理（P-1。段 K で傾きと転がり）: Rigidbody（重力と速度で動かし、角速度で回す。慣性と重心は Collider の形から作る）・Collider（球・箱・カプセル。摩擦・跳ね返り・転がりの抵抗）・衝突と Trigger のコールバック・接点ごとの押し戻し（物が傾き、転がり、倒れる。積み重ね、Kinematic で押す・運ぶ）・止まった物の眠り。使い方は「物理（剛体）」の節
- 物理の問い合わせ（P-1）: Collider の形にレイを当てる（`Engine::TryRaycast`。最も近い 1 つ）か、形を重ねる（`Engine::OverlapSphere` / `OverlapBox` / `OverlapCapsule`）。画面の点（マウス）からのレイは `Engine::Ray::TryFromScreenPoint`。使い方は「物理の問い合わせ」の節
- テクスチャ（R-1）: Game の `Assets/` の png や jpg を `AssetManager::LoadTexture` で読み、Material に貼って描く。使い方は「資産（Assets）」の節の「テクスチャ」
- モデル（OBJ）（R-1）: Blender などで書き出した `Assets/` の OBJ を、`.mtl` の色とテクスチャごと `AssetManager::LoadModel` で読み、`usemtl` の材質ごとのサブメッシュを、それぞれの Material で描く（形だけを `AssetManager::LoadMesh` で読み、Game が作った Material を付けてもよい）。使い方は「モデル（OBJ）」と「材質（.mtl）と LoadModel」の節
- モデル（PMX）（R-1。読み込みと材質。骨・モーフ・モーション・揺れものは P-2）: MMD の PMX（2.0 と 2.1）を、Toon のシェーダーを渡して `AssetManager::LoadModel` で読み、材質の値（色、両面、テクスチャ、トゥーン、スフィア、輪郭線）を Material に入れる。使い方は「モデル（PMX）」の節
- モデル（glTF）（8 の段の 8f）: Blender などで書き出した glTF 2.0（`.gltf` と `.bin`、`.glb`）を `AssetManager::LoadModel` で読み、材質の値と埋め込みの画像ごと描く（9m2 から、スキン・アニメ・モーフも読む）。使い方は「資産（Assets）」の節の「モデル（glTF）」
- モデル（PMX）の動き（P-2）: 同じ GameObject の `Engine::Animator` で、骨（FK、回転の付与、IK）でスキンし、モーフ（頂点、材質、グループ）で表情を変え、VMD のモーション（`AssetManager::LoadMotion`）で骨と表情を時間に沿って動かし（負の速さで逆にも再生し、`CrossFadeMotion` で 2 本のモーションを混ぜて切り替える）、剛体とジョイントの表で髪やスカートなどの揺れものを Jolt Physics で揺らす。使い方は「モデル（PMX）」の節（骨と表情は、その中の「骨とスキン」、モーションは「モーション（VMD）」）
- 基本形状（2 の段。Scene の MeshRenderer で描くのは P-1）: 立方体、球、カプセル、円柱、平面、トーラスの Mesh を、ファイルを読まずにコードで作る（`Engine/Graphics/MeshPrimitives.h`。半径と高さは Collider と同じ意味）。使い方は「基本形状」の節
- 再配布できない素材（P-1。読むのは `AssetManager`）: `Assets/Private/` に置く（コミットしない）。「資産（Assets）」の節の「再配布できない素材」の項目
- Material の描き方（R-1）: 両面（`Material::SetDoubleSided`）、切り抜き（`Engine::AlphaMode::Cutout`）、半透明（基本色の A を 1 より小さくするか `Engine::AlphaMode::Blend`。不透明の物を描いた後に、物ごとにカメラから遠い順で、後ろの色と混ぜて描く）。`LoadModel` は、テクスチャに透ける画素のある材質を `Engine::AlphaMode::Blend` にする。使い方は「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」
- トゥーン、スフィア、輪郭線（R-1。輪郭線を描く OutlinePass は R-3）: 標準の Toon のシェーダー（`Engine::StandardShader::Toon`）で、MMD の見た目の陰（`Material::SetToonTexture`）とスフィア（`Material::SetSphereTexture`、`Material::SetSphereMode`）を付ける。`Material::SetOutlineEnabled` の Material には、どのシェーダーでも輪郭線を描く。`Material::SetOutlineAveragedNormalsEnabled` で、輪郭線を同じ位置の頂点の法線を平均した向きに押し出し、箱の角や円柱の蓋の縁でも殻が割れないようにする（既定 on。off にすると頂点の法線で押し、MMD と同じになる）。`.mtl` からは読まず、Game のコードで入れる（PMX は材質の値から入る）。使い方は「Material の描き方（両面、切り抜き、半透明）」の節
- 発光（R-1。カメラのブルームでにじむのは R-2 から）: Material ごとの発光の強さとマスク（`Material::SetEmissionStrength`、`Material::SetEmissionMask`）。Lit と Toon で、光と影の後の色に材質の色を足し、カメラのブルームでにじむ（既定は強さ 0 で光らない）。使い方は「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「発光」
- 反射とリム（R-1）: Material ごとの段の付いた反射（スペキュラ。`Material::SetSpecularEnabled`）と N·V のリム（`Material::SetRimEnabled`）。Lit と Toon で、光と影の後の色に、Blinn-Phong の反射を硬い段となだらかな段で切った光と、視線と平行に近い縁の光を足す（既定はどちらも off。PMX は反射色と反射の強さが入る）。使い方は「資産（Assets）」の節の「Material の描き方（両面、切り抜き、半透明）」の「反射」と「リム」
- Game のシェーダー（8 の段の 8h）: Game の `Assets/Shaders/` の .hlsl を標準のシェーダーと同じ規則でビルドし、`AssetManager::LoadShader`（`Engine::ShaderDesc`）で読んで Material に渡して描く。Game の値は `Material::SetCustomParameter`（シェーダーの `g_custom`）で渡し、Lit の光と影の式は `LitPixel.hlsli` で使い回せる。Debug では F5 で標準のシェーダーと一緒に読み直す。使い方は「資産（Assets）」の節の「Game のシェーダー（Assets/Shaders）」
- 光（R-1。`Engine::LightComponent` は P-1）: `Engine::LightComponent` の種類（`Engine::LightType`）で、平行光源 1 つと、点光源とスポット（影なし）を置く（数の上限は無い。9e5a。「たくさんの光（クラスター）」の節）。点光源とスポットは、Lit はランバート、Toon はトゥーンのランプで、光ごとに拡散と段の付いた反射を足す。使い方は「光」の節
- 描く先（R-2）: `Engine::RenderTarget`（裏のバッファの代わりに描く色と深度の的）と、資源の状態を覚えて遷移のバリアをまとめて出す `Engine::ResourceStateTracker`。影の絵と、ポストエフェクトの場面の的・ブルームの段・FXAA の中間の的に使う（9aa から、多重サンプル（MSAA）の的も作れる。`RenderTargetDesc::m_sampleCount`）
- 影（R-2）: 平行光源の影を、カメラから「影の距離」までを段（カスケード）に分けたシャドウマップで付ける。使い方は「影」の節
- ポストエフェクト（R-2）: カメラ（`Engine::CameraComponent`）ごとのブルームと、出口の色（肩のトーンマップと露出、ディザ）と、縁のぎざぎざを和らげる FXAA。ブルームのやわらかい膝と、彩度・粒・ガンマ（既定は off）も。使い方は「ポストエフェクト」の節
- 遮蔽（AO。7 の段の 7c-2）: カメラ（`Engine::CameraComponent`）ごとに、DXR の専用のパイプラインで、物の接する所と隅を暗くする（`SetAmbientOcclusionEnabled`。既定 off。DXR の GPU だけ）。使い方は「遮蔽（AO）」の節
- アンチエイリアス（9 の段の 9aa）: 場面の的の多重サンプル（MSAA。既定 4x。`RenderSystem::SetMsaaSampleCount`、`settings.json` の `graphics.msaa`）と自作の解決で、物の縁と輪郭線のぎざぎざを消す。切り抜きはアルファ・トゥ・カバレッジで、陰の中の硬い境は `fwidth` の幅でつなぐ。使い方は「アンチエイリアス（MSAA）」の節
- 粒（P-3）: `Engine::ParticleEmitter` で出して CPU で動かし、カメラを向く板にして、加算かアルファで描く（`Engine::ParticlePass`。粒ごとの頂点はアップロードのリングから切り出し、1 フレームに 16,384 粒まで）。使い方は「パーティクル」の節
- 空（R-3）: カメラと同じ GameObject に `Engine::SkyComponent` を付けると、背景が、光の向きにそろった太陽のある空（前もって作る大気の表を引く。星と月、遠くの霞もある）になる（`Engine::SkyPass`。全画面の三角形を遠い面に、深度を比べるだけの PSO で描く）。使い方は「空」の節（9e2w の a⑥ で、前の簡易の式を消して、大気の表の空だけにした）
- 体積の雲（9e2w の d。見本）: 空に見える雲を、厚みのある積雲と積乱雲で描ける。既定は off で、内蔵の GPU では 2D の層で描く。影・水の反射・環境の光は 2D の層のままで、体積の雲とは合わない。一緒に、2D の雲が風の向きと逆へ流れていたのを直した（空・影・水の反射）。使い方は README の「体積の雲」の節
- カメラの操作（P-1）: Engine の標準の Component `Engine::SceneViewCameraController` を付けたカメラを、マウスとキーボードで動かす（Release でも動く。T-2。見本の DemoScene の MainCamera には、8 の段の 8c-2b から付けていない。Debug 構成の F と階層のダブルクリックは、Scene の窓の編集用のカメラを寄せる）。使い方は「カメラの操作」の節
- 入力（1 の段。Component の `GetInput()` は P-1）: キーとマウスと、XInput のパッド 4 台（ボタン、スティック、トリガー）を、同じ `Engine::Input` で読む。パッドの使い方は「パッド」の節（Debug 構成では「窓 > 分析 > 入力の様子」に状態が出る。T-1）
- 名前付きの操作（8 の段の 8a）: ゲームの操作を、キーとボタンを直に見ずに `Engine::InputActions` の操作の名前で読む（Component は `GetInputActions()`、Scene の外は `Application::GetInputActions()`）。組で切り替え、割り当てはコードか「次に押された物を割り当てる」で変える。使い方は「入力」の節（Debug 構成では「編集 > プロジェクトの設定」の「入力」に値と割り当てが出る）
- 音（P-1。MP3 などは 8 の段の 8g）: Windows の XAudio2 で、WAV と、Media Foundation で解く MP3・FLAC・M4A・WMA を鳴らす。GameObject に `Engine::AudioSource` を付けて鳴らし、`Engine::AudioListener` で 3D の音にする。使い方は「サウンド」の節（Debug 構成では「編集 > プロジェクトの設定」の「音」で音量を直せる。T-2）
- セーブとロード（8 の段の 8b）: 設定とセーブを、自作の JSON で、利用者のフォルダ（`%LOCALAPPDATA%\DirectX12_Framework\`）に原子的に書いて読む（`GetServices().GetSaveStore()` の `TrySave` と `TryLoad`。前の物は `.bak` に残る）。Engine の設定（窓の大きさと全画面、VSync、MSAA の数、音量、デバッグ表示の言語）は `settings.json` に残り、次の起動で当たる。使い方は「セーブとロード（JSON、設定ファイル、利用者のフォルダ）」の節
- 全画面と DPI（8 の段の 8d）: 枠なしの全画面（F11 と Alt+Enter。`Application::SetFullscreen`）、Per-Monitor V2 の DPI（窓の大きさは物理の画素。Debug の ImGui は拡大率に合わせる）、VSync の実行中の切り替え（`Application::SetVSyncEnabled`。使える PC ではティアリングを許す）、画面の設定の保存（全画面、最大化、ふつうの大きさ、VSync）。「全画面と DPI」の節
- 裏の読み込みとシーンの切り替え（8 の段の 8e）: 次の Scene の資産を `AssetManager::RequestPreload` で裏のスレッドで読み（`PreloadHandle` で進み具合を見る）、`Scene::RequestScene(scene, handle)` で読み終えてから切り替える。画面は標準の Component `Engine::ScreenFade` で黒く覆う。使い方は「裏の読み込みとシーンの切り替え」の節（Debug 構成では、資産の窓の「読み込みを遅くする」で、読み込みの画面を見られる）
- 配る（8 の段の 8i）: `Tools/Package/Package-Release.cmd` で、Release の exe と資産と `NOTICES.txt` と `README.txt` だけの zip を作る（`Assets/Private` と Debug の物は入れない。NOTICES の抜けがあれば止める）。ゲームの名前と版は `Source/Game/GameVersion.h`。使い方は「配る（Tools/Package）」の節
- コルーチン（P-1）: Component のメンバ関数を `Engine::Coroutine` を返す関数にし、`co_await` で秒（時間の倍率あり・なし）、フレームの数、条件、子のコルーチンを待つ（`StartCoroutine` で始め、続きは毎フレームの Update の後に動く）。使い方は「コルーチン」の節
- Tween（P-1）: 値を時間で動かす（`Engine::Tween` は曲線を通した 0〜1 の値を、`Engine::TweenValue` は float・Vector2〜4・Quaternion を補間した値を apply に渡す。コルーチンの関数なので、`co_await` で終わるまで待つか、`StartCoroutine` で並べて動かす。曲線は Penner のイージングの `Engine::Ease`。前の物を止めて始め直す `RestartCoroutine`）。使い方は「Tween」の節
- デバッグ表示の線（P-1。Debug 構成）: Collider の形などを線で描く（`DebugDraw`。`DebugLinePass` が、深度を見ずにいつも手前に描く）
- 描画の確かめの道具（T-1。パスのマーカーは 2 の段から）: 描画のパスを、パスの名前の GPU のマーカーで囲む（RenderDoc の Event Browser に名前が並ぶ）。`Application::RequestScreenshot` で、全部のパスを描いた後の画面を PNG に撮る（DemoScene では F9）。どちらも Release でも働く（スクリーンショットは、全部のパスの後に出力（Release は裏のバッファ、Debug は Game の窓の中身の最後の的。8c-1）を読み戻しのヒープのバッファへ写し、フェンスを待って読む）。使い方は「描画の確かめの道具」の節
- 描画の時間（7 の段の 7d）: Draw の区切り（束、パス、計算のキュー）ごとの CPU の記録の時間と GPU の時間を測り、Debug の「窓 > 分析 > プロファイラー」に出し、終了時に平均をログに出す。使い方は「描画の確かめの道具」の節の「描画の時間」
- 複数スレッドの記録と、計算のキュー・写しのキュー（7 の段の 7d）: パスを 4 本の束のコマンドリストに分けて、影の束をワーカーのスレッドで並べて記録する。レイの影と AO の加速構造は計算のキュー、読み込みの写しは写しのキューに出し、直接のキューが GPU 側で待つ。切り替えは「描画の時間」の見出しのチェック。使い方は「複数スレッドの記録と計算のキュー」の節
- デバッグ表示（T-1。Debug 構成）
  - ImGui の土台: Dear ImGui の窓を出し、画面の端にくっつけて並べられる。ImGui の入力欄を使っている間はゲームにキーを渡さない。ImGui の窓の上で押したマウスと、窓の上で回したホイールもゲームに渡さない（8c-1 からの Game の窓の絵の上は除く）。Game からは `IGame::OnDebugGui` で窓を出す
  - 言語: デバッグ表示の日本語と英語を切り替える（文字はメイリオで出す）。言語の既定は `Source/Main.cpp` の `m_debugLanguage` の 1 行で決め（`settings.json` が無いとき（初回）だけ使う）、実行中はメニューの帯の「窓 > 言語」で切り替える（終了のときに `settings.json` に残り、次の起動はその言語。「セーブとロード」の節）
  - シェーダーの読み直し: 標準のシェーダーの .hlsl を直して F5（か「資産 > シェーダーを読み直す」）を押すと、アプリを止めずに新しいシェーダーで描く。全部をコンパイルでき、C++ と食い違わないときだけ入れ替える（Shader の中身を差し替えて版を進め、古い PSO は GPU が使い終わってから手放して作り直す）。使い方は「シェーダーの読み直し（Debug）」の節
- 2D / UI（T-2）: GameObject に `Engine::UiImage` を付けると、画面に重ねる 2D の四角（テクスチャ × 色）を、アンカーと基準の解像度（`Scene::SetUiCanvasSettings`）で置き、ポストエフェクトの後に描く（`Engine::SpritePass`。光らず、ディザと FXAA も掛からない）。マウスが四角の中かは `UiImage::IsScreenPointInside` で見る。使い方は「2D / UI（画面の画像）」の節
- 文字（T-2）: GameObject に `Engine::UiText` を付けると、画面に重ねる字（日本語を含む）を、UiImage と同じ置き方の四角の中に、行送り、揃え、折り返し、簡単な禁則で並べ、縁取りを付けて描く。字体は Windows のシステムのフォント（`AssetManager::LoadFont`。DirectWrite）で、使う字だけを SDF にしてアトラスに入れる。使い方は「文字」の節
- デバッグ表示の窓（T-2。Debug 構成）
  - 階層とインスペクター: 左に「階層」、右に「インスペクター」の窓を出す。選んだ GameObject の有効、Transform の位置・回転・大きさ、Component の有効と値（Rigidbody の質量、Collider の大きさ、ライトの色など。Component ごとに開閉できる見出しの中に出し、開閉は型（同じ型が複数あれば何番目か）ごとに覚える。ライトの向きは Transform の回転で直す）をその場で変えられる。選んだ物は、Scene の窓（絵が見えていなければ Game の窓）の中の取っ手を左ドラッグして、動かし、回し、大きさを変えられる（移動と回転はワールドかローカルの軸、大きさはローカルの軸。Scene の窓の帯、インスペクターの 1 行か Q / W / E / R で切り替え、物の原点か中心に置ける。「ギズモ（Debug）」の節）。値は保存しない。Debug の窓の「階層とインスペクター」で出す・消す
  - コードとしてコピー: Transform と Component の値を、ソースに貼れる形にしてクリップボードに入れる。使い方は「コードとしてコピー」の節
  - 資産の窓: `AssetManager` が読んだテクスチャ、Mesh、モーション、音、Game のシェーダー（8h）を、持ち主の数とファイルから読んだ回数と一緒に並べる。テクスチャの縮小と、リポジトリの `Assets` からの読み直し、音の試しもできる。裏読みを 1 件ごとに遅くする欄と、裏読みの仕事の数もある（8e）。メニューの帯の「窓 > 資産の窓」で出す。使い方は「資産の窓（Debug）」の節
- Debug の画面（8 の段の 8c-1。Debug 構成）: 場面を真ん中の Game の窓（`Engine::GameViewPanel`）に出し、階層・インスペクター・「ゲームのデバッグ」・ログ・資産・プロジェクト・途中の的の窓をその周りにドッキングして並べる（4 列（既定）・従来・縦長・横長の配置を右上の一覧で選べる。9l と配置の頼み 2026-11-25。窓は題名の帯で動かし、タブにまとめ、浮かせられる）。Game の窓の絵の上のマウスとキーはゲームへ（Scene 層と Game は画面の大きさを `GetServices().GetViewport()` で読む）。ログの窓（`Engine::LogPanel`。Info・Warn・Error の最後の 1,000 行。行を選んでコピーできる）。画面の一番上の帯の再生・停止・一時停止・1 フレーム進める（8 の段の 8c-2b。起動は停止で始まる）。道具の帯とアイコン（8 の段の 8c-2c。Scene の窓の手・移動・回転・拡大と格子、Game の窓の Stats と音を消す、階層とログの印）。プロジェクトの窓（8 の段の 8c-3。リポジトリの Assets と EngineAssets と利用者のフォルダの木、選んだファイルの詳細、試しに読む、文字の下見、場面の切り替え。「プロジェクトの窓（Debug）」の節）。使い方は「Debug の画面」の節。メニューの帯（エンジン化の E0b）: 画面の一番上（再生の帯の上）に、ファイル（Scene の開く・保存、利用者のフォルダを開く、設定を保存、終わる）・編集（プロジェクトの設定）・資産（シェーダーを読み直す）・窓（Engine の窓と Game が足す窓の出し入れ、分析（プロファイラー、入力の様子）、描画（光）、配置、言語）・ヘルプ（この版について、README を開く）を出す。項目は `Engine::EditorMenu` の登録の口で足す（Engine の窓は Application、Game の窓と道具は `IGame::OnInitialize` で `GetDebugImGuiSystem().GetEditorMenu().AddItem`。項目のあるメニューだけが帯に出る）。窓の出し入れは、前の「デバッグ」の窓のチェックから、このメニューに移した。前の「デバッグ」の窓の見出し（入力、パッド、音、時間、保存、シェーダー、画面、描画、点光源とスポット、描画の時間、撮影）も、Engine の物は「編集 > プロジェクトの設定」（入力・音・時間・画面・品質）、「窓 > 分析 > プロファイラー」（FPS と描画の時間）、「窓 > 分析 > 入力の様子」（パッド）、「窓 > 描画 > 光」（点光源とスポット）、「ファイル」（利用者のフォルダを開く、設定を保存）、「資産」（シェーダーを読み直す）へ移し、窓は Game の物だけの「ゲームのデバッグ」にした（撮影の見出しは消し、撮影用の Scene の説明は Game の窓に重ねる。配置の頼み 2026-11-25）

- 線形の色と HDR（9 の段の 9e1a）: 色の計算を線形の値にし、場面はいつも場面の的（線形の HDR）に描いて、露出・出口の曲線（切るだけ・肩・S 字）・sRGB への直しを合成の 1 か所で行う。色のテクスチャは sRGB の形式で読む。Toon は見た目の色で計算する島。Debug の途中の的の窓（「描画の確かめの道具」の節の「途中の的の窓（Debug）」）。使い方は「色の扱い（線形の色と HDR）」の節
- PBR と法線マップ（9 の段の 9e1b）: 標準のシェーダーに金属と粗さの PBR（`Engine::StandardShader::Pbr`）を足し、Material に PBR の欄（金属、粗さ、法線マップ、金属と粗さ・遮蔽・発光のテクスチャ、発光の色、光を当てない印）を足した。法線マップは接ベクトルを頂点に持たず、画面の導関数から作る。glTF の材質の PBR の値と テクスチャと `KHR_materials_unlit`・`KHR_materials_emissive_strength` も読む。Debug の Game と Scene の窓の上の帯の「表示」で、材質の値（法線、粗さ、金属など）を色で見られる。使い方は「PBR（金属と粗さ）と法線マップ」の節
- 空から作る環境の光（9 の段の 9e1c）: 空（`Engine::SkyComponent`）の式を計算シェーダーで評価して、鏡面のキューブマップ（ミップ = 粗さ）と拡散の球面調和（9 係数）を作り、Pbr の拡散と鏡面と、Lit の拡散に当てる（IBL。既定は off で、`SkyComponent::SetEnvironmentLightingEnabled(true)` で on。on なら、LightComponent の環境光の色の代わりに、空の向きごとの明るさを受ける）。作り直すのは、空の値のうち環境の光に効く物（大気の厚さ、色味、地面の色、露出と、太陽の向き）が変わったフレームだけ。Debug の途中の的の窓で、キューブマップの面とミップ、球面調和の係数を見られる。使い方は「空から作る環境の光（IBL）」の節
- 撮影用の Scene と、Game の窓の撮る大きさと最大表示（Debug 構成）: 技術ごとの絵を撮る Scene を 12 個足した（段 K で物理の Scene を足して 13 個）（`Source/Game/Photo/`。プロジェクトの窓の「場面」から選ぶ。見せ方の切り替えは数字のキー 1〜4、カメラの置き場所は C。説明と状態は Game の窓の絵の左上に重ねる（帯の「説明」で消せる。F9 の写真には写らない）。「撮影用の Scene」の節）。Game の窓の上の帯に、F9 の PNG の大きさを決める「撮る大きさ」（1280 × 720 / 1920 × 1080）、Game の絵だけを窓の全体に出す最大表示（Shift + Space）、再生に入ったときの出し方の選び（前に出す / 最大表示 / そのまま。`imgui.ini` に残る）、帯も隠すの印を足した（「Debug の画面」の節の「撮る大きさ」と「最大表示」）
- 計算の土台と Game の計算シェーダー（9 の段の 9e4a）: GPU が書けるバッファ（`Engine::GpuBuffer`。構造化と生、SRV と UAV の枡、フレームの中の写し）、UAV のバリア（`ResourceStateTracker::UnorderedAccessBarrier`）、標準の計算のルートシグネチャ（b0 の FrameCB、b11 の CS ごとの定数、b12 の資源の番号 16 個）と計算の PSO（`ComputeShader`、`PipelineStateCache::FindOrCreateCompute`）、パスから計算を流す口（`RenderContext::BindComputePipeline` など）、待たない読み戻し（`GpuReadback`）を足した。Game は D3D12 の型を見ずに、`GetServices().GetGpuCompute()` でバッファを作り、Update で「写す・流す・読み戻す」の頼みを積み、Engine が描画の前の束で記録する（`Assets/Shaders/*CS.hlsl` を `AssetManager::LoadComputeShader` で読む。F5 の読み直しにも入る）。DemoScene の H で、熱の広がりを計算で進めて色で描く板を出し入れし、起動の後に GPU の計算の自己確かめが走る。「計算の土台（GpuBuffer、計算のルートシグネチャ、読み戻し）」と「Game の計算シェーダー（Assets/Shaders の *CS.hlsl、GpuCompute）」の節
- 地形（9 の段の 9e2n。途中）: 高さの格子（`Engine::TerrainHeightField`）を、32 枡（選べる）の塊ごとの 4 段の LOD の Mesh にして、GameObject に付けた `Engine::TerrainComponent` で描く。高さ・法線・レイの問い合わせにも答える。材質は Material 1 つで、標準の Terrain のシェーダーにすると、表面を 8 つまでの層（層ごとに絵 3 枚。重みの大きい 4 層を、高さで混ぜる。崖の層は三平面）で塗り分けられる。層の重みと重ね表示（値を読むための色）は、1 枡 1 画素の絵（`Engine::TerrainSurfaceMaps`）で持ち、後から四角の範囲を書き換えられる（変わった所だけを、待たずに GPU へ写す）。濡れと雪の値（0〜1。地形の全体に 1 つ）も受ける。川の線（`Engine::RiverPath`）に沿って、高さを彫れる（`Engine::TryCarveTerrainRivers`。川床、岸、淵、滝。水面はまだ描かない）。歩ける範囲の層（`Engine::TerrainValueLayer`）を置いて、ワールドの位置で読める。使い方は「地形」の節
- 木と草の手続きの形と、草木の描画（9 の段の 9e2n。途中）: 木の型（`Engine::TreeType`。つまみ 85 個（試作の 78 個と、幹の根元から地面を這う根の 7 個 `root.*`。根は既定 0 本で、`Engine::TreeGenerateOptions::m_groundHeight` に木のローカルの (x, z) から地面の高さを返す関数を渡すと、その高さに沿わせる。形は木ごとに作るので、同じ形を別の場所へ使い回すと根が浮く）。`Assets/Trees` の JSON を `Engine::TryReadTreeTypeJson` で読む）と種から、幹・枝・葉・花の形を LOD 3 段で作る `Engine::GenerateTree` と、草の株の形 `Engine::TryGenerateGrassClump`（どちらも CPU の形だけで、まだ描かない）。手続きの岩の形 `Engine::TryGenerateRockGeometry`（凹凸と割れ面と平らな底。LOD 3 段。9e2n の続きの岩 R1。「地形」の節の「手続きの岩の形」）。草木のインスタンスの表 `Engine::VegetationInstanceTable` と、決まり（密度、傾き、高さ、水際からの距離、群れ）で地形の上に散らす `Engine::TryScatterVegetation`（「地形」の節の「決まりで草木を散らす」）。型の一覧と型ごとの表を持つ `Engine::VegetationComponent` は、Mesh の型（石、低木など。変種と LOD の段つき）を、視点ごとに GPU の計算シェーダーでカリングして `ExecuteIndirect` で描く（「地形」の節の「草木を描く」。影を落とすこと、風、手続きの木の型は後で足す）
- 日本語入力、ログのファイル、UI の入れ子と 9 スライス（9 の段の 9e4b）: ゲームの窓から IME を外し、Debug の ImGui の字の入力の欄を使っている間だけ結び付ける（日本語入力が on のままでも、ゲームのキーが届く。「入力」の節の「日本語入力」）。利用者のフォルダに `log.txt`（前の回は `log.old.txt`）を書く（頭の行と起動のときの機器の情報、Warn と Error。落ちたときの 1 行。ホームのフォルダ（`%USERPROFILE%`）のパスは置き換え、利用者の名前を残さない。「ログのファイル（log.txt）」の節）。UiImage と UiText は、Transform の親の UI の四角の中に置け（回転と大きさを受け継ぎ、グループの透明度が子孫に掛かる）、UiImage は 9 スライスで描ける（「2D / UI（画面の画像）」の節。DemoScene の U キーの見本）
- たくさんの光（光のクラスター。9 の段の 9e5a）: 点光源とスポットの 16 個の上限を外した。場面に置く数に上限は無く、1 つの視点で使うのは 4,096 個まで。視点ごとに、視錐台の外の光と遠くの小さい光を外し、視錐台を横 24 × 縦 14 × 奥 24 の箱に切って、箱ごとの「届く光の番号の列」を CPU で作り、Lit・Toon・Pbr のピクセルシェーダーが、画素の箱の列の光だけを回す（絵は、全部の光を回したときとビットまで同じ。見えている光が 2 個以下の視点は、箱を作らずに全部回す）。光の値は、定数の配列ではなく、UploadRing に並べた記録を生の SRV で読む。光のループの中では画面の微分を使わない形にした（トゥーンのランプと段の付いた反射の縁の幅を、隣の画素の値との差で出す。点の光が当たっている段の縁で、1 枚に 8〜68 画素が 8 ビットの 1 段だけ変わった）。Game と Scene の窓の「表示」の一覧に、光の数を色で見る表示。「デバッグ」の窓に、視点ごとの数。DemoScene の I で、小さな色の点光源 1,024 個の見本を出す。「たくさんの光（クラスター）」の節
- 自動の露出と夜の青み（9 の段の 9e5c）: カメラ（`Engine::CameraComponent`）の自動の露出（場面の明るさを計算シェーダーで測り、露出の倍率をゆっくり合わせる）と、夜の青み（暗い所ほど色を薄くして青みへ寄せる）。既定は off（「自動の露出と夜の青み」の節）
- 物の多い場面（データ指向の作り直し。9 の段と並べた DOD-1）: 描く要求の物の表（ワールド行列を 1 フレームに 1 回だけリングに書き、パスは番号を置く）、レイの場面の集めを鍵のハッシュの表に（要求の数の 2 乗をやめた）、Component の毎フレームの関数を上書きした型の物だけの列で呼ぶ、フレームの区切りを予約のある物だけに、Debug の階層の窓を見える行だけに。使い方と数は「物の多い場面（データ指向の作り直し）」の節
- 性能と描画の回帰テスト（Backlog の 11）: 環境変数 `FW12_REGRESSION_CASE`（組のファイル）と `FW12_REGRESSION_OUT` で、決まった場面を固定の刻み・決まった大きさで走らせ、ウォームアップの後の計測のフレームごとの時間（`frames.csv`）と環境と起動の値（`run.json`）を書き、計測の後に決まったフレームを撮って終わる（`Engine::RegressionRun`。全構成）。使い方は「描画の確かめの道具」の節の「性能と描画の回帰テスト」
- PSO のディスクのキャッシュと事前生成（Backlog の 12）: 使った PSO を `ID3D12PipelineLibrary` で利用者のフォルダの `PipelineCache.bin` に残して次の起動で読み、場面の的の頻出の PSO（両面・透明・粒）を裏のスレッドで作る。ドライバーのキャッシュが冷えた新しい exe の起動で、PSO を作る合計が約 2.4 秒から約 0.08 秒になった。使い方は「PSO のディスクのキャッシュと事前生成」の節
- 画像の変換の置き場（Backlog の 18）: 画像を WIC で解いてミップを作った結果を、利用者のフォルダの `Cache/Texture` に置き、次からそこを読む（glTF・VRM の埋め込みの画像も）。手元の 4096×4096 の画像 23 本で、変換の合計が約 12.0 秒から約 2.1 秒に、VRM と FBX の人物の場面で、起動から最初のフレームまでが約 2.8 秒から約 1.75 秒になった。使い方は「画像の変換の置き場」の節
- 体積の火（撮影用の Scene の桜とたき火のために作った Engine の部品）: GPU で 3D の流体（64 × 96 × 64 マス、1 マス 2.5 cm）を解き、半分の解像度のレイマーチで温度から光る色（黒体の色の表）と煙を描く `Engine::FireVolumeComponent`。燃料は薪（カプセル）の表から出し、薪は流れの障害物にもなる。熱を読み戻して明かりに使い、流れに沿って舞う GPU の火の粉も描く（「体積の火」の節）

## まだビルドに入れていない物

まだビルドに入れていない物は次のとおり。

- 残り（アセットの管理の続きなど）は、GameDevHub の `Projects/DirectX12_Framework/architecture-graphics.md` の AssetManager の項目のとおりに作る

## エンジン化の E1

エンジン化（FW12 を Unity のように使えるエンジンにする。全体の計画は手元の LT12 `plan_future/final_engine_editor.md`）の E1 では、Component の値を型ごとの欄の表（`Describe`）に並べ、インスペクターとコードとしてコピーを表から作る形にし、Engine の 15 個と Game の 10 個の Component を移した（「Component の欄の表（リフレクション。エンジン化の E1）」の節）。見た目は、表の欄が `OnDebugGui` の残りより先に出ること、色とアルファが別の欄だった色（粒の始めと終わりの色、UiImage と UiText の色）がアルファも持つ 1 つの色の欄になること、UiText の文と、UiImage と UiText の層と層の中の順を直せるようになったことのほかは変わらない（粒の最大の数は、出すが直さない）。表は、エンジン化の E2（Scene のファイル）で保存と読み込みに使う。

## エンジン化の E2 と E3

E2 では、場面とプレハブをファイルに保存して読む形にした（「Scene のファイル（エンジン化の E2）」の節）。E3 では、エディターで物を作る・消す・複製する・名前を変える・写して貼る・親と並びを替える操作、Component を足す・外す・並べ替える操作、階層の複数選びと、それらとインスペクターの値の元に戻す・やり直す（Ctrl+Z / Ctrl+Y）を足した（「エディターの操作（エンジン化の E3）」の節）。

## エディターを Esc で閉じない（2026-12-01。レーン X）

見本の Esc も、ゲームの終わる頼みも、同じ `Application::RequestQuit` でエディターを閉じていた。停止（編集）の間の Esc でも閉じ、保存していない変更の確かめも通らなかった。エディターのある構成では、`Application::RequestQuit` はアプリを閉じずに、再生を止めて編集に戻る頼みにした（判断は `Engine::GameQuitRequest`。フレームの終わりに 1 回だけ見て、停止と一時停止の間の頼みは捨てる）。メニューの「終わる」と回帰テストの終わりは Engine の中だけの口で今までどおり閉じ、見本は Esc を Release だけで読む。

## 操作の割り当ての保存と決まり（2026-12-02。レーン X。K の ①）

ゲームごとに作っていた、割り当ての保存を、Engine に足した（`InputBindingRules`・`InputBindingStore`。README の「割り当ての保存と決まり」の節）。ファイルの名前・形式・版 1 は、今の Game00 と同じ。パッドなどを書かない所と、使えない操作だけを既定に戻す所も同じにした。違うのは、登録の無い操作の記録を書き戻す所と、使えない値を捨てたときに、本体を `.broken` に退かす所。オプションを開く操作（替えられる。既定は Esc）の守りは、読んだ後と書く前に調べる。`Input`・`InputActions`・`SaveStore` と見本は変えていない。割り当てを替える手順の部品と、ゲームへの取り込みは、まだ無い。

## 操作の割り当てを替える手順（2026-12-02。レーン X。K の ②）

キーの割り当ての画面で要る、次に押した物を割り当てる・断って戻す・消す手順を、`Engine::InputRebinder` として足した（README の「割り当てを替える手順」の節）。今の `InputActions::ListenForNextBinding` を使い、`Input`・`InputActions` と K の ① のファイルは変えていない。押した物は先に割り当てへ入るので、画面の `Update` が動かない間（⏸ など）は、断る物が入ったままになる。待ちには、だれの物かの印が無いので、エディターの窓などの別の待ちと見分けられない場合もある（README に書いた）。今の Game00 と違い、`Update` が調べる前にやめたときは、断らない物でも前に戻す。画面と、ゲームへの取り込みは、まだ無い。見本でも使っていない。

## しぶきが地面や木に隠れない件（2026-12-01。レーン R）

Game01 で、水しぶきが地面や木に遮られても見えた。柔らかい縁の種類（霧・密なしぶき・泡の輪）を描く `GpuParticlePS` に行列の並びの指定が無く、転置した行列で、深度から面の位置を戻していた。面までの距離が、ほとんどカメラとワールドの原点の距離になるので、原点から遠い所では隠れるはずの粒が見え、原点の近くでは見えるはずの粒が消えた。`#pragma pack_matrix(row_major)` を足し、粒の側の距離も、板の真ん中でなく画素ごとに出す形にした。泡の輪の縁の幅は、0.6 m から 0.1 m にした（ユーザーの答え。絵では 2 つの差を見分けられず、0.1 m の方が良いとは確かめていない。計算では、浅い所ほど 0.1 m の方が濃く残る）。霧と密なしぶきは 0.6 m のまま（ユーザーの答え）。箱のようなとがった角の前や、水の下の面の境目では、密なしぶきに筋が見えることがある。内蔵の GPU は 2 回目の描画を使わないので、この不具合は出ていなかった。

## 水しぶきを川幅いっぱいに出す（2026-12-02。レーン R。r1）

ユーザーから、Game01 でも FW12 の見本の滝でも、水しぶきが川幅の真ん中にしか出ないと指摘があった。出どころが 1 点で、その周りに少し散らすだけだったため。
`WaterSpraySource` に線の半分（`m_halfLine`）と奥行きの半分（`m_halfDepth`）を足し、粒ごとに線の上と奥行きの中から一様に出す所を選ぶ形にした（どちらも 0 なら今までの点）。
点の出どころは、足した乱数を使わないので、今までの点の絵は変わらない見込み。奥行きは、Game が流れや水面の傾きに合わせて向きを決めて渡す（Game01 のレーン F とそろえた）。

- 長い線では、真ん中までの距離で比べると、端が近いのに外れたり、急に出たり消えたりする。出す距離と近い順は、線への最短の距離で比べるようにした。
- 線か奥行きのある出どころは、境目の手前で毎秒の数をなめらかに 0 にした（点は今までどおり。境目の近くの点の絵を変えないため）。
- 出どころの上限を 32 → 64 にした。Game01 の川では、立つ所によって、60 m の中に 40 本を超える線が要る見込み（レーン F の数え直し。焼いた値からの推測）。
  出どころ 1 つの定数が 48 → 80 バイトになり、64 個で 6,224 バイトになって、計算の定数の上限 4,096 バイトを超えた。上限を 8,192 バイトにした
  （FW12-GPU-001 の数字。ユーザーの答え）。リングから取るのは実際の大きさだけなので、ほかの計算が使う量は変わらない。
- 見本の滝は、幕が水面に当たる線に沿って、川幅いっぱいの線で出すようにした。前は、滝と淵の間の 1 点だった。

## 高い所から落ちた水ほど、しぶきを多くする（2026-12-03。レーン R）

ユーザーから「より高いところから落ちた水だと白（しぶき）が多いみたいなのは出来ますか」と問いがあった。落差から、層ごとの 1 m あたりの数に掛ける値と、
上へ飛ばす速さを決める関数 `ComputeFallSprayScale` を足した。基準の落差はユーザーの答え（0.5 m。見本の小川の 0.9 m の滝が今より白くなる）。

- 落ちる速さは √(2 g h) で増え、落ちた水が持ってくる勢いは落差に比べて増えるので、高さの倍率 H は落差に比べる形にした。細かい霧ほど高さで多く増やした
  （霧 H、密なしぶき H^0.75、しずく H^0.5、泡の輪 H^0.25）。上へ飛ばす速さは、着く速さの 0.7 倍にした（見本の 0.9 m で約 2.9 m/秒。前の決まった 3.0 とほぼ同じ）。
- 水の量（幅 1 m あたり）は、今までどおり 0〜1 の強さで渡す形にし、落差の分は 1 m あたりの数の方に掛けた（強さの 0〜1 の決まりを変えない。Game01 のレーン F に知らせた）。
- 上限は、重さと粒の数の上限のため 4 倍で止めた（落差 2 m から上）。仮の値で、内蔵の GPU の重さを測って決める。

## 再生と閉じる時の Material の資産（2026-12-04。レーン X。E2 の Material の戻し）

▷ □ で場面は戻っていたが、Material の資産は戻らず、再生中の値が普通の保存でファイルに書かれることがあった。終わるときと場面を切り替えるときも、Material だけの変更は確かめなかった。

- Material の自由な値（`g_custom`）を、保存する編集の値（`SetCustomParameter`）と、部品が描く間だけ書く値（`MaterialRuntimeWriter`）に分けた。地形と熱の格子の見本は、描く間だけの値で書く（N5。README の「Game のシェーダー」と地形の節）。
- ▷ で資産ごとの編集の値を覚え、□ で戻して比べる。戻せなかった物は「ファイル > Material の確かめ」の窓で値を選ぶまで、使う場面を保存できない。再生の間に外でファイルが変わったときは、▷ の前に編集が無ければ外の値を使い、編集があれば両方残して選ぶ（R1〜R5）。
- 終わるときは、ファイルと違う Material も確かめ、「保存して終わる」は Material → 場面の順に書いて、全部書けたときだけ終わる。再生中の「保存して終わる」も、止めて戻してから書く（R6・R7）。普通の保存の順番（場面 → Material）は変えていない。
- 限界: 部品が読み込みで値を書く Material では、編集していなくても終わるときに確かめが出ることがある（起きるかは試していない）。途中で書けない物があったとき、先に書けた物は戻さない。□ の後・保存の前に外で変わったファイルは見ない。

## 消した物を元に戻すと階層の一番下に出る件（2026-12-04。レーン L）

ユーザーから「Scene の物を消した後に Ctrl+Z で元に戻すと、Hierarchy の元の位置ではなく一番下に出る」と頼みがあった。根（親の無い物）には並びの番号が無く、
階層の窓の根の順が作られた順（`Scene::GetObjects`）そのものだったため、作り直した物が最後に入っていた（子は前から元の位置に戻っていた）。

- Scene に根の並び（`Scene::GetRootObjects`）を持たせた。作った物と親から外した物は最後に入り、親を持った物と放した物は外れる。
  `Transform::GetSiblingIndex` / `SetSiblingIndex` は、親が無ければ根の並びの番号を使う。作られた順（更新・破棄・反映の順）は変えない。
- 階層の窓と Scene のファイルの根は、根の並びの順で出す・書く。ファイルの形は変わらない。
- これで、消す・プレハブを外す・親を替えるの元に戻すと、根の物も元の位置に戻る。根の物の複製は、一番下でなく元のすぐ後に出る（子と同じ）。
- 根どうしを引っ張って並べ替えることは、今回は入れなかった（ユーザーの答え）。
- 確かめ: Tests12 の組 editor-order（根と子の「消す → 元に戻す → やり直す → 元に戻す」、複製、親を替える、根の番号、保存の順）。
