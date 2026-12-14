# DirectX12 エンジン

使用技術: C++ / DirectX12 / HLSL / DXR

![窓から日の差す教室。机と椅子にブラインドの影が落ち、天井の照明が光り、奥に黒板がある場面](https://ippeiyamaki.github.io/images/work01/classroom.jpg)

C++20 と DirectX12 で作った自作のゲームエンジンです。自作の DirectX11 フレームワークを元に描画の層を Direct3D 12 で作り直し、ゲームを作るためのエディターと Component の仕組み、DXR のレイトレーシング、PBR、FBX と VRM のキャラクター、地形と GPU の草木、大気と水と天気、剛体物理などを作りました。

## 概要

| 項目 | 内容 |
|---|---|
| 制作期間 | 2026年4月〜 |
| 担当 | 全体（設計、描画、レイトレーシング、エディター） |
| 開発環境 | C++20、Direct3D 12、HLSL（シェーダーモデル 6.6、DXC）、Visual Studio 2026 |
| ライブラリ | Dear ImGui（エディターの窓）、Jolt Physics（PMX の揺れものの計算）、DirectX-Headers（d3dx12） |

## 全体の形

### DirectX11 版からの作り直し

自作の DirectX11 フレームワークを元に、ゲームのコードが使う Scene の層（Scene・GameObject・Component）はそのままにして、その下の描画の層を Direct3D 12 で作り直しました。そのうえで、DirectX12 で使えるようになるレイトレーシング、メッシュシェーダー、Bindless、複数のキューを使う形を足しています。

- Direct3D 12 の型はエンジンの描画まわりだけで使い、ゲームのコードには出さない
- 作り直しの途中で、DirectX11 版と同じ場面を同じフレームで撮って比べ、物が欠ける・色が違うなどの違いが無いことを確かめた
- Debug と Development 構成ではエディターの窓の中に、Release 構成では画面に直接ゲームを描く

### Debug・Development・Release

開発の段階に合わせて、3 つのビルド構成を使い分けています。

- Debug: 最適化なし。エディター、アサート、D3D12 のデバッグレイヤーが入る
- Development: 最適化を掛けたまま、エディターとアサートを使える。デバッグレイヤーは要るときだけ入れる
- Release: エディターとアサートを外し、リンク時の最適化を掛ける配布用の構成
- Debug と Development では、エンジンを Engine.dll、ゲームのコードを Game.dll に分け、exe が読む。Release は静的にリンクした 1 つの exe にする
- Engine.dll が外に出す関数の一覧（.def）は、自作の Python の道具で作る

### 描画のパスの流れ

描画は、役目ごとに分けたパスを決まった順に並べて行います。レイトレーシングを使うときは、パスの前に計算のキューで加速構造を作ります。

- 計算のキュー: 骨で動くモデルの位置を計算シェーダーで出し、BLAS と TLAS を作る（レイの影、AO、パストレースを使うときだけ）
- ShadowPass: カスケードシャドウマップを描く
- PunctualShadowPass: 点光源とスポットの影の絵を描く
- SceneTargetPass: 16 ビットの浮動小数で MSAA の場面のレンダーターゲットに切り替える
- WetnessFlowPass: 濡れた面を伝う水の流れを、計算シェーダーで進める
- OpaquePass: 不透明の物を描く
- HiZPass: 不透明の物の深度から、深度の山（Hi-Z）を作る
- OpaqueLatePass: 遮蔽カリングの 2 段目。深度の山で試し、新しく見えた不透明の物を描く
- VegetationPass: 計算シェーダーで選んだ草木を描く
- SkyPass: 何も描かれていない画素に、大気の表から空を描く
- OutlinePass: 輪郭線を描く
- AtmospherePass: 場面に霞を掛ける
- WaterPass: 水面を描く
- TransparentPass: 半透明の物を、カメラから遠い順に描く
- ParticlePass: 粒を描く
- AmbientOcclusionPass: DXR で AO を求めて、場面の色に掛ける（使うカメラだけ）
- FireVolumePass、WeatherParticlePass、WaterfallParticlePass、GpuParticlePass: 体積の火、雨と雪、滝のしぶき、GPU の粒を描く
- PathTracePass: パストレースの視点だけ、溜めた平均の絵を後の合成に渡す（Debug と Development 構成）
- PostEffectPass: MSAA を 1 サンプルに解決し、ブルーム、露出とトーンマップ、ディザ、FXAA を掛け、sRGB に直して画面に出す
- SpritePass: 画面の UI と文字を描く
- エディターのパス: 線、クリック選択、選んだ物の縁、エディターの窓を描く（Debug と Development 構成）

![エディターのレンダーターゲットの窓で、場面の深度（SceneDepth）を白黒で表示したもの](https://ippeiyamaki.github.io/images/work01/targets-depth.jpg)

*レンダーターゲットの窓で、描画の途中の場面の深度（SceneDepth）を見たところ*

![同じ窓で、ブルームのレンダーターゲット（BloomLevel0）の明るい所だけを表示したもの](https://ippeiyamaki.github.io/images/work01/targets-bloom.jpg)

*同じ窓で、ブルームのレンダーターゲット（BloomLevel0）を見たところ*

## エンジンの仕組み

### Scene・GameObject・Component

GameObject に Component を付けて場面を組み立てます。場面はコードからも、Scene のファイルからも作れます。DirectX11 版の形を引き継ぎ、物の多い場面でも速く回るように作り直しました。

- Component は OnStart、FixedUpdate、Update、LateUpdate などを持つ
- コールバックを持つかどうかをコンパイル時に判定し、要らない呼び出しを省く
- 物の情報を 1 つの表に集めたデータ指向の形にした

### Component のリフレクション

C++ には実行時に型の中身を見る仕組みが無いので、Component の欄を表にして登録する仕組みを作りました。1 つの表から、インスペクターの表示、「コードとしてコピー」、Scene とプレハブのファイルの保存と読み込みを作ります。

- .cpp に登録のマクロを 1 行書くと、起動時に型が登録される
- 欄はセッター経由、ラムダ、メンバの直接のどれでも書ける
- 値の型: bool、整数、float、Vector2〜4、Quaternion、enum、文字列、構造体、optional、vector、資産の参照、物の参照
- エンジンの Component とゲームの Component を同じ形で登録する

### 傾いて転がる剛体物理

ゲームの物理は自分で作っています。物が回転し、傾いて転がり、積み重なります。

- 形: 球、箱、カプセル。固定ステップで進める
- 慣性を形から計算する。複数の形は体積で質量を分け、重心の指定は平行軸の定理で扱う
- 箱どうしは分離軸（面 6 軸と辺 9 軸）で判定し、Sutherland-Hodgman で切り取って接点を最大 4 点求める
- 逐次インパルスとウォームスタートで解き、摩擦と転がり抵抗を入れる

![坂の上で、箱と円柱と球が倒れ始めた場面](https://ippeiyamaki.github.io/images/work01/physics-topple.jpg)

*坂の上で倒れ始める*

![倒れた円柱と球が、坂を転がり落ちていく場面](https://ippeiyamaki.github.io/images/work01/physics-roll.jpg)

*傾いたまま坂を転がり落ちる*

### UI の入れ子と 9 スライス

画面の UI を、アンカー、ピボット、基準の解像度で置きます。

- 親をたどる入れ子。親の回転、倍率、グループの透明度が子に効く
- 9 スライス: 角を伸ばさず最大 9 枚に分けて描く。枠の倍率、中央の省略、UV の反転に対応

![基準の解像度 1920 × 1080 で置いた UI。体力の帯、地図、字の板、ボタンが画面の角と端に並ぶ](https://ippeiyamaki.github.io/images/work01/ui-anchor-1080.jpg)

*基準の解像度 1920 × 1080*

![同じ UI を基準の解像度 1280 × 720 にした場面。部品は大きくなるが、角に付いた板は角に残る](https://ippeiyamaki.github.io/images/work01/ui-anchor-720.jpg)

*基準の解像度 1280 × 720。角に付いた板は角に残る*

![親の板の中に、子の板とボタンが入った入れ子の UI](https://ippeiyamaki.github.io/images/work01/ui-nest.jpg)

*入れ子の親の板と、中の子の板とボタン*

![親の板を回した場面。子の板とボタンも一緒に傾いている](https://ippeiyamaki.github.io/images/work01/ui-nest-rotate.jpg)

*親を回すと、子も一緒に回る*

![9 スライスの枠を小さい倍率で描いた板が並ぶ。角は細く丸い](https://ippeiyamaki.github.io/images/work01/ui-9slice-small.jpg)

*9 スライス、枠の倍率が小さいとき*

![同じ板を大きい倍率で描いた場面。枠が太くなっても角の丸みは伸びない](https://ippeiyamaki.github.io/images/work01/ui-9slice-large.jpg)

*枠の倍率が大きいとき。板の大きさが違っても角は伸びない*

## エディター

### エディター

Debug と Development 構成では、Dear ImGui を使ったエディターの窓から、場面を見て、その場で直せます。

- Game の窓: 場面を専用のレンダーターゲットに描き、その絵を窓の中に出す
- Scene の窓: 編集用のカメラから見た場面を、同じ光と描き方でもう一度描く
- 階層、インスペクター、資産、プロジェクト、ログ、レンダーターゲットの窓
- 分析と設定の窓: プロファイラー、入力の様子、光、濡れ、VRAM、フレームの流れ、プロジェクトの設定（入力、音、時間、画面、品質）
- 窓の配置: 4 列（既定）、従来、縦長、横長の 4 種から選ぶ。4 列では Game と Scene の窓が両方 16:9 になる幅を計算する
- 再生、停止、一時停止、1 フレーム送り。停止すると、再生を始めたときの場面に戻す
- 描画の確かめ: 描画の途中のレンダーターゲット（影、深度、AO、ブルームなど）を切り替えて見る窓と、材質の値を色で見る表示
- シェーダーの読み直し: F5 で描画のシェーダーと読み込んだ計算シェーダーをコンパイルし、全部通って C++ の側と食い違わないときだけ入れ替える。古い PSO は GPU が使い終わってから手放す
- パスごとの GPU のマーカー、デバッグレイヤーの文をログに出す仕組み、デバイスが落ちたときの DRED の記録

![Scene、Game、Hierarchy、Project、Game debug、Inspector の窓を 4 列に並べたエディター。Scene の窓では選んだ輪に縁とギズモが出ている](https://ippeiyamaki.github.io/images/work01/editor.jpg)

*4 列の配置のエディター。Scene の窓で選んだ物に縁が付く*

### Scene のファイル、プレハブ、元に戻す

エディターで組んだ場面を JSON のファイルに保存して読み、組んだ物をプレハブにして何度も置けるようにしました。編集の操作は元に戻せます。

- 物ごとに 64 ビットの ID を持ち、Component の値はリフレクションの表で書く
- 登録の無い型の Component は、元の JSON のまま残し、次の保存で消さない
- 新規、開く、保存（Ctrl+S）、最近の Scene。再生を止めると、再生を始めたときのファイルの写しから作り直す
- プレハブ: 置いた物の差分は欄 1 つ単位で残す。プロジェクトの窓から引っ張って置ける
- Material の資産をエディターで直して保存できる。保存していない変更があれば、終わるときと場面を切り替えるときに確かめる
- 物を作る、消す、複製、名前替え、写して貼る、親と並びの替え、Component の追加と削除と並べ替え。階層で複数選べる
- Ctrl+Z と Ctrl+Y で、100 回まで戻してやり直せる

### Scene の窓のクリック選択

Scene の窓で物をクリックすると、その物を選べます。GPU に物の番号を描いて読み戻す形なので、見えている形のとおりに選べます。

- R32_UINT のレンダーターゲットと深度に、シザーでクリックした 1 画素だけを描いて読み戻す
- 骨で動くモデルは描いている姿勢で当たり、切り抜きの穴は抜ける
- 半透明の物も選べる。ドラッグとクリックは、動いた距離で分ける

## キャラクター

### FBX の読み込み

バイナリ形式の FBX（7.x）の読み手を、外部のライブラリを使わずに作りました。

- 圧縮された配列を、自作の Inflate で展開する
- 形、材質、スキン（1 頂点に骨 4 本）、埋め込みテクスチャを読み、軸と単位を直す
- モーションの移動と回転の曲線を読む

### VRM の読み込みと揺れもの

VRM 0.x を、自作の glTF の読み手を広げて読みます。

- 人型の骨の対応、表情、揺れもの、材質の値を読む
- 表情はモーフのグループにして動かす
- 髪やスカートの揺れは、自作の SpringBone（惰性、硬さ、重力、骨の長さ、球の当たり）で計算する
- MToon の値のまま、MToon 用のシェーダーで描く（レイトレーシングの影の版もある）

### 人型のモーションの移し

Mixamo のモーションを、骨の違う VRoid のモデルに移して再生できるようにしました。

- 骨を名前で当て、残りを人型の印で当てる
- 腰の移動を、モデルの高さの比で縮める
- 相手に無い骨の回転は子の骨へ畳む
- VMD とサンプルの 2 つのモーションの形の間でもクロスフェードできる
- 腕の押し出し: 頂点から胴のカプセルと胸の球を作り、移した動きで腕が胴に食い込むときは、上腕を回して逃がす（最大 45 度）
- 慣性化: 動きを切り替えるとき、前の動きとの差と速さを、決めた秒数で 0 へ減らしながらつなぐ

![VRoid のキャラクターの上半身。胸の前で組んだ両腕の袖が胴にめり込んでいる](https://ippeiyamaki.github.io/images/work01/arm-push-off.jpg)

*腕の押し出しなし。腕が胴に食い込む*

![同じ姿勢で腕の押し出しを入れたもの。両腕が胴の外へ開き、手が腰の前に来ている](https://ippeiyamaki.github.io/images/work01/arm-push-on.jpg)

*同じ姿勢で押し出しあり。上腕を回して胴の外へ逃がす*

## DirectX12 の土台

### フレームの重ね合わせと資源の管理

Direct3D 12 では、CPU と GPU の待ち合わせや資源の状態をアプリの側で管理します。そのための仕組みを、描画の層の土台として作りました。

- 直接・計算・コピーの 3 本のキューと、キューごとのフェンスで、3 枚のバックバッファのフレームを重ねて進める
- 定数や頂点のような毎フレームの小さなデータは、アップロード用のリングバッファから切り出す
- GPU が使っているかもしれない資源は、フェンスの値と一緒に遅延解放の列に入れ、使い終わってから手放す
- 資源の状態を覚えておき、要る遷移のバリアをまとめて出す
- PSO は、シェーダー、描く先の形式、MSAA のサンプル数などを鍵にしてキャッシュする。作った PSO は ID3D12PipelineLibrary でディスクに残し、よく使う物は裏で先に作る
- テクスチャは読み込むときに CPU でミップを作り、既定のヒープへコピーしてから使う。変換した結果はディスクの置き場（4 GiB まで）に残し、次からはそこから読む

### Bindless

テクスチャごとにディスクリプタテーブルを切り替えず、シェーダーが番号でディスクリプタヒープから直接テクスチャを引く形（シェーダーモデル 6.6 の Bindless）にしました。描画のルートシグネチャはエンジン全体で 1 本です。

- 描く物ごとのテクスチャの番号は、ルート定数（15 個）で渡す
- シェーダーは DXC でシェーダーモデル 6.6 にコンパイルする
- 起動するときに、GPU がシェーダーモデル 6.6 と Resource Binding Tier 3 に対応しているかを確かめる
- レイトレーシングの TLAS や、切り抜きの判定で読む頂点とインデックスのバッファも、同じヒープから番号で引く

```cpp
// 描く物ごとのテクスチャの番号は、ルート定数（b9）で受け取る
cbuffer TextureIndexBuffer : register(b9)
{
    uint g_baseColorTextureIndex;
    uint g_toonTextureIndex;
    uint g_sphereTextureIndex;
    uint g_normalTextureIndex;
    // ……（全部で 15 個）
};

// シェーダーから見えるディスクリプタヒープから、番号で直接引く
Texture2D GetBaseColorTexture() { return ResourceDescriptorHeap[g_baseColorTextureIndex]; }
Texture2D GetNormalTexture() { return ResourceDescriptorHeap[g_normalTextureIndex]; }
```

### 複数スレッドの記録と非同期のキュー

コマンドリストを 4 つの束（前・影・場面・後）に分け、影の束をワーカースレッドで、場面の束をメインスレッドで同時に記録し、決まった順にまとめて実行します。

- レイトレーシングの加速構造は計算のキューで先に作り、直接のキューは GPU の上で待つ（CPU は待たない）
- 読み込んだ資源のコピーは、コピーのキューで行う
- 区切り（束、パス、計算のキュー）ごとに、CPU の時間と、GPU のタイムスタンプで測った時間を出す
- 記録の重い Debug 構成（GPU ベースの検証あり）では、メインスレッドの記録が 2.5 ms から 1.8 ms に減った
- 計算のキューと重ねることで、レイの影と AO を使う場面の GPU の時間が 0.3〜0.45 ms 短くなった

![広い床の上に、赤い箱と青い円柱と金属の球が、何列も並んでいる場面](https://ippeiyamaki.github.io/images/work01/recording.jpg)

*赤い箱、青い円柱、金属の球をたくさん並べ、コマンドの記録を重くした場面*

## 描画

### レイトレーシングの影（RayQuery）

平行光源の影を、シャドウマップの代わりに DXR のインラインのレイトレーシング（RayQuery）で付けられるようにしました。ピクセルシェーダーから光の向きへ影の光線を飛ばし、何かに当たれば影にします。

- BLAS はメッシュごとに 1 度作り、場面の TLAS を毎フレーム作る
- 骨で動くモデルは、計算シェーダーでスキンした位置から BLAS を毎フレーム更新するので、動いた形の影が落ちる
- 切り抜きのマテリアルは、当たった三角形の UV でテクスチャのアルファを読み、穴の形の影にする
- 影の光線は、最初に当たった所で止める
- DXR（Tier 1.1）に対応しない GPU では、シャドウマップに切り替えて描く

![格子の箱と柵と葉の影が、ぼやけた縁で床に落ちている場面](https://ippeiyamaki.github.io/images/work01/rt-shadow-map.jpg)

*シャドウマップ。影の縁がぼやける*

![同じ場面で、格子の箱と柵と葉の影が、くっきりした形で床に落ちている](https://ippeiyamaki.github.io/images/work01/rt-shadow-ray.jpg)

*レイトレーシングの影。葉の形までくっきり落ちる*

```cpp
RayDesc ray;
ray.Origin = worldPosition + worldNormal * offset; // シャドウアクネを避けるため、法線の向きに少しずらす
ray.Direction = -g_lightDirection;
ray.TMin = 0.0f;
ray.TMax = SHADOW_RAY_MAX_DISTANCE;

RayQuery<RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES> query;
query.TraceRayInline(GetSceneAccelerationStructure(), RAY_FLAG_NONE, RAYTRACING_INSTANCE_MASK_SHADOW, ray);
while (query.Proceed())
{
    // 切り抜きの三角形は、当たった所の UV でアルファを読んで決める
    if (query.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE)
    {
        if (IsShadowCandidateHitPS(query.CandidateInstanceID() + query.CandidateGeometryIndex(),
                                   query.CandidatePrimitiveIndex(), query.CandidateTriangleBarycentrics()))
        {
            query.CommitNonOpaqueTriangleHit();
        }
    }
}
return query.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? 0.0f : 1.0f; // 当たれば影
```

### レイトレーシングの AO（DXR のパイプライン）

DXR の専用のパイプライン（ステートオブジェクト、シェーダーテーブル、DispatchRays）を使って、物が接する所や隅を暗くする AO を作りました。

- 深度から画素ごとの位置と法線を作り、レイ生成シェーダーが法線の側の半球に短い光線を数本飛ばす
- ヒットシェーダーは使わず、何にも当たらなかったことをミスシェーダーで返し、届いた割合を AO の値にする
- AO の値を計算シェーダーでぼかし、乗算のブレンドで場面の色に掛ける
- TLAS はレイの影と共通で、インスタンスのマスクで、影の光線と AO の光線が当たる物を分ける
- カメラごとに on と off、光線の長さを変えられる

![部屋の隅に箱を積み、赤い球と柱を置いた場面を、AO なしで描いたもの](https://ippeiyamaki.github.io/images/work01/ao-off.jpg)

*AO なし*

![同じ場面を AO ありで描き、壁の隅と箱の接する所が暗くなったもの](https://ippeiyamaki.github.io/images/work01/ao-on.jpg)

*AO あり。壁の隅と、物が接する所が暗くなる*

### メッシュシェーダーの輪郭線

輪郭線の殻を、頂点シェーダーの代わりにメッシュシェーダーで作れるようにしました。入力アセンブラーは使わず、DispatchMesh で描きます。

- メッシュを作るときに、インデックスを頂点 64・三角形 126 までのメッシュレットに分けて、1 本のバッファに持つ
- メッシュシェーダーの 1 グループが 1 つのメッシュレットの頂点を Bindless で読み、法線の向きに押し出して三角形を出す
- 骨で動くモデルにも使える
- 頂点シェーダーの版と、ビット単位で同じ絵になることを確かめた
- メッシュシェーダーに対応しない GPU では、頂点シェーダーの版で描く

![橙のトーラス、緑の円柱、桃色の球、青い箱を、輪郭線なしで描いた場面](https://ippeiyamaki.github.io/images/work01/outline-off.jpg)

*輪郭線なし*

![同じ場面で、どの物にも黒い輪郭線が付いたもの](https://ippeiyamaki.github.io/images/work01/outline-on.jpg)

*輪郭線あり*

### 線形の色と HDR

色の計算を線形の値で行い、場面はいつも HDR（16 ビットの浮動小数）のレンダーターゲットに描くようにしました。露出、トーンマップ、sRGB への変換は、最後の合成の 1 か所だけで行います。

- 色のテクスチャは sRGB の形式で読み、法線マップなどのデータのテクスチャはそのまま読む
- トーンマップの曲線を、切るだけ・肩・S 字の 3 つから選べる
- 1 を超える明るさを残したまま、ブルームや AO を掛けられる
- 自動の露出: 場面の明るさを計算シェーダーで測り、露出をゆっくり合わせる（カメラごとに選ぶ）

![砂の地面に、光る 3 つの球と白く明るい板、黒い金属の球を置き、球の周りがにじんでいる場面](https://ippeiyamaki.github.io/images/work01/hdr.jpg)

*発光する球と明るい板を HDR のまま描き、ブルームを掛けて画面に出した場面*

### PBR と法線マップ

標準のシェーダーに、金属と粗さの PBR を足しました。鏡面反射は、GGX の分布、高さの相関を入れた Smith の遮蔽、Schlick のフレネルで計算します。

- 拡散は Lambert。金属でない物の正面の反射率は 0.04、金属は基本色
- 法線マップ、金属と粗さ、遮蔽、発光のテクスチャに対応
- glTF の PBR の材質（KHR_materials_unlit、KHR_materials_emissive_strength を含む）を読み、そのまま描ける
- 今の光（平行光源、点光源、スポット）と影（シャドウマップとレイの影）のまま使える

![銅色の球が 5 行 5 列に並び、場所ごとに照り返しの鋭さと色が違う場面](https://ippeiyamaki.github.io/images/work01/pbr-spheres.jpg)

*粗さと金属を変えた球。左ほど滑らかで、上ほど金属*

![平らな板に、法線マップで丸い出っ張りが並んで見える場面](https://ippeiyamaki.github.io/images/work01/pbr-normal-map.jpg)

*平らな板に、法線マップで出っ張りを付けたもの*

![球の並びを粗さの値で塗り、左の列が黒く、右の列ほど白い表示](https://ippeiyamaki.github.io/images/work01/pbr-view-roughness.jpg)

*材質の値を色で見る表示（粗さ）*

![球の並びを金属の値で塗り、上の行が白く、下の行ほど暗い表示](https://ippeiyamaki.github.io/images/work01/pbr-view-metallic.jpg)

*材質の値を色で見る表示（金属）*

### 大気の空と、空から作る環境の光（IBL）

空、霞、雲を、前もって作った大気の表から描きます。同じ表から、環境の光を実行時に作ります。

- 大気: 透過、多重散乱、空の見え方、霞の 3D の表を計算シェーダーで作る
- 霞は場面の深度に合わせて掛ける。雲は高さ 1 枚の層で、地面に雲の影を落とす。夜は星と月を描く
- 体積の雲（選べる機能）: 積雲と積乱雲を、厚みのある雲としてレイマーチで描く。雲なしの空とはシェーダーを分け、雲を使わないときの空の負荷を増やさない
- 環境の光の鏡面: GGX の重点サンプリングで、粗さごとのミップを持つ 64×64 のキューブマップを作る
- 環境の光の拡散: 球面調和の 9 係数を求める
- 環境の光は、空が変わったときだけ作り直す

![昼の青空の下、草原に桜の木が立ち、奥の山が霞んで見える場面](https://ippeiyamaki.github.io/images/work01/sky-day.jpg)

*昼。遠くの山ほど霞む*

![同じ場面の夕方。空が暗い青になり、木の下のたき火が明るく見える](https://ippeiyamaki.github.io/images/work01/sky-dusk.jpg)

*夕方*

![同じ場面の夜。星空に月が出て、山の影の手前で、たき火だけが桜の下を照らしている](https://ippeiyamaki.github.io/images/work01/sky-night.jpg)

*夜。星と月*

![霞を切った場面。遠くの山がくっきり濃い色で見える](https://ippeiyamaki.github.io/images/work01/sky-haze-off.jpg)

*霞なし*

![同じ場面に霞を掛けたもの。遠くの山ほど青白く淡くなる](https://ippeiyamaki.github.io/images/work01/sky-haze-on.jpg)

*霞あり。遠くの山ほど空の色に溶ける*

![雲の無い青空の下の草地と山並み](https://ippeiyamaki.github.io/images/work01/sky-clouds-none.jpg)

*雲なし*

![同じ場面で、空が厚い雲で白く覆われたもの](https://ippeiyamaki.github.io/images/work01/sky-clouds-thick.jpg)

*厚い雲*

![森に囲まれた草地を見下ろした場面。地面は一様に明るい](https://ippeiyamaki.github.io/images/work01/sky-cloud-shadow-off.jpg)

*雲の影なし*

![同じ場面で、草地と森に雲の影が落ち、明るい所と暗い所の境が見える](https://ippeiyamaki.github.io/images/work01/sky-cloud-shadow-on.jpg)

*雲の影あり。地面に雲の影が落ちる*

![森の上の青空に、薄く平たい白い雲が流れている](https://ippeiyamaki.github.io/images/work01/cloud-2d.jpg)

*1 枚の層の雲*

![同じ場面で、空一面に厚みと陰のある積雲が浮かんでいる](https://ippeiyamaki.github.io/images/work01/cloud-cumulus.jpg)

*体積の雲（積雲）*

![同じ場面で、森の向こうに大きく盛り上がった積乱雲がそびえている](https://ippeiyamaki.github.io/images/work01/cloud-storm.jpg)

*体積の雲（積乱雲）*

### たくさんの光（光のクラスター）

点光源とスポットの数の上限（16 個）を外し、1 つの視点で 4,096 個まで使えるようにしました。

- 視錐台を 24 × 14 × 24 の箱に分け、箱ごとに届く光だけを絞る
- 画素は自分の箱の光だけを計算する
- 光の数、届く範囲、動きを変えて試す見本の Component を作った
- 点光源とスポットの影: 2048 × 2048 の影の絵を 512 × 512 の枠 16 個に分け、スポットは 1 枠、点光源は 6 面で 6 枠を使う。枠が足りないときは、画面での大きさの順に配る
- スポットの光の模様: テクスチャの模様を、スポットの光に映す

![柱の立ち並ぶ暗い部屋。光が無く、柱がかすかに見えるだけ](https://ippeiyamaki.github.io/images/work01/lights-0.jpg)

*点光源 0 個*

![同じ部屋の床に色とりどりの小さな光が無数に灯り、柱を照らしている](https://ippeiyamaki.github.io/images/work01/lights-4096.jpg)

*4,096 個*

![4,096 個の色とりどりの点光源が床一面に散らばった部屋を、斜め上から見下ろしたところ](https://ippeiyamaki.github.io/images/work01/lights-top.jpg)

*4,096 個の光を見下ろしたところ*

![夜の中庭に箱、柱、球、杭の列が並び、点光源とスポットに照らされているが、床に影が無い](https://ippeiyamaki.github.io/images/work01/shadow-off.jpg)

*点光源とスポットの影なし*

![同じ場面で影を入れたもの。箱、柱、球の影が床に落ちている](https://ippeiyamaki.github.io/images/work01/shadow-on.jpg)

*影あり。箱、柱、球の影が床に落ちる*

![壁に、丸と十字を組み合わせた模様の光が映っている](https://ippeiyamaki.github.io/images/work01/spot-cookie.jpg)

*スポットの光の模様*

### パストレーシング（確かめ用の絵）

ふつうの描画の光が正しいかを比べるために、同じ場面をパストレーシングで描く視点を作りました。Debug と Development 構成で、Game と Scene の窓の「表示」から選べます。

- 計算シェーダーで、カメラから出した光の経路を反射ごとにたどる。当たるたびに、発光と、太陽・点光源・スポットの直接光（影のレイ付き）を足す
- 次の向きは材質から引く。拡散は余弦の分布、鏡面は GGX の見える法線の分布で選ぶ
- 反射の上限は既定 8 回。3 回目からはロシアンルーレットで経路を打ち切る
- 金属の多重散乱で失う分を、粗さと角度の表（32 × 32）で補う
- 1 フレームに 1 サンプルずつ足して平均し、既定で 1,024 サンプルまで溜める。カメラ、光、空、場面が変わると溜め直す
- 答えの決まった試験の場面（白い炉と、発光する積分球）で、解析解とのずれが 0.14% 以内になることを確かめた

![赤と緑の壁の箱の部屋。天井の光の下に白い箱が 2 つと金属の球があり、箱の影の側は真っ黒に沈んでいる](https://ippeiyamaki.github.io/images/work01/pt-room-raster.jpg)

*ふつうの描画*

![同じ部屋をパストレースで描いたもの。影の側も跳ね返った光で明るく、壁の赤と緑が箱と床に映り、金属の球に部屋が映り込んでいる](https://ippeiyamaki.github.io/images/work01/pt-room-pathtrace.jpg)

*パストレース（1,024 サンプル）。跳ね返った光で影が明るくなり、壁の色が箱に移る*

### GPU の粒と体積の火

粒を GPU で進めて描く土台を作り、その上に雨、雪、しぶき、火の粉を乗せました。火は 3D の流体として GPU で解きます。

- GPU の粒: 計算シェーダーで生まれる、動く、深度に当たる、消えるを進め、そのまま描く
- 体積の火: 64 × 96 × 64 マスの流体を計算シェーダーで解き、半分の解像度のレイマーチで、温度に合わせた色と煙を描く
- 火の熱を読み戻して、周りを照らす光の強さに使う。火の粉は GPU の粒で出す

![夜の桜の下で、石に囲まれた薪から炎と煙が立ち上り、火の粉が舞うたき火](https://ippeiyamaki.github.io/images/work01/fire-volume.jpg)

*体積の火のたき火。炎、煙、火の粉*

![夜に桜の木を下から見上げた場面。枝と花が、たき火の明かりで橙色に照らされている](https://ippeiyamaki.github.io/images/work01/sakura-night.jpg)

*たき火の明かりに照らされた桜を見上げたところ*

![夜の地面に、石で囲んだ薪と丸太と岩が暗く沈んでいる場面](https://ippeiyamaki.github.io/images/work01/fire-off.jpg)

*火なし*

![同じ場面で薪に火が付き、炎と煙が上がり、周りの丸太と岩と地面が橙色に照らされている](https://ippeiyamaki.github.io/images/work01/fire-on.jpg)

*火あり。火の熱から作った光が周りを照らす*

### MSAA と自作の解決

場面のレンダーターゲットを MSAA（既定 4x）にし、1 サンプルへの解決を自作のシェーダーで行います。画面に出る色に合わせて平均するので、暗い輪郭線が太く見えたり、とても明るい物の縁に段が残ったりしません。

- サンプル数は 1・2・4・8 から選べ、設定ファイルに残る
- 切り抜きのマテリアルは、アルファ・トゥ・カバレッジで縁をなめらかにする
- MSAA では消えない陰の硬い境目は、fwidth で 1 画素ほどの幅でつなぐ
- PSO の鍵に、サンプル数とアルファ・トゥ・カバレッジを入れた

![格子の箱の縁と穴の縁が、階段のようにぎざぎざに見える拡大図](https://ippeiyamaki.github.io/images/work01/msaa-off.png)

*MSAA なし（2 倍に拡大）*

![同じ所を MSAA で描き、縁がなめらかになった拡大図](https://ippeiyamaki.github.io/images/work01/msaa-on.png)

*MSAA あり（2 倍に拡大）*

### DirectX11 版から移した描画

DirectX11 版で作った描画を、Direct3D 12 の形に作り直しました。描画の中身は、DirectX11 フレームワークのページにまとめています。

- カスケードシャドウマップ: 深度だけのレンダーターゲットに、ピクセルシェーダーを置かない PSO で描く
- ポストエフェクト（ブルーム、トーンマップ、ディザ、FXAA）: レンダーターゲットの行き来を、遷移のバリアでまとめる
- トゥーンと輪郭線、パーティクル、画面の UI と SDF の文字
- Direct3D 11 のようにパスの終わりで状態を戻さず、パスごとに要る状態を置く
- 粒と UI の頂点や、文字のアトラスへの書き込みは、アップロード用のリングバッファから切り出す

![柱の並ぶ道に長い影が落ち、柱の上の灯りがにじみ、火鉢から火の粉と煙が上がり、輪郭線の付いた輪と、体力の帯や日本語の字の UI がある場面](https://ippeiyamaki.github.io/images/work01/dx11-features.jpg)

*影、ブルーム、火の粒と煙、輪郭線、画面の UI と日本語の字を、Direct3D 12 で描いた場面*

## 地形と物の多い場面

### 地形

高さの格子から地形を作り、層で塗り分けます。

- 塊ごとに 4 段の LOD を持ち、継ぎ目はスカートで隠す
- 高さ、法線、レイの問い合わせと、歩ける所の判定
- 最大 8 層を、画素ごとに上位 4 層まで高さで混ぜる。三平面投影に対応
- 折れ線から川の形を彫る（淵と滝を含む）

![石の川床が谷を通り、両側の斜面が土と草で塗り分けられた地形](https://ippeiyamaki.github.io/images/work01/terrain-valley.jpg)

*石の川床と、土と草の層*

![上から見た谷の地形。川の形に彫られた石の帯と、草地に散らばる茂みと岩](https://ippeiyamaki.github.io/images/work01/terrain-river.jpg)

*折れ線から彫った川の形*

### GPU の草木

草木を、傾き、高さ、水際などの決まりで散らし、GPU で選んで描きます。

- 同じ入力なら同じ配置になる
- 計算シェーダーで 1 本ずつ視錐台と距離で選び、LOD を決める
- 描く数も GPU が書き、ExecuteIndirect で描く。CPU は見える数を読み戻さない
- Hi-Z の遮蔽カリング: 不透明の物の深度から深度の山を作り、手前の物に隠れた草木を外す
- 流れるノイズの風で低木と木を揺らし、影も一緒に揺れる。草木も影を落とす

![草原の真ん中に桜の木が立ち、奥に針葉樹の森と岩山が広がる場面](https://ippeiyamaki.github.io/images/work01/vegetation-sakura.jpg)

*草原と森の中の桜*

![地面の近くから見た草むら。手前に草の葉が一枚ずつ立ち、奥に桜の木が見える](https://ippeiyamaki.github.io/images/work01/vegetation-grass.jpg)

*地面の近くから見た草むら*

### 視錐台カリング・自動インスタンス化・LOD

物の多い場面でも、CPU の記録が重くならないようにしました。

- 視錐台カリング: 球で判定し、視点と影の段ごとに行う。影を落とす 20,000 個で、影の記録が 21.19 ms から 1.12 ms に減った
- 自動インスタンス化: 同じメッシュと Material の物をまとめて描く。7,000 個で、不透明の記録が 0.92 ms から 0.05 ms に減った
- LodGroup: 最大 8 段を画面の大きさで選び、ディザで切り替える
- GPU の遮蔽カリング: 前のフレームで見えた物を先に描いて深度の山を作り、2 段目で残りを試して、新しく見えた物だけを ExecuteIndirect で描く。遮る物の多い場面で、1,017 個のうち 976 個を外し、GPU の時間が 2.67 ms から 2.21 ms に減った（Release、RTX 4060 Laptop、720p、MSAA 4x）
- LOD の段の自動の作成: インスペクターで減らす割合を選ぶと、裏のスレッドでメッシュを減らして段を作り、結果をディスクに残す
- 数値は Release、RTX 4060 Laptop、i7-13700H、720p、同じ立方体を並べた場面で測った

![広い床に、球と輪が数千個並んだ場面を見下ろしたところ](https://ippeiyamaki.github.io/images/work01/lod-normal.jpg)

*球と輪を数千個並べた場面*

![同じ場面を LOD の段で色分けしたところ。手前は緑、奥へ行くほど青になる](https://ippeiyamaki.github.io/images/work01/lod-colors.jpg)

*LOD の段の色分け。近い順に赤、緑、青*

## 水と天気

### 水面と滝

池や川の水面を、高さ、深さ、流れ、泡を持つ水の場から描きます。

- 描いた場面の色を写し取り、屈折と水際の色に使う
- 滝の水の幕と、滝つぼのしぶきと霧を描く

![岩の崖の切れ目から下流へ続く、石の川床が彫られた地形。水は無い](https://ippeiyamaki.github.io/images/work01/water-off.jpg)

*水なし。地形に彫った川と滝の形*

![同じ場面で、崖から白い滝が落ち、川床に波立つ水が流れている](https://ippeiyamaki.github.io/images/work01/water-on.jpg)

*水あり*

![水際に寄って見た滝つぼ。水面の下の岩がゆがんで透けて見える](https://ippeiyamaki.github.io/images/work01/water-refraction.jpg)

*水際に寄ると、水の下がゆがんで透ける*

![滝と滝つぼを見下ろした場面。滝が落ちる所に白いしぶきと霧が立つ](https://ippeiyamaki.github.io/images/work01/water-spray.jpg)

*滝つぼのしぶきと霧*

### 濡れて乾く面

物と地形が、雨や水に触れると濡れ、時間がたつと乾きます。濡れた面は暗くなり、つやが出ます。

- 濡らす元: 雨、置いた箱の範囲、水面
- 頂点ごとの水の流れを計算シェーダーで進め、面を伝う筋と水滴を描く。下の縁からは滴が落ちる
- 地形の層にも、濡れと雪の白さが付く

![石の台の上に、赤い球、木の丸太、白い岩、金属の輪、明るい球が並ぶ。どれも乾いている](https://ippeiyamaki.github.io/images/work01/wet-dry.jpg)

*乾いた状態*

![同じ物が濡れた状態。色が少し暗くなり、つやと照り返しが強くなり、台に水が張っている](https://ippeiyamaki.github.io/images/work01/wet-wet.jpg)

*濡れた状態。暗くなり、つやが出る*

![雨の中の白い岩と金属の輪の寄り。面に水の筋が付き、輪の下の縁から滴が落ちて跳ねている](https://ippeiyamaki.github.io/images/work01/wet-rain.jpg)

*雨の中。面を伝う筋と、下の縁から落ちる滴*

### 雨、雪、霧、雷

天気の見た目を、GPU の粒と霧と光で作りました。

- 雨と雪は GPU の粒で降らせ、雨雲の下だけに降らせることもできる
- 高さで濃くなる霧と、場所に置く霧の箱
- 雷: 場面が光り、稲妻の帯を描く
- 火の明かりと火の粉を置く Component

![木と小屋のある草地に、雨の筋が降っている場面](https://ippeiyamaki.github.io/images/work01/weather-rain.jpg)

*雨*

![同じ場面に、白い雪の粒が舞い落ちている](https://ippeiyamaki.github.io/images/work01/weather-snow.jpg)

*雪*

![同じ場面が濃い霧に包まれ、奥の木ほど白くかすんでいる](https://ippeiyamaki.github.io/images/work01/weather-fog.jpg)

*霧*

![雨の降る草原を引きで見た場面。空から稲妻が落ち、辺りが青白く光っている](https://ippeiyamaki.github.io/images/work01/weather-thunder.jpg)

*雷。稲妻の帯と、光る空*

### 手続きの岩

岩の形を、正二十面体にノイズと切り口を加えて作ります。

- 3 段の LOD を一緒に作る
- 岩肌の Material に、三平面の貼り方、上を向いた面の苔、水面より下の濡れを付けられる

## 資産と開発の道具

### ゲーム側のシェーダー

ゲームのフォルダに置いた .hlsl を、エンジンの標準のシェーダーと同じ決まりでビルドし、マテリアルに渡して描けるようにしました。

- 描画のシェーダーはエンジンと共通のルートシグネチャのままで、ゲームの値はマテリアルの自由な欄（float4 × 4）で渡す
- 標準の光と影の計算を、ゲームのシェーダーから呼べる
- Debug と Development 構成では、標準とゲームのシェーダーを F5 でまとめて読み直せる
- 計算シェーダーも、ゲーム側から作成、実行、非同期の読み戻しができる
- 見本として、縁を光らせながら物を溶かして戻すディゾルブのシェーダーを作った

![青白く光る輪が、橙色に光る縁を残しながら溶けて消えていく場面](https://ippeiyamaki.github.io/images/work01/dissolve.jpg)

*縁を光らせながら溶けていく輪（ゲーム側のシェーダー）*

### glTF の読み込みと裏の読み込み

glTF 2.0（.gltf と .bin、.glb）の読み込みを、自作の JSON の読み書きの上に作りました。また、資産を裏のスレッドで読み、読み終えてから場面を切り替えられるようにしました。

- glTF: 右手系から左手系に直し、材質（基本色、切り抜き、両面、PBR の値とテクスチャ、発光）をマテリアルに写す
- 動かないモデルは行列を頂点に焼き込み、スキン、モーフ、アニメーションのあるモデルはノードを骨にして読む
- .glb や data URI に埋め込まれた画像も読む
- 読み込みを、ファイルを読んで解く CPU の段と、D3D12 の資源を作ってコピーする GPU の段に分け、CPU の段をワーカースレッドで行う
- GPU の段は、1 フレームに 4 ms ほどを目安に、メインスレッドでまとめて行う
- 読み込みの進み具合を見て、終わってから場面を切り替え、その間は画面をフェードで覆う

![台の上に、市松模様の箱、金属の球を並べた箱、格子の板を置いた場面](https://ippeiyamaki.github.io/images/work01/gltf.jpg)

*glTF で読み込んだモデル*

![暗い画面の真ん中に「読み込み中」の字と進み具合の帯がある画面](https://ippeiyamaki.github.io/images/work01/loading.jpg)

*裏で読み込んでいる間の画面*

### 素材の道具 MeshReduce

写真から作った重いモデルを、ゲームで使える軽い GLB にするコンソールの道具です。

- 二次誤差（QEM）の辺の縮約で三角形を減らす。UV のずれも誤差に入れる
- 書き出す前に、三角形を頂点キャッシュに合う順に並べ、頂点を使う順に番号を振り直す（エンジンの読み込みでも同じ並べ方をする）
- 節の変換の焼き込み、向きと実寸の補正、頂点の溶接、テクスチャの統合と縮小
- 複数のモデルの一括処理と、比べる画像の書き出し

### そのほかの機能

ゲームを作って配るために、次の機能も作りました。

- 名前付きの入力: キー・マウス・パッドの割り当てから分けて、「跳ぶ」「進む」のような操作の名前で入力を読む。割り当ての替え（次に押したキーを聞く）、保存、既定への戻しもできる
- 設定とセーブ: 自作の JSON で、ユーザーのフォルダに書く。一時ファイルに書き切ってから名前を替えるので、途中で止まってもファイルが壊れない。セーブの書き込みは、主のスレッドの外でも行える
- 全画面と DPI: 枠なしの全画面、モニターごとの DPI への対応、VSync の切り替え
- 音: WAV に加えて、MP3・FLAC・M4A・WMA を Media Foundation で読む。LAME タグのある MP3 は、頭と終わりの無音を切ってループする
- 配布: Release の実行ファイルと要る資産だけを zip にまとめるスクリプト。DLL を使わずに動く
- 回帰テスト: 決まった場面を固定の時間の刻みで走らせ、フレームごとの時間と結果をファイルに書き出す

ポートフォリオのページ: https://ippeiyamaki.github.io/works/work01.html

## ビルド

- Visual Studio 2026 で `DirectX12_Framework.sln` を開き、x64 の Release か Development でビルドします（Development はエディター付き）。
- 動作環境: Windows 11（64 ビット）、DirectX12 とシェーダーモデル 6.6 に対応した GPU

## このリポジトリに含めていない物

再配布できない外部の素材（`Assets/Private/` の人型のモデルと教室のモデル）は含めていません。これらを使う見本の場面は、このリポジトリだけでは表示できません。

## 使っているライブラリ

Jolt Physics、DirectX-Headers、Dear ImGui（いずれも MIT。許諾文は `Source/ThirdParty/` の各フォルダ）

## 開発のメモ

機能ごとの使い方と開発の記録は [Docs/DevelopmentNotes.md](Docs/DevelopmentNotes.md) にあります。
