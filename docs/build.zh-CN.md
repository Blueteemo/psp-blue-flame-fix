[English](build.md) · [返回首页](../README.zh-CN.md)

# 在电脑上重建

以下命令从仓库根目录执行。当前逐字节重建已在 macOS arm64 上验证。输入文件、版本与发布产物的对应关系在 [manifest.json](../manifest.json)。

## 亮度补丁

先下载同一份原版主题。[Blue_Flame.660 Fix.ctf](https://www.pspunk.com/files/theme/ctf/Blue_Flame.660%20Fix.ctf)

使用自己的 6.61 PSP 更新包或已导出的 Stock 6.61 资源。所需的是 PSP Street 资源树中的 `F0/vsh/resource/sysconf_plugin.rco`，SHA-256 应为 `e1097d45cc44305959cf26a7d732eb674ab0ab4382dab893f5d9b3cc604d31af`。已经验证过的非 Go 更新包 SHA-256 是 `dc23a6dabdaed40bbfaad811d1f170346b911ba9750478fe5928d9f10c94f552`。如从更新包提取，可在电脑上执行以下命令。[pspdecrypt](https://github.com/John-K/pspdecrypt)

```sh
mkdir -p build
pspdecrypt -O build/stock-661 /path/to/661.PBP
shasum -a 256 build/stock-661/F0/vsh/resource/sysconf_plugin.rco
```

用 Xcode Command Line Tools、Git 和 Python 3.9+ 构建补丁所需的 RCOMage。工具脚本从两份上游检出导出锁定的版本，不改动原检出。Linux 下的源码构建还需要 libxml2、zlib 的开发文件和 pkg-config，本次逐字节校验使用 macOS。

```sh
mkdir -p build/deps
git clone https://github.com/kakaroto/RCOMage.git build/deps/RCOMage
git clone https://github.com/John-K/pspdecrypt.git build/deps/pspdecrypt
python3 tools/build_rcomage.py build/deps/RCOMage build/deps/pspdecrypt build/rcomage
python3 tools/patch_theme.py \
  "/path/to/Blue_Flame.660 Fix.ctf" \
  build/stock-661/F0/vsh/resource/sysconf_plugin.rco \
  build/BLUE_FLAME.ctf --rcomage build/rcomage/rcomage
```

成功时才会写出 `build/BLUE_FLAME.ctf`。预期 SHA-256 为 `33137a97db79219dc7109dbea019c5ae04430d12132fac7268308a0314e14731`。脚本替换 CTF 里的一个设置资源，向主题的资源结构补上原厂亮度页面和 12 种语言的四条文案。6.60 CTF 标记、预览图和其余 22 个主题条目沿用输入文件。

## 可选的 ISO 启动过渡

构建 RCOMage 后，用同一份原版主题和 6.61 资源执行下面的命令。脚本从原版 CTF 解码启动动画，按播放时的色阶把末帧转成索引贴图，并核对生成的资源和 CTF 是否与验收版一致。

```sh
python3 -m venv build/venv
build/venv/bin/python -m pip install Pillow==11.3.0 imageio-ffmpeg==0.6.0
mkdir -p build/iso-transition
build/venv/bin/python tools/patch_theme.py \
  "/path/to/Blue_Flame.660 Fix.ctf" \
  build/stock-661/F0/vsh/resource/sysconf_plugin.rco \
  build/iso-transition/BLUE_FLAME.ctf --rcomage build/rcomage/rcomage --iso-transition
```

验收版的 SHA-256 为 `a7c2be496ddddd3de46261607484ebee33c3c939568fdef8a3dd1425244a47d5`。macOS arm64 上固定版本的 `imageio-ffmpeg` 自带 FFmpeg 7.1。也可以保留 Pillow，用 `--ffmpeg /path/to/ffmpeg` 指定自己的 FFmpeg 7.1。校验失败时脚本会在写出 CTF 前停止。

## PSP 插件

这一步需要用源码 ZIP 或仓库。安装 PSPDev 后，将 `PSPDEV` 指向工具链根目录，并将 `$PSPDEV/bin` 加入 PATH。验证使用 GCC 15.2.0、PSPSDK `c3da4314d783ac26323e5cdaf8163ac369c2089d`，原验证工具链压缩包 SHA-256 为 `066a20cf743bcf9ff948cc8c2f1204ad705ad018e9f80ccd444e488f44bc22c8`。[PSPDev v20261101](https://github.com/pspdev/pspdev/releases/tag/v20261101) · [macOS arm64 工具链](https://github.com/pspdev/pspdev/releases/download/v20261101/pspdev-macos-latest-arm64.tar.gz)

```sh
python3 tools/build_plugins.py
```

构建脚本在临时目录编译，校验通过后将四个 PRX 写到 `build/plugins`。依赖非标准 dylib 路径的 macOS 工具链可传 `--mac-toolchain-libs /path/to/lib`。CXMB 的原始源码快照和对应的有序补丁都在 `cxmb/`。菜单插件的构建名为 `blue-flame-row-wake.prx`，输出使用已验收的装卡文件名 `blue-flame-row-compatible.prx`。

## 打包

在对应版本标签的干净 Git 检出中打包。源码 ZIP 包含标签对应的源码树，安装 ZIP 包含通过 manifest 哈希核对的 PRX 和同一个标签中的配置示例及补丁工具。

```sh
python3 tools/package_release.py v0.2.0 --plugins build/plugins --output dist/v0.2.0
cd dist/v0.2.0
shasum -a 256 -c SHA256SUMS
```
