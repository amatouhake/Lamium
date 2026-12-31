<p align="center">
  <img src="assets/icon/lamium-icon.svg" alt="Lamium icon" width="120">
</p>

<h1 align="center">Lamium</h1>

<p align="center">
  為 Minecraft 基岩版與 LeviLamina Client 打造的用戶端實用功能合集。<br>
  不需要伺服器端外掛；少數功能會用到選用的伺服器端部分。
</p>

<p align="center">
  <a href="README.md">English</a> · <a href="README.ja.md">日本語</a> · <a href="README.zh-CN.md">简体中文</a> · 繁體中文
</p>

本頁摘自英文 [README](README.md) 的安裝與入門部分；如有出入，以英文版為準。本頁並非母語者所寫，歡迎指正用詞（見 [TRANSLATING.md](docs/TRANSLATING.md)）。

> [!NOTE]
> 本專案不是 LeviMC、Mojang 或 Microsoft 的官方產品，也未獲其認可或與其關聯。
> 這是由 amatouhake 發布、維護並負責的獨立社群專案。

## 支援環境

- Lamium 0.12.0。這是 0.x 的早期版本，設定畫面中標有「實驗」的功能仍在調整。
- Minecraft 基岩版 1.26.60.05，LeviLamina Client 26.60.4 或更新（26.60 系列；透過 LeviLauncher 安裝需 26.60.8 或更新），Windows x64。
- 在 Lamium 尚未驗證的遊戲版本上，依賴遊戲的部分（例如夜視的亮度、偽潛行、連接材質、藍圖的虛影方塊）會維持原版。設定畫面、切換提示與進入世界時的提示會說明哪些功能已暫停。

在伺服器上使用時：Lamium 的絕大部分只在你的用戶端上運作，伺服器無需安裝任何東西。伺服器是否允許自動點擊或輸入輔助等自動化操作，取決於伺服器與你之間的約定。在伺服器上使用之前，請先確認該伺服器的規則。

0.12.0 之後，少數功能還需要執行世界的一方也有 Lamium（[伺服器端部分](docs/SERVER.md)，英文）：「查看容器內部」，共享路徑點、形狀、藍圖與地圖，玩家列表中其他玩家的延遲，以及伺服器的 TPS 與 MSPT。在你自己的世界與你開放的世界中，只需 Lamium 即可使用。專用伺服器需要 Lamium Server，它尚未包含在發行版中。你開放世界時，裝有 Lamium 的訪客也能看到其中容器的內容；`/lamium containers see off` 可以關閉此功能。

## 安裝

**LeviLauncher（推薦）**：

1. 將 Minecraft 1.26.60.05 並裝有 LeviLamina Client 26.60.8 或更新的實例設為目前實例（Current Instance）。
2. 在 LeviLauncher 首頁的 Content Download 中開啟 **LeviMC Mods**。
3. 搜尋 `Lamium` 並開啟。
4. 點選 **Install**。舊版本在 Versions 分頁中。
5. 啟動 Minecraft，進入世界，按 `L` 開啟 Lamium 設定。

更新與解除安裝也透過 LeviLauncher 進行，更新會保留設定。LIP 套件名稱為 `github.com/amatouhake/Lamium`。LIP CLI 只管理伺服器資料夾（lip 0.40 會拒絕用戶端實例），因此用戶端請透過 LeviLauncher 安裝。

**無法更新 LeviLamina 時**：如果已安裝的某個模組要求 `LeviLamina#client`，導致 LeviLauncher 無法將 LeviLamina 更新到 26.60.7 之後，請先解除安裝該模組（Lamium 的設定保留在 `mods/Lamium/config/`），更新 LeviLamina 後再重新安裝。

**在 LeviLauncher 中匯入檔案（僅限首次安裝）**：0.12.0 之後的發行版還附有 `Lamium-<version>-client-windows-x64.mcmod`，內容與 ZIP 相同，是 LeviLauncher 模組頁面可匯入的格式。請用於已依下述步驟裝好 LeviLamina Client、且尚未安裝 Lamium 的實例。以這種方式加入的模組不會從 LeviLauncher 取得更新。請不要在已有 Lamium 時匯入：LeviLauncher 1.1.0 的「覆寫」會取代整個 `mods/Lamium/` 資料夾，設定、伺服器的路徑點與地圖以及藍圖都會遺失。更新時，請依下述方法將 ZIP 解壓縮覆蓋到該資料夾。

**手動安裝 ZIP（備用）**：

1. 為 Minecraft 1.26.60.05 安裝 LeviLamina Client 26.60.4 或更新。
2. 從 [Releases](https://github.com/amatouhake/Lamium/releases) 下載 `Lamium-<version>-client-windows-x64.zip`。
3. 解壓縮，使 `Lamium.dll` 與 `manifest.json` 位於 `<instance>/mods/Lamium/`。覆蓋舊版本解壓縮會保留 `config/`，請不要先刪除該資料夾。自 0.2.0 起 ZIP 中不含 `Lamium.pdb`；符號檔是單獨的 `Lamium-<version>-client-windows-x64.pdb.zip`，只在分析當機位址時需要。
4. 啟動 Minecraft，進入世界，按 `L` 開啟 Lamium 設定。

請不要將其他方式與 LeviMC Mods 的安裝混用：手動複製到從 LeviMC Mods 安裝的 Lamium 資料夾，會讓 LIP 的檔案紀錄過時。

**從舊遊戲版本遷移**：每個 LeviLauncher 實例的 Lamium 資料是分開的，新實例從預設設定開始。如需保留，請在遊戲關閉時從舊實例複製 `mods/Lamium/config/`（設定、伺服器的路徑點與地圖）和 `mods/Lamium/schematics/`。

設定儲存在 `mods/Lamium/config/`，記錄檔寫入 `mods/Lamium/logs/lamium.log`。手動安裝時，刪除整個 `mods/Lamium/` 也會刪除設定與記錄檔。從 LeviLauncher 解除安裝會保留 `config/` 與 `logs/`，重新安裝後設定仍在；如需一併刪除，請在解除安裝後刪除 `mods/Lamium/`。

## 開始使用

在世界中或標題畫面按 `L` 開啟 Lamium 設定。每個功能有一個開關，也可用該功能的按鍵切換；變更會立即儲存。Lamium 的按鍵不會出現在 Minecraft 的按鍵設定中，可在各功能下方或「快捷鍵」中修改；新增的操作預設不綁定。

- 全部設定及其預設按鍵與狀態：[設定一覽](docs/settings/zh-TW.md)
- 用法與限制：[Features](docs/FEATURES.md)（英文）

## 遊戲無法啟動時（`ERR_LAUNCH_GAME`）

即使沒有 Lamium，在安裝 LeviLamina 之前啟動過一次的實例上，載入器與啟動器可能以錯誤的順序修改遊戲，導致無法啟動。在首次啟動前安裝 LeviLamina 應可避免。修復方法：關閉遊戲，用 `Minecraft.Windows.exe.orig` 覆蓋 `Minecraft.Windows.exe`，在實例資料夾中執行 `PeEditor.exe -mb --exe Minecraft.Windows.exe --inplace`，然後從 LeviLauncher 啟動。請先備份舊檔案。

## 遇到問題時

其他已知問題見英文版的 [Known issues](README.md#known-issues)。回報與提問請發到 [GitHub issues](https://github.com/amatouhake/Lamium/issues)，中文或英文皆可。安全問題可在儲存庫的 Security 分頁私下回報。
