[English](README.md)

# PSP Street 的 Blue Flame 修复

为 PSP Street E1000 上的 Blue Flame 修复「省电设置 → 画面亮度」，恢复短拨休眠唤醒后的壁纸与角色层，并缩短画面恢复等待。游戏、照片、音乐栏会隐藏唤醒时提前出现的临时菜单项。

**真机验收环境**为 PSP Street E1000、6.61 ARK，使用本项目的改版 CXMB 和两个配套插件。画面恢复时仍可能看到短暂的上滑动画。其他机型、固件和主题尚未纳入验证范围。记忆棒容量显示延迟没有纳入这版修复。

## 原版主题

补丁的输入是 **`Blue_Flame.660 Fix.ctf`**，大小为 4,262,414 字节。下载链接已与制作补丁用的原件逐字节核对。[直接下载](https://www.pspunk.com/files/theme/ctf/Blue_Flame.660%20Fix.ctf) · [pspunk 主题列表](https://www.pspunk.com/psp-ctf-themes/)

预期 SHA-256 为 `0d303c2dc51e33d48f4602d507bdfa9711614de28c5a585c2c172d5c22f9e331`。资源修复在电脑上完成，详细命令见[主题和插件构建说明](docs/build.zh-CN.md)。

## 安装

1. 按构建说明从原版主题生成 `BLUE_FLAME.ctf`，核对命令显示的 SHA-256 与 [manifest.json](manifest.json) 一致。
2. 备份记忆棒上的现有主题、CXMB 插件及其配置，以及 `SEPLUGINS/PLUGINS.TXT`。将生成的主题放在 `PSP/THEME/BLUE_FLAME.ctf`。
3. 解压首发安装包，将 `SEPLUGINS/` 内的三份 PRX 放入记忆棒的对应位置。按 [PLUGINS.example.TXT](config/PLUGINS.example.TXT) 将三条记录合并到现有的 ARK 插件配置，顺序为 CXMB、提速、菜单修复。已有的同一路径记录可直接更新为开启。它们的启用范围均为 VSH。
4. 选中 Blue Flame 主题。配套插件期望 `SEPLUGINS/cxmb/conf.txt` 的内容与 [conf.example.txt](config/conf.example.txt) 逐字节一致，包括路径大小写，末尾无换行。完整重启一次，先测试亮度菜单，再停在游戏、照片或音乐栏的「记忆棒」短拨休眠并唤醒。

回退时在 ARK 的插件管理器禁用本项目三条记录，恢复备份的 CXMB、配置和主题，再完整重启。进不了 XMB 时可以用 ARK 恢复菜单禁用插件。[ARK 恢复菜单](https://github.com/PSP-Archive/ARK-4/wiki/Recovery)

## 首发包和源码

安装 ZIP 包含三份插件、配置示例和主题补丁脚本。源码 ZIP 对应同名 Git 标签，可重建插件。校验三个插件和补丁输入输出所用的哈希在 [manifest.json](manifest.json)，下载包的校验值随 Release 附在 `SHA256SUMS`。

主题图像、声音和 Sony 固件资源由使用者自己的文件提供。生成的 CTF 放在本地使用。

## 署名与许可

Blue Flame 由 **EZNOIR** 创作。[主题作者记录](https://github.com/mr-shizzy/PSP-6.61-CTF-Themes-for-CXMB#themes)

CXMB 由 Poison 发起，后续作者见[上游源码的署名](https://github.com/PSP-Archive/CXMB/blob/11c628cfc753ef870da6b33960565821ec03fe34/main.c)。本项目的 CXMB 修改和两个配套插件采用 GPL-3.0-or-later。引入的上游文件保留原有署名与许可，细节见 [NOTICE](NOTICE)。
