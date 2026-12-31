<p align="center">
  <img src="assets/icon/lamium-icon.svg" alt="Lamium icon" width="120">
</p>

<h1 align="center">Lamium</h1>

<p align="center">
  面向 Minecraft 基岩版与 LeviLamina Client 的客户端实用功能合集。<br>
  不需要服务端插件；少数功能会用到可选的服务器端部分。
</p>

<p align="center">
  <a href="README.md">English</a> · <a href="README.ja.md">日本語</a> · 简体中文 · <a href="README.zh-TW.md">繁體中文</a>
</p>

本页摘自英文 [README](README.md) 的安装与入门部分；如有出入，以英文版为准。本页并非母语者所写，欢迎指正用词（见 [TRANSLATING.md](docs/TRANSLATING.md)）。

> [!NOTE]
> 本项目不是 LeviMC、Mojang 或 Microsoft 的官方产品，也未获其认可或与其关联。
> 这是由 amatouhake 发布、维护并负责的独立社区项目。

## 支持环境

- Lamium 0.12.0。这是 0.x 的早期版本，设置界面中标有“实验”的功能仍在调整。
- Minecraft 基岩版 1.26.60.05，LeviLamina Client 26.60.4 或更高（26.60 系列；通过 LeviLauncher 安装需 26.60.8 或更高），Windows x64。
- 在 Lamium 尚未验证的游戏版本上，依赖游戏的部分（例如夜视的亮度、边缘保护、连接纹理、蓝图的虚影方块）保持原版。设置界面、开关提示和进入世界时的提示会说明哪些功能已暂停。

在服务器上使用时：Lamium 的绝大部分只在你的客户端上运行，服务器无需安装任何东西。服务器是否允许自动点击或输入辅助等自动化操作，取决于服务器与你之间的约定。在服务器上使用之前，请先确认该服务器的规则。

0.12.0 之后，少数功能还需要运行世界的一方也有 Lamium（[服务器端部分](docs/SERVER.md)，英文）：“查看容器内部”，共享路径点、形状、蓝图和地图，玩家列表中其他玩家的延迟，以及服务器的 TPS 和 MSPT。在你自己的世界和你开放的世界中，只需 Lamium 即可使用。专用服务器需要 Lamium Server，它尚未包含在发布中。你开放世界时，装有 Lamium 的访客也能看到其中容器的内容；`/lamium containers see off` 可以关闭此功能。

## 安装

**LeviLauncher（推荐）**：

1. 将 Minecraft 1.26.60.05 并装有 LeviLamina Client 26.60.8 或更高的实例设为当前实例（Current Instance）。
2. 在 LeviLauncher 主页的 Content Download 中打开 **LeviMC Mods**。
3. 搜索 `Lamium` 并打开。
4. 点击 **Install**。旧版本在 Versions 标签页中。
5. 启动 Minecraft，进入世界，按 `L` 打开 Lamium 设置。

更新和卸载也通过 LeviLauncher 进行，更新会保留设置。LIP 包名为 `github.com/amatouhake/Lamium`。LIP CLI 只管理服务端文件夹（lip 0.40 会拒绝客户端实例），因此客户端请通过 LeviLauncher 安装。

**无法更新 LeviLamina 时**：如果已安装的某个模组要求 `LeviLamina#client`，导致 LeviLauncher 无法把 LeviLamina 更新到 26.60.7 之后，请先卸载该模组（Lamium 的设置保留在 `mods/Lamium/config/`），更新 LeviLamina 后再重新安装。

**在 LeviLauncher 中导入文件（仅限首次安装）**：0.12.0 之后的发布还附带 `Lamium-<version>-client-windows-x64.mcmod`，内容与 ZIP 相同，是 LeviLauncher 模组页面可导入的格式。请用于已按下述步骤装好 LeviLamina Client、且尚未安装 Lamium 的实例。以这种方式添加的模组不会从 LeviLauncher 获得更新。请不要在已有 Lamium 时导入：LeviLauncher 1.1.0 的“覆盖”会替换整个 `mods/Lamium/` 文件夹，设置、服务器的路径点和地图以及蓝图都会丢失。更新时，请按下述方法将 ZIP 解压覆盖到该文件夹。

**手动安装 ZIP（备用）**：

1. 为 Minecraft 1.26.60.05 安装 LeviLamina Client 26.60.4 或更高。
2. 从 [Releases](https://github.com/amatouhake/Lamium/releases) 下载 `Lamium-<version>-client-windows-x64.zip`。
3. 解压，使 `Lamium.dll` 和 `manifest.json` 位于 `<instance>/mods/Lamium/`。覆盖旧版本解压会保留 `config/`，请不要先删除该文件夹。自 0.2.0 起 ZIP 中不含 `Lamium.pdb`；符号文件是单独的 `Lamium-<version>-client-windows-x64.pdb.zip`，只在分析崩溃地址时需要。
4. 启动 Minecraft，进入世界，按 `L` 打开 Lamium 设置。

请不要将其他方式与 LeviMC Mods 的安装混用：手动复制到从 LeviMC Mods 安装的 Lamium 文件夹，会让 LIP 的文件记录过时。

**从旧游戏版本迁移**：每个 LeviLauncher 实例的 Lamium 数据是分开的，新实例从默认设置开始。如需保留，请在游戏关闭时从旧实例复制 `mods/Lamium/config/`（设置、服务器的路径点和地图）和 `mods/Lamium/schematics/`。

设置保存在 `mods/Lamium/config/`，日志写入 `mods/Lamium/logs/lamium.log`。手动安装时，删除整个 `mods/Lamium/` 也会删除设置和日志。从 LeviLauncher 卸载会保留 `config/` 和 `logs/`，重新安装后设置仍在；如需一并删除，请在卸载后删除 `mods/Lamium/`。

## 开始使用

在世界中或标题界面按 `L` 打开 Lamium 设置。每个功能有一个开关，也可用该功能的按键切换；更改会立即保存。Lamium 的按键不会出现在 Minecraft 的键位设置中，可在各功能下方或“快捷键”中修改；新增的操作默认不绑定。

- 全部设置及其默认按键和状态：[设置一览](docs/settings/zh-CN.md)
- 用法和限制：[Features](docs/FEATURES.md)（英文）

## 游戏无法启动时（`ERR_LAUNCH_GAME`）

即使没有 Lamium，在安装 LeviLamina 之前启动过一次的实例上，加载器和启动器可能以错误的顺序修改游戏，导致无法启动。在首次启动前安装 LeviLamina 应可避免。修复方法：关闭游戏，用 `Minecraft.Windows.exe.orig` 覆盖 `Minecraft.Windows.exe`，在实例文件夹中运行 `PeEditor.exe -mb --exe Minecraft.Windows.exe --inplace`，然后从 LeviLauncher 启动。请先备份旧文件。

## 遇到问题时

其他已知问题见英文版的 [Known issues](README.md#known-issues)。报告和提问请发到 [GitHub issues](https://github.com/amatouhake/Lamium/issues)，中文或英文均可。安全问题可在仓库的 Security 标签页私下报告。
