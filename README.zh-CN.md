[English](README.md)

# PSP Street 的 Blue Flame 修复

为 PSP Street E1000 上的 Blue Flame 修复「省电设置 → 画面亮度」，恢复短拨休眠唤醒后的壁纸与角色层，并缩短画面恢复等待。游戏、照片、音乐栏会隐藏唤醒时提前出现的临时菜单项。

v0.2.1 新增**可选的 ISO 启动过渡**。当 ARK 启动 ISO 会在动画结束后出现白屏时，改由动画末帧接上原来的淡出。有正式警告图的游戏仍会显示警告图。启用 ISO 启动过渡后，短拨唤醒仍能正常恢复 Blue Flame 的壁纸和角色层。

**真机验收环境**为 PSP Street E1000、6.61 ARK。短拨休眠唤醒时仍可能看到短暂的上滑动画。其他机型、固件和主题尚未验证。

## 原版主题

补丁的输入是 **`Blue_Flame.660 Fix.ctf`**，大小为 4,262,414 字节。下载链接已与制作补丁用的原件逐字节核对。[直接下载](https://www.pspunk.com/files/theme/ctf/Blue_Flame.660%20Fix.ctf) · [pspunk 主题列表](https://www.pspunk.com/psp-ctf-themes/)

预期 SHA-256 为 `0d303c2dc51e33d48f4602d507bdfa9711614de28c5a585c2c172d5c22f9e331`。资源修复在电脑上完成，详细命令见[主题和插件构建说明](docs/build.zh-CN.md)。

## 安装

1. 按构建说明从原版主题生成 `BLUE_FLAME.ctf`，核对命令显示的 SHA-256 与 [manifest.json](manifest.json) 一致。
2. 备份记忆棒上的现有主题、CXMB 插件及其配置，以及 `SEPLUGINS/PLUGINS.TXT`。将生成的主题放在 `PSP/THEME/BLUE_FLAME.ctf`。
3. 解压安装包。复制基础插件，并按[基础插件配置示例](config/PLUGINS.example.TXT)中的顺序合并到现有的 ARK 插件配置。已有同一路径的记录时，直接启用该条记录。
4. 选中 Blue Flame 主题。配套插件期望 `SEPLUGINS/cxmb/conf.txt` 的内容与 [conf.example.txt](config/conf.example.txt) 逐字节一致，包括路径大小写，末尾无换行。完整重启一次，先测试亮度菜单，再停在游戏、照片或音乐栏的「记忆棒」短拨休眠并唤醒。

回退基础修复时，在 ARK 插件管理器禁用对应记录，恢复备份的 CXMB、配置和主题，再完整重启。进不了 XMB 时可以用 ARK 恢复菜单禁用插件。[ARK 恢复菜单](https://github.com/PSP-Archive/ARK-4/wiki/Recovery)

### 可选的 ISO 启动过渡

1. 按[构建说明](docs/build.zh-CN.md#可选的-iso-启动过渡)加上 `--iso-transition` 生成主题，备份并替换 `PSP/THEME/BLUE_FLAME.ctf`。
2. 从安装包复制 `SEPLUGINS/blue-flame-iso-transition.prx`，在基础插件后追加 [ISO 启动过渡的配置记录](config/PLUGINS.iso-transition.TXT)。
3. 完整重启 PSP，再启动一个 ISO。回退这项功能时，禁用该条记录，恢复只修亮度的 CTF，再完整重启。

## 安装包和源码

安装 ZIP 包含插件、配置示例和主题构建脚本。源码 ZIP 对应同名 Git 标签，可重建插件。插件和主题构建的校验值在 [manifest.json](manifest.json)，ZIP 包的校验值随 Release 附在 `SHA256SUMS`。

使用自己的原版主题和 Sony 6.61 固件资源，在电脑上生成 CTF。可选的 ISO 过渡会从原版主题的启动动画提取末帧。

## 署名与许可

Blue Flame 由 **EZNOIR** 创作。[主题作者记录](https://github.com/mr-shizzy/PSP-6.61-CTF-Themes-for-CXMB#themes)

CXMB 由 Poison 发起。本项目的 CXMB 修改和配套插件采用 GPL-3.0-or-later。引入的上游文件保留原有署名与许可。 [上游署名](https://github.com/PSP-Archive/CXMB/blob/11c628cfc753ef870da6b33960565821ec03fe34/main.c) · [NOTICE](NOTICE)
