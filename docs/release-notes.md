# v0.2.0

[简体中文](#简体中文)

## English

v0.2.0 adds an optional fix for the white flash after the Blue Flame gameboot when launching an ISO from ARK. The last frame now carries into the original fade with matching black levels. Games with a dedicated warning image continue to show it.

The ISO transition was accepted on a PSP Street E1000 running 6.61 ARK. The brightness and wake fixes from v0.1.0 still ship with their verified binaries. Build the optional CTF from the original Blue Flame and your own 6.61 resource, then enable the separate VSH plugin. The build derives the last frame from the original theme locally. The generated CTF and plugin match the hardware-tested files byte for byte.

[Installation](../README.md) · [Build guide](build.md) · [Checksums](../manifest.json)

## 简体中文

v0.2.0 新增可选的 ISO 启动过渡，修复 ARK 启动 ISO 时 Blue Flame 动画末尾的白闪。改用黑位匹配的末帧接上原来的淡出。有正式警告图的游戏仍会显示警告图。

已在 PSP Street E1000 / 6.61 ARK 上验收。v0.1.0 的亮度和唤醒修复沿用已验收的插件。使用原版 Blue Flame 和自备的 6.61 资源生成可选的 CTF，然后启用独立 VSH 插件。末帧由原版主题在电脑上生成。生成的 CTF 和插件与真机验收文件逐字节一致。

[安装说明](../README.zh-CN.md) · [构建说明](build.zh-CN.md) · [校验值](../manifest.json)
