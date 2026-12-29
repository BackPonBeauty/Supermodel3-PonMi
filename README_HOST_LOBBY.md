# 🎮 Supermodel3-PonMi — ホストとロビーの使い方

ホストの画面もロビーも、`supermodel.exe` の中にあります。
PonLuncher や StreamReceiver は使いません。

> Build 20261230

---

## 📋 3 つの画面

| 画面 | 開き方 | 使う人 |
|---|---|---|
| **ONLINE LOBBY** | 設定画面の **LOBBY** ボタン、または `supermodel.exe -lobby` | 遊びに行く人（クライアント） |
| **NETPLAY HOST** | 設定画面の **HOST** ボタン、または `supermodel.exe -host` | 1 台の筐体で 2 人で遊ぶゲームのホスト |
| **SPIKEOUT HOST** | `supermodel.exe -spikehost`（設定画面のボタンは 20261228 でなくなりました） | スパイクアウト FE の 1〜8 リンクのホスト |

- 設定画面の下のボタンは、**LAUNCH / LOBBY / HOST** の順に並んでいます。
- HOST は、設定画面を閉じて、ホストの画面として開き直します。
- ホストの画面は、1 台の PC で 1 つだけ開けます。
- クライアントはどちらのホストでも同じで、ONLINE LOBBY から入ります。

---

## 🔑 はじめに：Discord ログイン

ホストを始めるにも、ロビーで席に入るにも、一人で遊ぶにも、Discord でのログインが必要です（20261229 から）。
決められた Discord サーバーのメンバーだけが使えます。

- 画面の **DISCORD** の欄から、ログインします。
- ログインすると、名前と `(server member)` が出ます。
- Discord のトークンはホストに送られません。小さなサーバーがメンバーかどうかを確かめて、そのホストとその席だけに使える 1 回きりの入場券を出します。

---

## 🕹️ ONLINE LOBBY（クライアント）

1. 設定画面の **LOBBY** を押します。
2. ホストの一覧が出ます（Firebase から自動で読みます。IP アドレスを打つ必要はありません）。
   - 名前の後ろの数字は ping（ms）です。60 未満は緑、120 未満は黄、それより上は赤です。
3. あいている席を選びます。
   - パスワードのあるホストは、パスワードを入れます。
   - 見るだけなら **WATCH** を押します（1 つのホストに 4 人まで）。
4. **JOIN** を押すと、ゲームが始まります。

### 必要な ROM

- **NETPLAY のゲーム** と **スパイクアウトの NETLINK の席**：そのゲームの ROM が自分の `Roms` フォルダに必要です。ゲームは自分の PC で動きます。
- **スパイクアウトの STREAM の席**：ROM はいりません。ホストから映像が届きます。
- **WATCH**：そのゲームの ROM が必要です。

### 遊んでいる間のキー

| キー | はたらき |
|---|---|
| **F2** | 画面効果（スパイクアウト）。押すたびに、全部あり → 左だけありの比較 → なし |
| **F3** | フレームレートと遅れの表示（オン／オフ） |
| **F4** | 名前タグ（スパイクアウト）。押すたびに、全員＋敵 → 自分以外＋敵 → 敵だけ → ボスだけ → なし。はじめは「なし」 |
| **Tab** | 名前タグの名前だけをオン／オフ。HPバーは残ります（STREAM の席では使えません） |

---

## 🖥️ NETPLAY HOST

1 台の筐体で 2 人で遊ぶゲームを、インターネットの 2 人で遊ぶためのホストです。

### 画面の項目

| 項目 | 説明 |
|---|---|
| **DISCORD** | ログインと、メンバーかどうかの確認 |
| **HOST NAME** | ロビーに出る名前。**英字と数字だけ**（A-Z, 0-9）。入れないと START できません |
| **PASSWORD** | 空にすると、だれでも入れる部屋になります |
| **GAME** | `Roms` フォルダの中の、2 人で遊べるゲームから選びます |
| **NET BUFFER** | 入力を待つフレームの数。大きいほど遅れは増えますが、回線が揺れても止まりにくくなります |
| **SHOW CONSOLE** | ゲームのコンソール（ログの窓）を出す |
| **POST TO DISCORD** | ホストの席の様子を Discord のチャンネルに書く |
| **1P / 2P** | 入っている人の Discord 名。だれもいないと `OPEN TO THE LOBBY` |
| **KICK** | その席の人を外す |

### 始め方

1. Discord でログインします。
2. HOST NAME を入れて、GAME を選びます。
3. **START** を押すと、ゲームが始まって、ロビーに出ます。
4. 終わるときは **STOP** を押します。**EXIT** でホストの画面を閉じます。

- 見るだけの人（WATCH）は、4 人まで入れます。

---

## 👊 SPIKEOUT HOST（1〜8 リンク）

スパイクアウト FE のリンクを、この画面から立ち上げます。
PonLuncher の **LUNCH** と同じことをします。

### 用意するもの

```
PonMi\
  00\supermodel.exe     ← ここで supermodel.exe -spikehost を開く
  01\supermodel.exe     ← 筐体 1（MASTER）
  02\supermodel.exe     ← 筐体 2
  …
  08\supermodel.exe     ← 筐体 8
```

- **STANDALONE** がオン（はじめの設定）なら、01〜08 は使いません。この画面を開いたフォルダの `supermodel.exe` だけで、全部の筐体を動かします。
- STANDALONE がオフなら、01〜0N の筐体の数だけ、`supermodel.exe` と `Config\Supermodel.ini` が必要です。
- ROM は `Roms\spikeofe.zip` です。

### 画面の項目

| 項目 | 説明 |
|---|---|
| **HOST NAME / PASSWORD** | NETPLAY HOST と同じ |
| **LINKS** | 筐体の数（1〜8）。はじめは 4 |
| **NET BUFFER** | NETLINK の席の入力を待つフレームの数 |
| **CODEC** | STREAM の映像（H264 / H265） |
| **ENCODER** | 映像を作るもの（AUTO / NVENC / FFMPEG）。FFMPEG は CPU で作ります |
| **ROUTE / ROUTE2 / ROUTE3** | BOT の進むルート（ROUTE：FRONT MALL / BACK MALL / FRONT SHIP / BACK SHIP、ROUTE2：OTHER SIDE / TOY SHOP、ROUTE3：COURTYARD / DIRECT） |
| **BOT OPENS GATE** | BOT が扉を開けてよいか（全部の席が BOT のときは、いつもオン） |
| **BOT RANDOM CHAR** | BOT がコンティニューのときにキャラを選び直す |
| **BUILT-IN BOTS** | 最後のほうに並んだ BOT の席を、筐体 1 の中で動かす（その分の筐体は起動しない） |
| **BOT CONTINUE** | その BOT が、やられたあとコンティニューするか、抜けるか |
| **STANDALONE** | このフォルダの `supermodel.exe` だけで全部の筐体を動かす |
| **HEADLESS BOT/NL** | BOT と NETLINK の筐体を、窓なしで動かす |
| **MINIMIZE STREAM** | STREAM の筐体の窓を最小化して始める |
| **SHOW CONSOLE** | 筐体のコンソールを出す |
| **POST TO DISCORD** | 席の様子を Discord のチャンネルに書く |

### SLOTS（筐体ごと）

| MODE | 説明 | 横の選択 |
|---|---|---|
| **STREAM** | ネットの人が映像で遊ぶ席（ROM なしで入れる） | だれもいない間に動く BOT |
| **LOCAL** | この PC のパッドで遊ぶ席 | ― |
| **BOT** | BOT が遊ぶ席 | BOT のキャラ |
| **NETLINK** | ネットの人が自分の ROM で遊ぶ席（遅れが少ない） | だれもいない間に動く BOT |
| **REMOTE** | 入る人が STREAM（映像）か NETLINK（自分の ROM）かを選べる席 | だれもいない間に動く BOT |

- MODE のはじめは NETLINK です。
- ネットの席には、入っている人の Discord 名が出ます（5 秒ごとに読みます）。だれもいないときは `OPEN TO THE LOBBY` です。
- **KICK** で、その席の人を外せます。

### START でしていること

1. 次のことを確かめます。どれかがだめなら、何も変えずに理由を出します。
   - `Roms\spikeofe.zip` がある
   - 01〜0N に `supermodel.exe` と `Config\Supermodel.ini` がある
   - その筐体がまだ動いていない
2. STANDALONE がオフのとき、各筐体の NVRAM（`0N\NVRAM\spikeofe.nv`）の COMM ID を合わせます。
   - 1 リンクなら SINGLE、2 リンク以上なら 01 が MASTER、残りが SLAVE です。
   - 変えたときは、元のファイルを `.bak_日時` で残します。
3. 01〜0N を 0.2 秒おきに起動します。
   - 各筐体の ini は書き換えません。設定は起動の引数で渡します。

### 止め方

- **STOP**：筐体に閉じるよう頼んで、8 秒たっても閉じなければ強制終了します。
- **EXIT**、またはホストの画面を閉じる：動いている筐体も一緒に閉じます。

---

## 🔌 ポート（UDP）

席 n（1〜8）のポートは `55000 + (n − 1) × 4` から 4 つです（入力、セッション、映像、音）。
多くの家では UPnP で自動で開くので、ルーターの設定はいりません。
WATCH は TCP 55034 を使います。

---

## ⚠️ うまくいかないとき

| 出ること | 見るところ |
|---|---|
| `LOG IN WITH DISCORD (SERVER MEMBERS ONLY) TO START A HOST.` | Discord でログインしてください |
| `TYPE A HOST NAME TO START.` | HOST NAME を入れてください（英字と数字だけ） |
| `NO GAME FOR TWO PLAYERS ON ONE CABINET WAS FOUND IN THE ROM FOLDER.` | `Roms` フォルダに、2 人で遊べるゲームの ROM を入れてください |
| `WATCHING NEEDS THE ROM: …` | そのゲームの ROM を `Roms` フォルダに入れてください |
| `SLOT n closed by itself` | その筐体が自分で閉じました。SHOW CONSOLE をオンにして、ログを見てください |
