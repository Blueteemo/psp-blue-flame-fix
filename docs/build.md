[简体中文](build.zh-CN.md) · [Back to README](../README.md)

# Build on a computer

Run the commands below from the package or repository root. The byte-for-byte rebuild was verified on macOS arm64. [manifest.json](../manifest.json) lists the input and output hashes for this release.

## Theme brightness patch

Download the original theme. [Blue_Flame.660 Fix.ctf](https://www.pspunk.com/files/theme/ctf/Blue_Flame.660%20Fix.ctf)

Use your own 6.61 PSP updater or a previously extracted stock 6.61 resource. The required file is `F0/vsh/resource/sysconf_plugin.rco` from the PSP Street firmware tree. Its expected SHA-256 is `e1097d45cc44305959cf26a7d732eb674ab0ab4382dab893f5d9b3cc604d31af`. The non-Go updater used for verification has SHA-256 `dc23a6dabdaed40bbfaad811d1f170346b911ba9750478fe5928d9f10c94f552`. To extract the resource from the updater on your computer, run the commands below. [pspdecrypt](https://github.com/John-K/pspdecrypt)

```sh
mkdir -p build
pspdecrypt -O build/stock-661 /path/to/661.PBP
shasum -a 256 build/stock-661/F0/vsh/resource/sysconf_plugin.rco
```

On macOS, use Xcode Command Line Tools, Git, and Python 3.9 or later to build the patched RCOMage. The script exports pinned revisions from the upstream checkouts and leaves those checkouts intact. On Linux the builder also needs libxml2 and zlib development files, plus pkg-config. The byte-for-byte test for this release used macOS.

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

The script writes `build/BLUE_FLAME.ctf` after verifying that its SHA-256 matches `33137a97db79219dc7109dbea019c5ae04430d12132fac7268308a0314e14731`. It updates one settings resource with the stock brightness page and four strings in 12 languages. The output retains the original 6.60 CTF marker, preview image, and other 22 theme entries.

## Optional ISO launch transition

After building RCOMage, run this command with the same original theme and 6.61 resource. The build decodes the gameboot from the original CTF and creates an indexed texture from its last frame. It uses the limited-range playback conversion and checks the generated resource and CTF against the hardware-tested build.

```sh
python3 -m venv build/venv
build/venv/bin/python -m pip install Pillow==11.3.0 imageio-ffmpeg==0.6.0
mkdir -p build/iso-transition
build/venv/bin/python tools/patch_theme.py \
  "/path/to/Blue_Flame.660 Fix.ctf" \
  build/stock-661/F0/vsh/resource/sysconf_plugin.rco \
  build/iso-transition/BLUE_FLAME.ctf --rcomage build/rcomage/rcomage --iso-transition
```

The tested output SHA-256 is `a7c2be496ddddd3de46261607484ebee33c3c939568fdef8a3dd1425244a47d5`. The pinned `imageio-ffmpeg` wheel supplies FFmpeg 7.1 on macOS arm64. To use your own FFmpeg 7.1 executable, keep Pillow installed and pass `--ffmpeg /path/to/ffmpeg`. A build with different output stops before writing the CTF.

## PSP plugins

Use the source ZIP or repository for this step. Install PSPDev, set `PSPDEV` to the toolchain root, and add `$PSPDEV/bin` to PATH. The verified toolchain used GCC 15.2.0 and PSPSDK revision `c3da4314d783ac26323e5cdaf8163ac369c2089d`. The toolchain archive's SHA-256 is `066a20cf743bcf9ff948cc8c2f1204ad705ad018e9f80ccd444e488f44bc22c8`. [PSPDev v20261101](https://github.com/pspdev/pspdev/releases/tag/v20261101) · [macOS arm64 toolchain](https://github.com/pspdev/pspdev/releases/download/v20261101/pspdev-macos-latest-arm64.tar.gz)

```sh
python3 tools/build_plugins.py
```

The build runs in a temporary directory and writes all four PRXs to `build/plugins` after their hashes match. On macOS, pass `--mac-toolchain-libs /path/to/lib` if the toolchain uses a custom dylib directory. The upstream CXMB snapshot and its ordered patches are under `cxmb/`. The menu plugin builds as `blue-flame-row-wake.prx` and is packaged under the filename used on the tested Memory Stick, `blue-flame-row-compatible.prx`.

## Release packaging

Use a clean Git checkout at the release tag. The source ZIP contains the tagged tree. The install ZIP contains the validated PRXs and the configuration examples and patch tools from that same tag.

```sh
python3 tools/package_release.py v0.2.0 --plugins build/plugins --output dist/v0.2.0
cd dist/v0.2.0
shasum -a 256 -c SHA256SUMS
```
