# Translating Lamium

Lamium's UI ships in English (default), Japanese, Simplified Chinese
(`zh_CN`) and Traditional Chinese (`zh_TW`). The text follows the game
language; any other language shows English. The Traditional Chinese text is
its own translation from English, not converted from Simplified Chinese.
The English is American English, as the game's own default (`en_US`):
color, center, armor, favorites (maintainer 2026-11-20). Keys, saved ids
and code names are spelled the same way.

## Where the text lives

- `src/client/ui/Translations.h`: every key with its English and Japanese text.
- `src/client/ui/TranslationsZhCN.h`: Simplified Chinese, and
  `src/client/ui/TranslationsZhTW.h`: Traditional Chinese. Each has one row per key
  in the same order as `Translations.h`. The build fails if a key is missing
  or out of order.

## Correcting the text

Corrections are welcome in every language, especially Minecraft and mod
terminology. Send them as a pull request that edits the language's file
(`Translations.h` for English and Japanese):

- Change only the text, never the key or the row order.
- Keep every placeholder (`{}`, `{:.1f}`, ...) in its original order.
- Settings labels use `Name: {}` with an ASCII colon and space; the settings
  screen splits the name from the value there. Hotkey names keep the
  `Lamium: ` prefix.
- Prefer the terms the game itself uses in `zh_CN` (for example 物品栏, 潜影盒,
  收纳袋, 鞘翅, 区块), and in `zh_TW` (物品欄, 界伏蚌盒, 組合包, 鞘翅, 區塊).
  Feature names in `zh_TW` follow what Taiwanese players call them (for
  example 靈魂出竅 for FreeCamera, 環顧四周 for Freelook). Item, block and
  biome names always use the game's own text.

Words Lamium keeps to (decided 2026-12-09, L-416):

- English feature names capitalize their first word only ("Night vision",
  "Tool switch"), but for HUD, NBT, FreeCamera, Freelook and English.
- The game's own parts are "the game's" (ゲームの), never "vanilla" or
  バニラ; 標準 means a default only.
- Japanese: スロット for a slot (枠 is a frame), 隠す for hiding, ミラー for
  mirroring, 目印 for a mark, ウィンドウ for a window, ティック for a tick.
  並び is the order of items, 配置 the placing of blocks and HUD parts. A
  background has 不透明度; 濃さ is a strength.
- Distances: a radius around the player is "Range" (範囲), a cut-off "Show
  up to" (表示する距離). A number and its unit are apart by a space.
- Japanese sentences (L-467): フリーカメラ, フリールック and 情報 HUD, not
  the English names; オン／オフ; カーソル for the mouse; 収納 for storage
  (チェストなど only as an example); 計画の画面; 枠線 (not 縁, 輪郭);
  ワールド (not 世界); 照準先の (not 狙った, 見ている); 表示 (not 出す);
  メインハンド; 対象のスロット; 本体 for the player's body; 耐久値; 湧く;
  敵対モブ. Help is written in です・ます, with 「」 around a row's name.
- A row's own help (`help.<option id>`) is one or two sentences: a choice
  says what each value means, a number what it measures. A row without one
  shows its feature's help; the tests count those rows and the count only
  goes down.

If you would rather not open a pull request, open an issue with the
language, where the text appears, the current text and your wording
([Contributing](../CONTRIBUTING.md)).

Run `xmake build LamiumTests && xmake run LamiumTests` if you can; the tests
check placeholders and that every locale is complete. A screenshot from the
game helps when a line is too long for its column.

## Adding a key

Add the key with English and Japanese to `Translations.h`, then add the
Chinese rows at the same position in `TranslationsZhCN.h` and
`TranslationsZhTW.h`. If you cannot write a Chinese row, put the English text
there and say so in the pull request.
