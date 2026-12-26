<div align="center">

<img src="icons/worldclock-256.png" width="120" alt="World Clock Gadget">

# World Clock Gadget

**複数のタイムゾーンをデスクトップに常駐表示する、軽量な Windows ガジェット**

Windows 7 のデスクトップガジェット風。半透明パネルに世界各都市の時刻を並べ、
DST（サマータイム）は Windows 自身のタイムゾーンに従います。

[English](README.md) · [インストール](#インストール) · [使い方](#使い方) · [設定](#設定) · [ビルド](#ソースからビルドする)

<img src="docs/digital-horizontal.png" width="620" alt="デジタル表示・横並び">

</div>

---

## 特長

- 🌍 **複数都市を同時表示** — IANA 名で指定し、時差と **DST は Windows 自身のタイムゾーン**から計算（タスクバーの時計と同じデータで、Windows Update で更新されます）
- 🕘 **デジタル / アナログ** 表示 — アナログは**午前=白い文字盤 / 午後=黒い文字盤**で昼夜が一目瞭然
- ↔️ **縦並び / 横並び** レイアウト
- 📅 **日付の書式を自由に指定** — `2026年8月4日 (火)` から `2026-08-04` まで
- 🪶 **軽量常駐** — 常駐プロセスは C++/Win32/Direct2D 製（exe 400KB・.NET 不要）
- 🎨 **半透明・フレームレス** — ドラッグで移動、不透明度をスライダーで調整
- 🪟 **覆われ得る常駐** — 既定では最前面固定にせず、タスクバー・Alt-Tab にも出ない
- ⚙️ **Windows 11 風の設定アプリ** — Fluent デザイン、元に戻す / OK / キャンセル / 適用
- 🚀 **Windows 起動時の自動開始**（管理者権限不要）
- 🌐 **日本語 / 英語の UI** — Windows の表示言語に合わせて自動で切り替え

<div align="center">
<img src="docs/digital-vertical.png" height="300" alt="デジタル・縦並び">
&nbsp;&nbsp;
<img src="docs/analog-horizontal.png" height="300" alt="アナログ・横並び">
</div>

---

## インストール

### インストーラー（推奨）

1. **[Releases から `WorldClockGadget-Setup.exe` をダウンロード](../../releases/latest)**
2. ダブルクリックして実行

それだけです。以下の点にご注意ください。

- **管理者権限は不要**です（`%LOCALAPPDATA%\Programs\WorldClockGadget` にユーザー単位でインストール）
- **.NET のインストールは不要**です（設定アプリにランタイムを同梱）
- インストール中に「デスクトップアイコンの作成」を選べます
- Windows 起動時の自動開始は、設定アプリの「Windows 起動時に自動的に開始する」で切り替えます。1.2.0 までのインストーラーで自動開始を選んでいた場合、アップグレード時にそのショートカットは削除されるので、設定アプリでオンにし直してください

> [!NOTE]
> 署名されていない個人開発アプリのため、初回起動時に **Microsoft Defender SmartScreen** の
> 警告が出ることがあります。その場合は「詳細情報」→「実行」で進めてください。

### 動作環境

| 項目 | 要件 |
|---|---|
| OS | Windows 10 (1809+) / **Windows 11 推奨** |
| アーキテクチャ | x64 |
| ランタイム | **不要**（本体は依存なし・設定アプリは .NET 同梱） |

> Windows 11 22H2 以降では設定アプリに Mica（すりガラス）効果が適用されます。
> Windows 10 では通常の背景で描画されます（機能は同じ）。

### アンインストール

次のいずれからでも実行できます。

1. **設定 > アプリ > インストールされているアプリ** の「World Clock Gadget」
2. **スタートメニュー** の「World Clock Gadget をアンインストールする」
3. インストールフォルダの `unins000.exe`

実行中でも自動的にアプリを終了して削除します。最後に**設定ファイルを残すか削除するか**
確認するので、「いいえ」を選べば再インストール時に都市や表示設定がそのまま復元されます。

---

## 使い方

| 操作 | 動作 |
|---|---|
| **ドラッグ** | ガジェットを移動（位置は自動保存され、次回起動時に復元） |
| **右クリック** | メニュー：設定… / 常に最前面 / 位置を固定 / 終了 |

既定では**他のウィンドウに覆われる**ようになっています（Windows 7 の純正ガジェットと同じ挙動）。
常に見えるようにしたい場合は、右クリックメニューまたは設定から「常に最前面」を有効にしてください。

タスクバーや Alt-Tab には表示されません。終了するには右クリック →「終了」を使います。

---

## 設定

ガジェットを**右クリック → 「設定…」** で設定アプリが開きます。

<div align="center">
<img src="docs/settings.png" width="460" alt="設定アプリ">
</div>

### ボタンの動作

設定はファイルに保存され、ガジェットがそれを監視して即座に反映します。
そのため「適用」＝「保存」＝「反映」が同時に起こります。

| ボタン | 動作 |
|---|---|
| **元に戻す** | この画面での変更をすべて取り消し、開いた時点の設定を保存してガジェットに反映する。画面は閉じない |
| **OK** | 保存してガジェットに反映し、ウィンドウを閉じる |
| **キャンセル** | 保存せずに閉じる。適用済みの変更はそのまま残る |
| **適用** | 保存してガジェットに反映するが、閉じない |

不透明度やサイズを変えて **適用** を押すと、実際の見た目を確認できます。
何度適用しても、画面を閉じるまでは **元に戻す** で一度に取り消せます。
未適用の編集も破棄され、自動起動の設定も戻ります。ガジェットの右クリックメニューで
切り替えた「常に最前面」と「位置を固定」はそのまま残ります。

**元に戻す** は、この画面で適用した変更が残っているときだけ使えます。
開いたときに既存の `config.json` を読み込めなかった場合は使えません。

### 設定できる項目

- **都市** … 追加・削除・並べ替え。主要都市の一覧から選ぶか、IANA 名（例 `Asia/Tokyo`）を直接入力
- **表示モード** … デジタル / アナログ
- **並べ方** … 縦並び / 横並び
- **12/24時間表示**、**日付・曜日の表示**、**秒の表示**
- **日付の書式** … プリセット＋自由入力（下記）
- **サイズ** … 小 / 中 / 大
- **不透明度** … 10〜100%
- **常に最前面**、**位置を固定**、**Windows 起動時に自動的に開始**

### 日付の書式

設定アプリのプリセットから選べるほか、独自の書式も入力できます（ライブプレビュー付き）。

| トークン | 意味 | 例 |
|---|---|---|
| `yyyy` / `yy` | 年（4桁 / 2桁） | `2026` / `26` |
| `MMMM` / `MMM` | 月名（英語フル / 略） | `August` / `Aug` |
| `MM` / `M` | 月（2桁 / 数値） | `08` / `8` |
| `dddd` / `ddd` | 曜日（英語フル / 略） | `Tuesday` / `Tue` |
| `dd` / `d` | 日（2桁 / 数値） | `04` / `4` |
| `aaaa` / `aaa` | 日本語の曜日 | `火曜日` / `火` |

上記以外の文字（`年` `月` `日` `/` `-` 空白など）はそのまま表示されます。

```
"yyyy年M月d日 (aaa)"  →  2026年8月4日 (火)
"ddd, MMM d"          →  Tue, Aug 4
"yyyy-MM-dd"          →  2026-08-04
```

### 設定ファイルの場所

`%APPDATA%\WorldClockGadget\` に保存されます。手で編集しても即座に反映されます。

```jsonc
// config.json — 設定アプリが所有
{
  "cities": [
    { "label": "Tokyo",    "tz": "Asia/Tokyo" },
    { "label": "New York", "tz": "America/New_York" }
  ],
  "displayMode": "digital",   // "digital" | "analog"
  "layout": "vertical",       // "vertical" | "horizontal"
  "hourFormat": 24,           // 12 | 24
  "showDate": true,
  "dateFormat": "ddd, MMM d",
  "showSeconds": false,
  "size": "medium",           // "small" | "medium" | "large"
  "opacity": 85,              // 0-100
  "alwaysOnTop": false,
  "lockPosition": false,
  "launchAtStartup": false,
  "theme": "dark"
}
```

`state.json` にはウィンドウ位置が保存されます（ガジェット本体が所有）。

---

## ソースからビルドする

### 必要なもの

- **Visual Studio 2022 / 2026** — C++ デスクトップ開発ワークロード（MSVC v14.3x 以降、Windows SDK）
- **[.NET 10 SDK](https://dotnet.microsoft.com/download/dotnet/10.0)** — `winget install Microsoft.DotNet.SDK.10`
- **[Inno Setup 6](https://jrsoftware.org/isdl.php)**（インストーラーを作る場合のみ）— `winget install JRSoftware.InnoSetup`

### ビルド

```bat
build_all.cmd
```

`dist\` に両方の実行ファイルが並んで出力されます（この配置により、ガジェットの
「設定…」メニューから設定アプリを起動できます）。

```bat
make_installer.cmd
```

`dist_installer\WorldClockGadget-Setup.exe` を生成します（単一ファイル、約50MB）。
インストーラーは .NET ランタイムを同梱するため、インストール済みの設定アプリはビルドした時点のランタイムを使い続けます。
.NET のセキュリティ更新が出たら、SDK を更新してからインストーラーを作り直し、配布し直してください。

個別にビルドする場合:

```bat
build_clock.cmd                        REM C++ ガジェット本体のみ
dotnet build src\settings -c Release   REM 設定アプリのみ
```

ガジェットは、VC++ 再頒布可能パッケージのない環境でも動くよう CRT を静的リンクしています。
`build_all.cmd`・`make_installer.cmd`・`build_clock.cmd` は、ビルドしたガジェットが動的 CRT
（`VCRUNTIME140.dll` など）を import していないことを `tools\check-static-crt.cmd` で確かめ、
import していればエラーで止まります。

### 計測（開発者向け）

ガジェットは 1 秒に 1 回しか描画しないため、数分間のプロセス CPU 時間を比べても差はノイズに
埋もれます。描画まわりの変更はベンチマークで、メモリは計測スクリプトで測ります。

```bat
run_bench.cmd                  REM フェーズごとの所要時間の表
run_bench.cmd --frames 300     REM 1 行あたりのフレーム数を増やす
```

`WorldClockBench` は、非表示の layered window に対して本物の Renderer を動かし、合成時刻を
1 フレームごとに 1 秒進めて描画します。表の 1 行が 1 つの設定です（デジタル/アナログ × 縦/横 ×
秒表示 × サイズ × DPI 96/144/192 × 4/8 都市）。各行には、描画面のサイズ、`UpdateFrame`・
`BeginDraw`〜`GetDC`（ラスタライズを含む）・`CopyPixels`・提示（`UpdateLayeredWindow`・
`ReleaseDC`・`EndDraw`）それぞれの中央値と p95、1 フレームあたりの `operator new` の回数、
1 フレームあたりの CPU サイクル（全スレッドの合計 / 描画スレッドのみ）が出ます。時間は描画
スレッドから見た所要時間なので、ほかのスレッドに任せた仕事は CPU サイクルの列にしか表れません。
計測用のフックはベンチ用にビルドした `Renderer.cpp`（`WORLDCLOCK_BENCH`）にしかなく、製品版の
exe には影響しません。

**ゴールデンバッファ** — 描画系の変更では、出力が変わってはいけません。ベンチは、固定の時刻と
設定で描いたバッファ（アルファを含む事前乗算 BGRA。`UpdateLayeredWindow` に渡すものそのもの）を
保存し、バイト単位で比較します。出力はインストール済みのフォントや DirectWrite に依存するため、
ゴールデンはリポジトリに入れません。`main` で生成し、作業ブランチで比較します。

```bat
git checkout main
run_bench.cmd --write-golden   REM build\golden\*.bgra に保存
git checkout <作業ブランチ>
run_bench.cmd --check-golden   REM 不一致なら終了コード 1、*.actual.bgra を出力
```

**差分描画の検査** — 通常のフレームでは、各都市の時刻の行（アナログでは盤面）だけを描き直します。
`run_bench.cmd --check-incremental` は、ゴールデンと同じ設定ごとに、差分で描くものと毎フレーム
全面を描くものを並べて動かし、毎フレームのバッファをバイト単位で比べます。時刻は、日付の
変わり目、正午、数日後への跳躍、時刻の巻き戻しをまたぎます。ゴールデンは不要です。不一致があれば
終了コード 1 で終わり、両方のフレームを `build\golden` に `*.incremental.bgra` / `*.full.bgra`
として出力します。

**書式の作成失敗の検査** — `run_bench.cmd --check-format-failure` は、ゴールデンと同じ設定ごとに、
DirectWrite の書式の作成をわざと失敗させます。そのうえで、設定の再読み込みと DPI の変更を行い、
次のことを確かめます。両方が失敗を返すこと、次のフレームが直前のフレームとバイト単位で一致すること、
失敗をやめたあとに設定を適用できること。ゴールデンは不要です。

**解放の検査** — ガジェットは、ロック・消灯・切断で見えない状態が 1 分続くと、デバイス・描画面・
盤面キャッシュを解放します。`run_bench.cmd --check-release` は、ゴールデンと同じ設定ごとにこれらを
解放し、その間に設定と DPI を変え（どちらもデバイスを作り直してはいけません）、数日後の時刻で
再開します。そのうえで、作り直した最初のフレームと次の差分フレームを、解放しなかった Renderer の
フレームとバイト単位で比べます。解放を 20 回繰り返してハンドルが増えないことも確かめ、再生成の
時間を表示します。ゴールデンは不要です。`run_bench.cmd --measure-release analog`（または `digital`）は、
1 回の解放で減る Private Bytes を新しいプロセスで測ります。1 つのプロセスで Renderer を続けて動かすと
ヒープの状態がばらつき、差が見えなくなるためです。数回実行して中央値を取ってください。

**全面再描画の後の Trim** — デジタル表示で、どの都市の定常フレームも角丸の角を描き直さないとき、
ガジェットは全面再描画のたびに WARP の Trim を呼びます。角丸の背景のために確保したメモリは、
次の全面再描画まで使われないためです。`run_bench.cmd --measure-trim digital`（Trim しない
`analog` も指定できます）は、起動後と、その後の全面再描画の後の Private Bytes を表示し、全面再描画の
時間を Trim の有無で比べます。`--skip-trim` を付けると、同じ手順を Trim なしで実行します。それぞれ
数回実行して、中央値を比べてください。ベンチにはガジェットと同じマニフェストを埋め込んでいます。
既定のヒープでは WARP が解放したメモリがコミットされたまま残り、この計測でも `--measure-release` でも
減少が見えないためです。

**常駐時のフットプリント** — ガジェットを起動して 5 分置き、1 分おきに 3 回採取して、
中央値を比べます。

```powershell
.\tools\measure-footprint.ps1             # Private / ワーキングセット / スレッド / ハンドル / CPU ms/s
.\tools\measure-footprint.ps1 -Modules    # ロード済み DLL の一覧も出す
```

---

## アーキテクチャ

**意図的に2プロセス構成**を採っています。これは本プロジェクトの中核的な設計判断です。

| コンポーネント | 技術 | 役割 | 常駐 |
|---|---|---|---|
| **WorldClockGadget** | C++20 / Win32 / Direct2D / DirectWrite | 時計を描画して常駐する唯一のプロセス | ○ |
| **WorldClockSettings** | C# / .NET 10 / WPF + [WPF-UI](https://github.com/lepoco/wpfui) | 設定を編集。閉じたら終了 | × |

### なぜ分けるのか

「常時の消費を最小に」と「Windows 11 設定アプリ級のモダンな見た目」は、
同一フレームワーク内では両立しません。前者は生の C++/Win32 を、後者は WinUI/Fluent 系を要求します。

常駐するのは本体だけなので、**本体を軽量な C++ に保ち、モダンな UI は「たまに開く別プロセス」に
隔離する**ことで両立させています。設定アプリは開いている間だけ数十MBを使いますが、
それは常駐コストには乗りません。

### プロセス間の連携

高速な IPC は持たず、**ファイル経由**で連携します。

```
設定アプリ ──書き込み──> config.json ──ファイル監視──> ガジェット本体（再読込・即反映）
ガジェット本体 ──書き込み──> state.json（ウィンドウ位置）
```

書き手が競合しないよう、**ファイルを役割で分離**しています（`config.json` は設定アプリが、
`state.json` は本体が所有）。設定アプリは一時ファイル経由の**アトミックな書き込み**を行い、
本体は `ReadDirectoryChangesW` で変更を検知します。

### 実装上のポイント

- **半透明・丸角・滑らかな縁** — Direct2D で **GDI 互換の事前乗算 BGRA ビットマップ**に描画し、
  その DC を `UpdateLayeredWindow` に渡して per-pixel alpha 合成。
  （`ID2D1DCRenderTarget` だと**アルファが失われて全透明になる**ため使っていません）
- **ソフトウェア描画のスレッド** — Direct3D 11 の WARP デバイスを自前で作り、
  `D3D11_CREATE_DEVICE_SINGLETHREADED | D3D11_CREATE_DEVICE_PREVENT_INTERNAL_THREADING_OPTIMIZATIONS`
  で WARP のワーカースレッドを止めています。1 秒に 1 回の描画のために常駐していた十本前後の
  スレッドとそのメモリがなくなり、1 フレームの CPU サイクルも減ります
- **DST の正確性** — 都市は IANA 識別子で保存し、CLDR の対応表（`tools/gen-windows-zones.ps1`）で
  Windows のタイムゾーンに変換して、その年の規則（Dynamic DST を含む）で計算します。タスクバーの時計と
  同じレジストリのデータで、Windows Update で更新されます。`std::chrono` のタイムゾーンは使いません。
  MSVC はそれを `icu.dll` の ICU のデータから作りますが、そのデータは tz 2022g のまま更新されていないためです
- **レイアウトの安定性** — テキスト幅は「最も広い数字」で測定するため、
  秒が進んでもパネル幅がガタつきません
- **Per-Monitor DPI v2** — 本体・設定アプリとも対応
- **更新間隔** — 既定は分単位（`showSeconds` が真のときのみ毎秒）で CPU 負荷を最小化
- **静的CRT リンク** — 動的CRT だと配布先に VC++ 再頒布可能パッケージ（**管理者権限が必要**）が
  要るため、`/MT` で静的リンクして依存をなくしています

### プロジェクト構成

```
src/clock/                  C++ ガジェット本体
  main.cpp                    エントリポイント（wWinMain のみ）
  GadgetWindow.{hpp,cpp}      ウィンドウ・メニュー・ドラッグ・タイマー・ファイル監視
  Renderer.{hpp,cpp}          Direct2D 描画（デジタル / アナログ）
  TimeEngine.{hpp,cpp}        Windows のタイムゾーンによる時差 / DST 計算
  WindowsZoneMap.{hpp,cpp}    IANA → Windows のゾーン対応表（CLDR から生成）
  Config.{hpp,cpp}            config.json / state.json の読み書き
  Startup.{hpp,cpp}           自動起動の登録・解除
  json.hpp                    依存なしの最小 JSON パーサ
  bench/                      描画ベンチマークとゴールデンバッファ（run_bench.cmd）
src/settings/               C# WPF 設定アプリ
tools/                      開発用スクリプト（常駐時のフットプリント計測、静的 CRT の確認）
installer/                  Inno Setup スクリプト
icons/                      アプリアイコン
```

---

## 今後の予定

必要に応じて追加を検討している機能です。

- [ ] 色・テーマのカスタマイズ（現在は「暗い半透明＋明色テキスト」の1テーマ）— [#106](https://github.com/kaito2001-osaka/world-clock-widget/issues/106)
- [ ] ガジェットの複数インスタンス（現在は1パネルに複数都市）— [#107](https://github.com/kaito2001-osaka/world-clock-widget/issues/107)

## ライセンス

[MIT License](LICENSE) © 2026 Kaito Ito

アイコンは [Claude](https://claude.ai) Design により作成されました。
