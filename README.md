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

## Themes

Set `theme` in `config.ini`: `monochrome` (default) or `ximi-crashdump`.
The latter blinks white, waits 5 seconds, then redraws from the top.
Its 8x16 VGA font comes from the Linux kernel (GPL-2.0).

## Controls

| Input | Action |
|---|---|
| Up / Down (volume keys) | Move selection or scroll |
| Enter (power on many phones) | Boot, or close the Information page |
| I / F1 | Information page |
| S / F2 | Settings page (timeout, default entry, theme, entries) |
| Power pressed twice | Information page |
| Esc | Close page, cancel auto-boot |
| On-screen keyboard | Volume keys pick a key, power presses it |
| Touch / mouse | Tap an entry to boot it, scroll, Back |

Any key or tap cancels the auto-boot timer. Settings edits are only written and
applied when you press Save.

## Autoboot

Every `.efi` file in `\XimisBL\autoboot` is started before the menu appears, in
name order (`10-i2c.efi` before `20-touch.efi`). Use it for DXE drivers.

## Command lines

`cmdline` is handed to the application as its UEFI load options, unchanged.
Linux (EFI stub) wants only the arguments, e.g. `boot=recovery`. Some other
applications expect their own file name first: `file.efi boot=recovery`.

## Credits

The Android, Windows and Linux icons derive from the Papirus icon theme
(GPL-3.0-or-later).
The TWRP logo belongs to TeamWin.
