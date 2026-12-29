# cinemaESP32

**ESP32-S3でリアルタイムに描く3D風景。** 地形、映り込む水面、森、建物、空、光、天候を、320×240・毎秒14〜23コマで描きます。動画再生ではなく、すべてのコマをマイコンが計算します。

[English](README.md) · **[ブラウザでエディタを開く](https://kyoro.github.io/cinemaESP32/)** · [AIエージェント向け指示書](docs/ja/agents.md)

[![実機で動くデモ](docs/images/demo.webp)](https://kyoro.github.io/cinemaESP32/demo/)

**[▶ 音声付きのデモ動画を見る](https://kyoro.github.io/cinemaESP32/demo/)**(56秒、英語、実機を撮影)

![四季のデモ。実機と同じプログラムの出力](docs/images/four_seasons.jpg)

## 実機なしで試す

[エディタ](https://kyoro.github.io/cinemaESP32/)では、本物の描画プログラムがWebAssemblyで動きます。山を動かし、林を植え、モデルを作り、カメラを飛ばしながら、実機での速さの予測を確認できます。

![エディタ](docs/images/editor.jpg)

## 実機で動かす

必要なものは、[Freenove FNK0104B](https://github.com/Freenove/Freenove_ESP32_S3_Display)(ESP32-S3、フラッシュ16MB、PSRAM 8MB、2.8インチILI9341、タッチ)、[ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) 5.5、Python 3、clangまたはg++です。ほかのボードは[移植](docs/ja/porting.md)をご覧ください。

```
git clone https://github.com/kyoro/cinemaESP32
cd cinemaESP32
python3 tools/cinema.py new ../myproject
python3 tools/cinema.py -C ../myproject bake
python3 tools/cinema.py -C ../myproject flash
```

小屋のある湖が表示されます。エディタで保存したシーンを `myproject/scenes/` に入れ、`bake` と `flash` をもう一度実行してください。書き込むのは変わった部分だけです。`examples/four_seasons` が完全版のデモです。

## 仕組み

```
scene.json ──► ベイカー(パソコンかブラウザ) ──► assets.bin ──► エンジン(ESP32-S3)
 またはC++      光、影、遠くの木、                  バイナリ、       地形、水、三角形、
                見えない三角形の削除                 そのまま読む     スプライト、にじみ、ディザ
```

- **先に計算できるものは、すべて先に計算します。** ベイカーがカメラの全経路をたどり、一度も見えない三角形・木・草を捨て、絵が変わらない範囲で残りをまとめ、キャッシュに合う順に並べます。
- **描画はこのチップ専用に書いています。** 40本の帯を2コアで分担し、ベクトル命令を使い、内側のループを内蔵RAMに置きます。1コマで半分の列を描いて残りを復元し、液晶の走査に合わせて送るので画面が割れません。
- **同じプログラムがパソコンでも動きます。** 絵の確認、メモリ検査、速度の予測が、実機なしに数秒で済みます。AIエージェントとの開発が現実的になるのはこのためです。

## 文書

| | |
|---|---|
| [エディタとモデラー](docs/ja/editor.md) | マウスでシーンを作る |
| [scene.json](docs/ja/scene-format.md) | テキストでシーンを作る |
| [C++のシーン](docs/ja/cpp-scenes.md) | 反応、独自の動き、独自の描画 |
| [構造](docs/ja/architecture.md) | 1コマができるまで |
| [性能](docs/ja/performance.md) | 効いたこと、効かなかったこと(数値つき) |
| [自動化の限界](docs/ja/automation-limits.md) | 人が見なければならないこと |
| [移植](docs/ja/porting.md)、[困ったとき](docs/ja/troubleshooting.md) | |

## 状態

バージョン0.1。確認済みのボードは1機種です。インタフェースは変わる可能性があります。

[MIT](LICENSE)。第三者の素材は含みません。模様も木も建物も、すべて計算で作っています。
