# scene.json

1ファイルが1つの風景です。プロジェクトの `scenes/` に入れて `cinema.py bake` を実行します。[エディタ](editor.md)も同じ書式で保存します。どの項目も省略できます。([English](../scene-format.md))

これは編集用の元データです。ベイカーがバイナリのパックに変換し、実機はそれをフラッシュから直接読むので、JSONであることによる速度の損はありません。

```jsonc
{
  "cinema": 1,
  "title": "暁", "subtitle": "あかつき",
  "look": {"preset": "dawn"},
  "terrain": {"features": [{"kind": "lake", "x": 128, "z": 128, "rx": 80, "rz": 70, "h": 7}]},
  "trees": {"sakura": {"kind": "cherry"}},
  "plants": [{"trees": ["sakura"], "density": 0.5}],
  "items": [{"model": "torii", "x": 128, "z": 90, "scale": 1.5}],
  "camera": {"kind": "glide", "at": [128, 4, 50], "yaw": 0},
  "effects": [{"kind": "petals"}]
}
```

`//` のコメントと末尾のカンマを書けます。項目名の誤りは警告、ありえない値は行番号つきのエラーになります。

**単位。** 地図は256×256m。`x` が右、`z` が前、`y` が上、水面は `y` = 0。端の先は繰り返しなので、カメラは24〜232に置きます。角度は度で、0が+z、90が+xの方向。色は `"#rrggbb"` か、0〜1の `[r, g, b]`。lookの色は1を超えてもかまいません。

## シーン全体

| 項目 | 既定 | |
|---|---|---|
| `title`、`subtitle` | | 数秒間表示。和文は縦書き、欧文は端に沿う |
| `seconds` | 48 | 表示時間 |
| `wipe` | かすみの色 | 前のシーンが溶けていく色 |
| `seed` | 5 | 同じ設定で別の地形にする |
| `optimize` | true | 見えない三角形の削除とまとめ。切るのは比較のときだけ |
| `lampGlow` | 0.01 | 光る部品が周りを照らす強さ |

## `look`: 光と空気

`preset`: `dawn`(夜明け)、`day`(昼、既定)、`golden`(夕暮れ)、`moonlight`(月夜)、`snowlight`(雪明かり)。次の項目で個別に上書きします。

| 項目 | |
|---|---|
| `sunAz`、`sunEl` | 太陽や月の方角と高さ |
| `sun`、`amb` | 光と影の色。風景に焼き込まれる |
| `sky` | 4色: 地平線、低い所、中ほど、天頂 |
| `fog`、`fogK` | かすみの色と濃さ |
| `mist`、`mistTop`、`mistK` | 地表の霧: 量0〜1、高さm、濃さ |
| `deep`、`wave`、`clarity` | 水: 色、波の傾き(0.01静か、0.05荒い)、透明度 |
| `disc`、`discSize`、`discGain`、`moon` | 円盤: 色、半径(画素)、明るさ、`true` で月 |
| `glow`、`glowK`、`glowAmp`、`rays` | 周りの輝きと光の筋 |
| `cloudAmt`、`cloudSpeed`、`cloudLit`、`cloudDark`、`shadow` | 雲と、地面に落ちる影(0〜256) |
| `stars`、`bloom`、`grade`、`detail` | 星0〜1、明部のにじみ、全体の色味、地面の細かさ |
| `mirror` | `false` で映り込みなし。開けた水面がなければ速くなる |

## `terrain`: 地形

`base` 1.6(高さ)、`rough` 2.2(約30m幅の起伏)、`fine` 0.4(細かい起伏)、`border`(端の高さ)。単位はm。`features` は順に適用されます。

| `kind` | `h` の既定 | |
|---|---|---|
| `hill` | 12 | 地面に足す丘 |
| `island` | 4 | 頂の高さ。水から出る島 |
| `lake` | 7 | 深さ |
| `flat` | 3 | この高さに均す。建物用 |
| `mountains` | 42 | 楕円の**外側**が盛り上がる。周りを囲む山 |
| `river` | | `x`、`z` から `x2`、`z2` まで。`r` は幅の半分 |

共通: `x`、`z`、半径 `r` または `rx` と `rz`(20)、`rough`(0.3、縁の乱れ)。`flat` と `mountains` には `edge`(1、斜面の幅。半径に対する比)もあります。

## `ground`、`far`: 地面と遠景

- `ground`: `style` は `grass`、`autumn`、`sand`、`snow`。色 `a` と `b`、落ち葉の色 `litter` と量 `litterAmount`(0〜1)。斜面の岩と岸の砂は自動で付きます。
- `far`(地図の外の山): `style` は `hills`、`volcano`、`none`。`height`(1100m)、`snow`(0〜1)、色 `a`、`b`、`haze`(48)、`volcanoAt`(方角、8)、`volcanoDistance`(15km)。

## `trees`、`plants`、`grass`: 木と草

`trees` で種類に名前を付けます。32種まで。7種以下なら遠くの木が鮮明になります。

```json
"trees": {"red": {"kind": "maple", "seed": 3, "colors": ["#c8281a", "#ff9a3a"], "height": 7}}
```

`kind`: `cherry`(桜)、`maple`(紅葉)、`broad`(広葉樹)、`willow`(柳)、`bush`(低木)、`bare`(枯れ木)、`pine`(松)、`cedar`(杉)。ほかに `leaves`(葉の塊の数、60〜3000)、`snow`(trueで冠雪)、`width`(杉)。

`plants` が木をまきます。`trees`(名前。繰り返すと割合が増える)、`density` 0〜1(0.5)、`gap` 木の間隔m(5)、`scale` [0.8, 1.2]、`height` [0.3, 1000](地面がこの高さの所だけ)、`tries`(3000)、`area` {`x`、`z`、`r` または `rx` と `rz`、`inner` 0〜1で輪にする}。カメラの視界は自動で空きます。

`grass` はカメラ付近の草: `count`(2400、最大4000)、`density`、`size`、`light`(1.35)、`tint`。

## `items`: 物

`{"model": 名前}` か `{"tree": 名前}` に、`x`、`z`、`y`(地面か水面からの高さ)、`yaw`、`scale`。木には `tint` も。

用意済みのモデル: `torii`(鳥居)、`pagoda`(五重塔)、`stone_lantern`(石灯籠)、`farmhouse`(合掌造り)、`arched_bridge`(太鼓橋)、`boat`(小舟)、`lantern_boat`(灯りの舟)、`floating_lantern`(灯籠流し)。

`move` を付けると動きます。64個まで。`drift` [x, 0, z] m、`bob` 上下m、`sway` 揺れ(度)、`spin` 毎秒の回転(度)、`glow` 暖かい光の半径、`glowY` その高さ、`light` その色。

## `models`: モデル

```json
"models": {"hut": {"parts": [
  {"shape": "box", "at": [0, 0, 0], "size": [4, 2.4, 3], "color": "#8a6a4a", "faces": "nswe"},
  {"shape": "gable", "at": [0, 2.4, 0], "size": [5, 1.6, 4], "color": "#4a4038", "side": "#8a6a4a"},
  {"shape": "box", "at": [0, 0.8, -1.52], "size": [0.9, 0.8, 0.05], "color": "#ffc070", "glow": 20, "faces": "s"}
]}}
```

部品は `at` の上に、中心を合わせて立ちます。`size` は幅、高さ、奥行きです。

| 項目 | |
|---|---|
| `shape` | `box`、`cylinder`(`size` は下の幅、高さ、上の幅)、`cone`、`sphere`、`gable`(切妻)、`hip`(寄棟)、`wedge`(片流れ)、`mesh` |
| `turn` | y軸まわりの角度、または [x, y, z] |
| `color`、`glow` | `glow` 20が窓、80が灯籠。地面も照らす |
| `sides` | 丸い形の面の数、10。柱なら6〜8で十分 |
| `faces` | 箱の面: `n`(奥、+z)、`s`(前)、`w`、`e`、`t`(上)、`b`(下)の文字 |
| `div` | 1。頂点の列を増やし、焼き付ける影を細かくする。平らな所はまとめ直される |
| `cap`、`bottom`、`side` | `false` で円柱のふたなし。`true` で屋根の底あり。妻壁の色 |
| `mirror` | `x`、`z`、`xz`: 2個か4個の鏡写し |
| `repeat` | {`n`、`step` [x, y, z]、`turn`} |
| `verts`、`tris`、`colors` | `mesh` 用の数値の列。三角形ごとに1色。モデラーが `.obj` から作る |

よいモデルのこつは、少ない部品、はっきりした輪郭、日なたで見せたい色より少し暗い色です。

## `camera`: カメラ

| `kind` | |
|---|---|
| `glide` | `at` [x, y, z] の周りを漂い、`yaw`、`tilt` の向きを見る。ドラッグで `turnLimit`(57度)まで見回せる |
| `orbit` | `at` [x, z] を中心に、`radius`(44)と `height`(11)で回る。1周 `seconds`(110、負で逆回り)、`start`(200度)から |
| `path` | 3〜16個の `points` [x, y, z, yaw, tilt] を通る滑らかな閉曲線。1周 `seconds`(60) |

`tilt` は地平線を画面の下へ動かす画素数で、正が見上げです。`sway` {`x`、`y`、`z`、`yaw`、`tilt`} は揺らぎの幅です。周期が揃わないので、同じ絵には戻りません。カメラが地面に触れるとベイカーが警告します。

## `effects`: 演出

8個まで。`petals`(花びら)、`maple_leaves`(落ち葉)、`snow`(雪)はカメラの周り、`fireflies`(蛍)、`fish`(魚の波紋)、`fireworks`(花火)は `x`、`z`、`w`、`d` の範囲。`amount` は0〜2。
