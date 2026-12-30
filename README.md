# Wii U 開発サンプル

Docker とインターネット接続が必要です。各例はリポジトリのルートから実行します。Rust の初回ビルド時にはツールチェーンを自動取得します。

## 01・02 — Hello, world!（C / Rust）

```sh
docker run --rm --user "$(id -u):$(id -g)" \
  -v "$PWD/01-hello-world/wiiu-hello:/src" -w /src devkitpro/devkitppc make

docker run --rm --user "$(id -u):$(id -g)" \
  -v "$PWD/02-rust-hello-world:/src" -w /src devkitpro/devkitppc make
```

それぞれマウントしたディレクトリに `src.wuhb` が生成されます。

## 03 — SDL2 + egui

共通コードを使うため、リポジトリ全体をマウントします。

```sh
docker run --rm --user "$(id -u):$(id -g)" \
  -v "$PWD:/src" -w /src/03-hybrid-sdl devkitpro/devkitppc make
```

出力先は `03-hybrid-sdl/03-hybrid-sdl.wuhb` です。

## 04 — TRST57U レシート印刷

```sh
docker run --rm --user "$(id -u):$(id -g)" \
  -v "$PWD/04-trst57u:/src" -w /src devkitpro/devkitppc \
  sh -ec '"$DEVKITPRO/portlibs/wiiu/bin/powerpc-eabi-cmake" -S . -B build && cmake --build build'
```

`04-trst57u/` 内の `build/trst57u.wuhb`、`receipt.rts`、`message.txt` を SD カードの `wiiu/apps/trst57u/` にコピーします。A ボタンで印刷、X ボタンで用紙をカットします。

## 同梱ライブラリ

`third-party/` の egui・epaint は [egui 0.33.3](https://github.com/emilk/egui/tree/0.33.3) を Wii U 向けに変更したものです。[MIT ライセンス](third-party/LICENSE-MIT) を同梱しています。
