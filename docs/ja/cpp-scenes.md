# C++のシーン

動く物のある風景は scene.json で足ります。何かに反応させる、独自の法則で動かす、違う見た目にするときにC++を書きます。`examples/four_seasons` にすべての例があります。([English](../cpp-scenes.md))

## プロジェクトの構成

```
main/shows.cpp     cinema_shows(): シーンの一覧
main/cameras.h     カメラの関数。ファームウェアとベイカーが共用
main/looks.h       光
bake/bake.cpp      パックごとに1関数。最後に bake_main()
scenes/*.json      混ぜてもよい
titles.json        {"spring": ["春暁", "しゅんぎょう"]}
```

## 焼く側

```cpp
#include "../main/cameras.h"
#include "bake.h"
#include "japan.h"
using namespace cinema; using namespace cinema::bake;

static bool lake(const char *name, const char *dir) {
  Land L;
  L.begin(name, MY_LOOK, 5, [](float x, float z) {
    const float d = hypotf(x - 128, z - 128) / 70;
    return mix(1.2f, (d - 1) * 8, edge_fade(x, z)); // m。0より下が水
  });
  const int pine = L.pine(5, 7, 700);
  torii(L.mesh, V(128, -.2f, 96), 0, 1.5f);
  L.plant(4000, {pine}, .8f, 1.2f, 5, [](float, float, float h) { return h > 1 ? .6f : 0.f; });
  L.camera = [](float t) { Camera c; lake_camera(t, c); return c; };
  L.yawLimit = 1;
  return L.write(dir);
}
int main(int c, char **v) { return bake_main(c, v, {{"lake", lake}}); }
```

**`L.camera` には、必ずファームウェアと同じ関数を設定してください。** 見えない三角形の削除はこれが頼りです。カメラを変えたら焼き直します。以前見えなかった物が欠けている可能性があるためです。

全項目の説明は `bake.h` にあります。`L.mesh.begin(中心, 半径, 1, 番号)` で番号を1以上にすると、シーンが動かせるメッシュになります。

## 実機側

```cpp
struct Lake : Scene {
  Drift petals;
  Lake() { look = &MY_LOOK; yawLimit = 1; }
  void enter(const uint8_t *) override { petals.enter(PETALS); }
  void camera(float t, Camera &c) override { lake_camera(t, c); }
  void update(float, float dt) override { if (g_rng.f() < dt * .2f) ripple(120, 90, .5f); }
  void animate(float t, float dt) override {
    petals.draw(t, dt);
    if (const MeshObj *o = find_mesh(1)) mesh(*o, o->cx, .04f * sinf(t), o->cz, .1f * t);
  }
  void tap(float dx, float dz) override { gust(1); }
};
static Lake s_lake;
static const Show SHOWS[] = {{&s_lake, "lake", {200, 180, 190}}, {nullptr, "village", {20, 30, 50}}}; // 2つ目は scene.json
cinema::ShowList cinema::cinema_shows() { return {SHOWS, 2}; }
```

- `camera()` は `t` だけの関数にし、止めないこと。周期の揃わない、ゆっくりした正弦波の和にします。
- `animate()` は木の描画と並行して動き、使える時間は約1ミリ秒です。`kit.h` に花びら、落ち葉、雪、蛍、花火があります。
- `update()` と `animate()` でメモリを確保しない。`enter()` で `plat_big()` を使います。返却はできないので、ポインタを使い回します。
- 画素ごとに読むものは、フラッシュではなくPSRAMか内蔵RAMに置きます。

## すべて自分で描く

`look` を空のままにして `render()` を実装します。渡されるのは320列×240行のフレームバッファで、**列ごと**に並び、画素はバイト順を入れ替えたRGB565です。`plat_parallel(n, fn)` で両コアに仕事を配れます。`examples/four_seasons/main/koi.cpp` は `surface.h` を使った、波・屈折・集光のある池で、23fpsで動きます。データは `RawPack` で用意します。
