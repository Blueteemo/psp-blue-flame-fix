[简体中文](README.zh-CN.md)

# Blue Flame fixes for PSP Street

This project repairs the Backlight Brightness menu in Blue Flame on the PSP Street E1000. It restores the wallpaper and animated character layer after waking from suspend, reduces the wait for the picture to return, and hides the menu items that briefly appear early in the Game, Photo, and Music columns.

v0.2.1 adds an **optional ISO launch transition**. When ARK starts an ISO that would otherwise show a white screen after gameboot, the last frame of the animation carries through the original fade. Games with a dedicated warning image still show it. With the ISO transition enabled, the Blue Flame wallpaper and animated character layer are restored when waking from suspend.

**Tested on a PSP Street E1000 with 6.61 ARK**. A short upward animation can still appear when waking from suspend. Other models, firmware versions, and themes have yet to be verified.

## Original theme

The patch requires **`Blue_Flame.660 Fix.ctf`**, exactly 4,262,414 bytes. The file at the download link matches the patch input byte for byte. [Direct download](https://www.pspunk.com/files/theme/ctf/Blue_Flame.660%20Fix.ctf) · [pspunk theme index](https://www.pspunk.com/psp-ctf-themes/)

The expected SHA-256 is `0d303c2dc51e33d48f4602d507bdfa9711614de28c5a585c2c172d5c22f9e331`. Apply the theme fix on your computer using the [build guide](docs/build.md).

## Installation

1. Use the build guide to generate `BLUE_FLAME.ctf` from the original theme. Check that the reported SHA-256 matches [manifest.json](manifest.json).
2. Back up the existing theme, CXMB plugin and configuration, and `SEPLUGINS/PLUGINS.TXT` from the Memory Stick. Copy the generated theme to `PSP/THEME/BLUE_FLAME.ctf`.
3. Extract the install ZIP. Copy the base plugins and merge their entries into your ARK plugin configuration in the order shown in the [base plugin example](config/PLUGINS.example.TXT). If a path already has an entry, enable that entry.
4. Select Blue Flame. The companion plugins expect `SEPLUGINS/cxmb/conf.txt` to match [conf.example.txt](config/conf.example.txt) byte for byte, including path case and the absence of a final newline. Fully restart the PSP. Test Backlight Brightness, then select Memory Stick in Game, Photo, or Music and briefly slide the power switch to suspend. Wake the PSP to test the fix.

To roll back the base fixes, disable their entries in ARK's Plugins Manager, restore your backed-up CXMB, plugin configuration, and theme, then fully restart. If the XMB is inaccessible, disable the plugins from the recovery menu. [ARK Recovery](https://github.com/PSP-Archive/ARK-4/wiki/Recovery)

### Optional ISO launch transition

1. Build the theme with `--iso-transition` using the [build guide](docs/build.md#optional-iso-launch-transition). Back up and replace `PSP/THEME/BLUE_FLAME.ctf`.
2. Copy `SEPLUGINS/blue-flame-iso-transition.prx` from the install ZIP. Append the [ISO transition entry](config/PLUGINS.iso-transition.TXT) to your ARK configuration after the base plugins.
3. Fully restart the PSP and launch an ISO. To revert this feature, disable its entry, restore your brightness-patched CTF and restart.

## Release files and source

The install ZIP contains the plugins, configuration examples, and theme build tools. The source ZIP comes from the matching Git tag and can rebuild the plugins. [manifest.json](manifest.json) records the hashes of the plugins and theme builds. Verify the ZIP downloads against `SHA256SUMS` from the release.

Supply your own theme and 6.61 firmware resource to build the CTF locally. The optional build extracts the final frame from the original theme's gameboot.

## Credits and license

Blue Flame was created by **EZNOIR**. [Theme credits](https://github.com/mr-shizzy/PSP-6.61-CTF-Themes-for-CXMB#themes)

CXMB was originally written by Poison. Later contributors are credited in the upstream source. This project's CXMB changes and companion plugins use GPL-3.0-or-later. Imported files retain their original attribution and license. [Upstream credits](https://github.com/PSP-Archive/CXMB/blob/11c628cfc753ef870da6b33960565821ec03fe34/main.c) · [NOTICE](NOTICE)
