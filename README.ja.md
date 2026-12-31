<p align="center">
  <img src="assets/icon/lamium-icon.svg" alt="Lamium icon" width="120">
</p>

<h1 align="center">Lamium</h1>

<p align="center">
  Minecraft Bedrock と LeviLamina Client のための、クライアント側の便利機能集です。<br>
  サーバー側のプラグインは要りません。一部の機能は、任意で入れるサーバー側を使います。
</p>

<p align="center">
  <a href="README.md">English</a> · 日本語 · <a href="README.zh-CN.md">简体中文</a> · <a href="README.zh-TW.md">繁體中文</a>
</p>

このページは英語の [README](README.md) から、入れ方と始め方を抜き出したものです。食い違うときは英語版が正しい内容です。

> [!NOTE]
> LeviMC、Mojang、Microsoft の公式製品ではなく、それらの承認や提携もありません。
> amatouhake が公開・保守し、責任を持つ独立したコミュニティプロジェクトです。

## 対応環境

- Lamium 0.12.0。0.x の初期リリースで、設定画面で「試験的」の印が付いた機能はまだ仕様が固まっていません。
- Minecraft Bedrock 1.26.60.05、LeviLamina Client 26.60.4 以降（26.60 系。LeviLauncher で入れる場合は 26.60.8 以降）、Windows x64。
- 確認していないゲームのバージョンでは、ゲームに依存する部分（暗視の明るさ、落下防止、つながるテクスチャ、設計図のゴーストなど）はバニラのままになります。どの機能が止まっているかは、設定画面、切り替え通知、ワールドに入ったときの通知で知らせます。

サーバーで使うとき: Lamium のほとんどはクライアント側だけで動き、サーバーには何も要りません。自動クリックや入力の補助のような自動化をサーバーで許すかどうかは、そのサーバーとあなたの間の決めごとです。サーバーで使う前にサーバーのルールを確かめてください。

0.12.0 より後では、一部の機能に、ワールドを動かしている側の Lamium も必要です（[サーバー側](docs/SERVER.md)、英語）。「コンテナをのぞく」、ウェイポイント・形状・設計図・地図の共有、プレイヤー一覧に出るほかの人の Ping、サーバーの TPS と MSPT です。自分のワールドと自分が開いたワールドでは、Lamium だけで使えます。専用サーバーには Lamium Server が必要ですが、まだリリースに入っていません。自分がワールドを開いている間は、Lamium を入れたゲストもコンテナの中身を見られます。`/lamium containers see off` で止められます。

## 入れ方

**LeviLauncher（おすすめ）**:

1. Minecraft 1.26.60.05 に LeviLamina Client 26.60.8 以降を入れたインスタンスを、現在のインスタンス（Current Instance）にします。
2. LeviLauncher のホーム画面で、Content Download の **LeviMC Mods** を開きます。
3. `Lamium` を検索して開きます。
4. **Install** を押します。前のバージョンは Versions タブにあります。
5. Minecraft を起動してワールドに入り、`L` で Lamium の設定画面を開きます。

更新と削除も LeviLauncher で行い、更新しても設定は残ります。LIP パッケージ名は `github.com/amatouhake/Lamium` です。LIP CLI はサーバー用のフォルダしか扱えない（lip 0.40 はクライアントのインスタンスを断る）ので、クライアントには LeviLauncher で入れます。

**LeviLamina を更新できないとき**: 入っている mod が `LeviLamina#client` を要求していて、LeviLauncher が LeviLamina を 26.60.7 より先に更新しない場合は、その mod を一度削除し（Lamium の設定は `mods/Lamium/config/` に残ります）、LeviLamina を更新してから入れ直します。

**ファイルを LeviLauncher でインポートする（初めて入れるときだけ）**: 0.12.0 より後のリリースには `Lamium-<version>-client-windows-x64.mcmod` も付きます。中身は ZIP と同じで、LeviLauncher の Mod 画面からインポートできる形式です。下の手順と同じ LeviLamina Client が入っていて、Lamium がまだないインスタンスで使います。この方法で入れると、LeviLauncher から更新は届きません。すでに Lamium があるところにはインポートしないでください。LeviLauncher 1.1.0 の「上書き」は `mods/Lamium/` フォルダを丸ごと置き換えるので、設定、サーバーのウェイポイントと地図、設計図が消えます。更新するときは、下のように ZIP をフォルダの上に展開します。

**ZIP から手で入れる（代わりの方法）**:

1. Minecraft 1.26.60.05 用の LeviLamina Client 26.60.4 以降を入れます。
2. [Releases](https://github.com/amatouhake/Lamium/releases) から `Lamium-<version>-client-windows-x64.zip` をダウンロードします。
3. `Lamium.dll` と `manifest.json` が `<instance>/mods/Lamium/` に入るように展開します。古いものの上に展開すれば `config/` は残るので、先にフォルダを消さないでください。0.2.0 から ZIP に `Lamium.pdb` は入っていません。シンボルは別のファイル（`Lamium-<version>-client-windows-x64.pdb.zip`）で、クラッシュの場所を読むときだけ使います。
4. Minecraft を起動してワールドに入り、`L` で Lamium の設定画面を開きます。

LeviMC Mods から入れたものと、ほかの方法を混ぜないでください。LeviMC Mods から入れた Lamium のフォルダに手でコピーすると、LIP のファイル記録が古いままになります。

**古いゲームバージョンから移るとき**: LeviLauncher のインスタンスごとに Lamium のデータは別で、新しいインスタンスは既定の設定から始まります。引き継ぐには、ゲームを閉じた状態で古いインスタンスの `mods/Lamium/config/`（設定、サーバーのウェイポイントと地図）と `mods/Lamium/schematics/` をコピーします。

設定は `mods/Lamium/config/` に保存され、ログは `mods/Lamium/logs/lamium.log` に書かれます。手で入れた場合、`mods/Lamium/` を丸ごと消すと設定とログも消えます。LeviLauncher からの削除は `config/` と `logs/` を残すので、入れ直すと設定が戻ります。それも消すには、削除のあとで `mods/Lamium/` を消します。

## 使い始める

ワールドの中かタイトル画面で `L` を押すと Lamium の設定画面が開きます。機能ごとにスイッチが一つあり、機能のキーでも切り替わります。変更はすぐ保存されます。Lamium のキーは Minecraft のキー設定には出ません。各機能の下か「ホットキー」で変えられ、新しく増えた操作は未割り当てで始まります。

- 全部の設定と、既定のキーと状態: [設定一覧](docs/settings/ja.md)
- 使い方と制限: [Features](docs/FEATURES.md)（英語）

## ゲームが起動しないとき（`ERR_LAUNCH_GAME`）

Lamium がなくても、LeviLamina を入れる前に一度起動したインスタンスでは、ローダーとランチャーがゲームを逆の順で書き換えて起動しなくなることがあります。最初の起動の前に LeviLamina を入れておけば避けられるはずです。直すには、ゲームを閉じた状態で `Minecraft.Windows.exe.orig` を `Minecraft.Windows.exe` に上書きコピーし、インスタンスのフォルダで `PeEditor.exe -mb --exe Minecraft.Windows.exe --inplace` を実行してから、LeviLauncher で起動します。古いファイルは控えを取っておいてください。

## 困ったとき

ほかの既知の問題は英語版の [Known issues](README.md#known-issues) にあります。報告や質問は [GitHub issues](https://github.com/amatouhake/Lamium/issues) へどうぞ（日本語で構いません）。セキュリティの問題は、リポジトリの Security タブから非公開で報告できます。
