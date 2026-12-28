# 移植

([English](../porting.md))。確認したのは Freenove FNK0104B だけです。以下はコードから導いたもので、試してはいません。

## 必要なもの

- **オクタルPSRAM 8MBのESP32-S3。** パック2つ、画面、作業領域で約7MB使います。ベクトル命令のコードはS3専用で、ESP32やC3では動きません。
- 複数シーンには**フラッシュ16MB**。1シーンなら約5MBです(プログラムと共通の模様で2MB、パックが最大2.8MB)。`partitions.csv` と、プロジェクトの `sdkconfig.defaults` の `CONFIG_ESPTOOLPY_FLASHSIZE` を変えます。

## チップが同じでピンが違う場合

```cpp
constexpr cinema::Board MINE = {.mosi = 11, .miso = 13, .sclk = 12, .cs = 10, .dc = 46, .backlight = 45,
                                .touchSda = -1, .touchScl = -1, .touchRst = -1, .lcdMHz = 40};
extern "C" void app_main() { cinema::run(MINE, cinema::cinema_shows()); }
```

`cinema.py verify` を実行します。液晶のメモリを読み返し、全画素を比べます。`wrong` が0でなければ `lcdMHz` を下げてください。確認済みのボードでは、80MHzはほぼ正しく見えながら画素が丸ごと欠けました。

## 別の液晶やタッチIC

`src/esp/display.h` の裏にある `src/esp/ili9341.cpp` や `ft6336.cpp` を差し替えます。エンジンは列を渡しますが、それは縦型液晶の行にあたります。走査位置を読めない液晶ではTEピンを使うか、画面の割れを受け入れます。

## 別の画面サイズ

320×240はコンパイル時の定数です(`format.h` の `SW`、`SH`)。数値を変えるだけでは足りません。帯の奥行きと色の作業領域を169KBの内蔵RAMに詰めてあり、時間も画素数に比例して増えます。

## 自前の `main`

コンポーネントはプログラム全体を占有しません。`engine_init()` と `engine_frame()` を自分で呼び、`core.h` の4つの `plat_` 関数を実装すれば、絵をどこへでも送れます。`host/sim.cpp` は94行でこれを行っています。
