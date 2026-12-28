# 困ったとき

([English](../troubleshooting.md))。まず `python3 tools/cinema.py -C myproject doctor` を実行します。

| 症状 | 原因と対処 |
|---|---|
| `no board found` | データ線のあるUSBケーブルを使う。複数のボードがあるなら `ESPPORT=/dev/…`。Linuxでは利用者を `dialout` グループに入れる |
| ポートはあるが返事がない | チップのUSBが固まっている。書き込みの中断後に多い。抜き差しするか、BOOTを押しながらRESETを押し、BOOTを離して書き込み直す。Macなら触れずに復旧できる: `clang tools/usb_reset.c -framework IOKit -framework CoreFoundation -o build/usb_reset && build/usb_reset` |
| `ESP-IDF not found` | `IDF_PATH` を設定する。確認済みは5.5 |
| 画面が黒いが `boot` は出る | バックライトか液晶のピン。[移植](porting.md)を参照 |
| 起動時に素材の異常が出る | `bake` のあと、`--app` なしで `flash` |
| 縞、画素の誤り | `verify`。`wrong` が0より大きければ `lcdMHz` を下げる。0ならデータは正しいので、液晶の配線か、撮影したカメラのシャッターを疑う |
| 全体に遅い | `perf` の `moved` が0より大きければ、ほかの処理が内蔵RAMを使い、描画の作業領域がPSRAMへ追い出されている。自分の領域をPSRAMに置き、タスクのスタックを減らす |
| ドラッグすると端の物が欠ける | ベイカーがカメラを知らない。`L.camera` と `L.yawLimit` をファームウェアと同じにして焼き直す |
| モデルが黒い、穴がある | 三角形が裏向き。モデリングソフトで法線を反転する |
| `check` で `too many …` | エンジンの領域があふれた。実機では一部が描かれない。その視界の木か三角形を減らす |
| 題字が出ない | `pip install pillow`、または `uv` を入れる。書体は `CINEMA_FONT=/path/to/font.ttf` |
| エディタが古い | Shiftを押しながら再読み込み |
| `format.h` を変えたら絵が壊れた | すべて焼き直し、両方書き込む |
