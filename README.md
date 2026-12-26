# Ximi's Bootloader

A monochrome UEFI boot menu for AArch64 devices.

## Build

Needs `clang`, `lld` and `make`.

    make        # build/BOOTAA64.EFI
    make esp    # build/esp/ with the loader and sample configs

## Install

Copy the contents of `build/esp/` to the EFI system partition, then edit
`\XimisBL\config.ini` and `\XimisBL\entries.ini`. Secure Boot must be off
unless you sign the loader yourself.

## Controls

| Input | Action |
|---|---|
| Up / Down (volume keys) | Move selection or scroll |
| Enter (power on many phones) | Boot, or close the Information page |
| I / F1 | Information page |
| Esc | Close page, cancel auto-boot |
| Touch / mouse | Tap an entry to boot it, scroll, Back |

Any key or tap cancels the auto-boot timer.

## Command lines

`cmdline` is handed to the application as its UEFI load options, unchanged.
Linux (EFI stub) wants only the arguments, e.g. `boot=recovery`. Some other
applications expect their own file name first: `file.efi boot=recovery`.

## Credits

The Android, Windows and Linux icons derive from the Papirus icon theme
(GPL-3.0-or-later).
The TWRP logo belongs to TeamWin.
