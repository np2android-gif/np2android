# Neko Project II for Android

[日本語](README.md) | **English**

This is an Android port of the X port (Xnp2 0.86) of **Neko Project II**, an emulator for the PC-9801/PC-9821 series.
FDD, HDD and CD-ROM image handling uses code from **NP2kai**. The host drive for Windows NT/2000, the floppy controller (FDC and part of the DMA), the Mate-X PCM (CS4231), the window accelerators (the CL-GD5430 built into the PC-9821Xe10 and the PCI CL-GD5446), the PCI bus and the LAN board (MELCO LGY-98) use code from **Neko Project 21/W**. **libslirp** connects the LAN to the outside.

> This is an unofficial port. It is not affiliated with the authors of Neko Project II (the Neko Project II development team, ねこさん開発ちーむ), Xnp2, NP2kai or Neko Project 21/W.
> Please do not contact the original authors about this app.

This is the successor to the "Neko Project II for Android" that was published in 2012–2013 (the package name is the same, `jp.sawada.np2android`).
It is signed with a different key, so if you have the old version installed, uninstall it before installing this one.

- Requirements: Android 7.0 or later (arm64-v8a, x86_64)
- Emulated CPU: equivalent to a 486DX (with FPU). A setting can make it identify itself as a 586 (Pentium) (since v0.86-a59). v0.86-a87 brings the results of FPU calculations (precision control, NaN comparisons, remainders, and conversion to BCD and 16-bit integers) and of the BOUND instruction in line with real Intel CPUs. Since v0.86-a93, executing an instruction the CPU does not have (such as accessing a control register number that does not exist) raises the invalid opcode exception (INT 6) instead of resetting the machine
- GDC drawing: v0.86-a93 brings GDC drawing (lines, circles, text and fills) through the GRCG in line with captures taken on a real PC-9821Xe10. Up to v0.86-a92, it also wrote to planes disabled in the GRCG
- Tested on: Xperia XZ3 (Android 10), Pixel 9a (Android 17)
- Latest version: v0.86-a93
- Display language: Japanese when the device language is Japanese, English otherwise (since v0.86-a86; Japanese only up to v0.86-a85). On Android 13 or later, you can also choose it under the app language in the device settings

This document is a translation of the [Japanese README](README.md). PC-98 operating systems are mostly Japanese, so labels that appear on their screens are given in Japanese with an English gloss.

## Contents

- [Installation](#installation)
- [Getting started](#getting-started)
- [Screen and menu](#screen-and-menu)
- [Disk images](#disk-images)
- [CD-ROM](#cd-rom)
- [Installing Windows 2000](#installing-windows-2000)
- [Installing Windows 98 SE](#installing-windows-98-se)
- [Larger screens (window accelerator)](#larger-screens-window-accelerator)
- [LAN (connecting to the Internet)](#lan-connecting-to-the-internet)
- [Host drive](#host-drive)
- [Sound](#sound)
- [Save states and resume](#save-states-and-resume)
- [File management and settings](#file-management-and-settings)
- [Known limitations](#known-limitations)
- [Building from source](#building-from-source)
- [Licenses and acknowledgments](#licenses-and-acknowledgments)

## Installation

Download the APK from [Releases](../../releases) and install it.
You need to allow installing apps from unknown sources.
The antivirus app AVG may warn that it "detected a suspicious app" during installation (seen with v0.86-a7).

## Getting started

You do not need ROMs from a real machine. The emulator starts with the compatible BIOS built into Neko Project II.
Provide the guest OS (such as MS-DOS) as a floppy or HDD image.

1. Start the app and select "MENU", then "FDD1" or "HDD1".
2. Use "Open a file on this device directly" to select an image stored on the device.
3. If you changed an HDD, reset when the menu asks you to.

### Kanji font

- Kanji appear on text screens such as MS-DOS even without a font from a real machine (FONT.ROM and so on). Text on Windows 2000 screens (including the Japanese setup screens and the full-screen command prompt) is drawn by Windows with its own fonts, so this font is not used there. On the first launch, the app creates `font.tmp` (a substitute for the kanji ROM) in the work folder from the 16-dot font bundled with the app ([DotGothic16](https://github.com/fontworks-fonts/DotGothic16), SIL Open Font License 1.1). It contains every character used on the PC-98, including the NEC special characters and the NEC-selected IBM extended characters. Characters such as 飴 and 餅, and those with the 辶 radical, follow the JIS X 0213:2004 example glyphs. The half-width 0 has a slash so that it is easy to tell from O (see [tools/font16/README.md](tools/font16/README.md), in Japanese, for how it was made).
- The glyphs differ from those of a real machine. To use the real ones, put `FONT.ROM` (or `FONT.BMP`) in the work folder. It takes priority.
- If you delete `font.tmp`, it is created again at the next launch.
- In `font.tmp` files created by v0.86-a22 or earlier, kanji appeared as "?". They are recreated automatically the first time you start v0.86-a23 or later (a `font.tmp` you copied from elsewhere is used as is).
- When you update to a version with a newer font, a `font.tmp` created by an earlier version of the app is recreated automatically at the first launch (a `font.tmp` you copied from elsewhere is used as is).

## Screen and menu

The lower half of the screen is a soft keyboard. "MENU" in the top row opens the menu. "SAVE" and "LOAD" are quick save and quick load: hold one for a moment (about 0.5 seconds) and the device vibrates and saves or loads without asking (this is separate from the slots in the menu). A short press, or sliding your finger off the key while holding, does nothing. MENU, ⌨ and ▦ can also be cancelled by sliding your finger off the key before releasing (since v0.86-a63).

In landscape, panels appear to the left and right of the PC-98 screen, and a full keyboard appears at the bottom. The panels are placed so that they do not cover the PC-98 screen. On devices with narrow side margins, the PC-98 screen is made slightly smaller to fit the panels.

- **Left panel**: from the top, ⌨ (hide/show the full keyboard) and ▦ (hide/show the right panel), MENU, S and L (quick save and load; hold briefly), the cursor keys, and the left and right mouse buttons.
- **Right panel**: STOP, COPY, TAB, ESC, CTRL, SHIFT, CAPS, カナ (Kana), GRPH, NFER, XFER, SPACE, CLR, HELP and the numeric keypad. In landscape, CTRL, CAPS, カナ, GRPH, NFER, XFER, CLR, HELP and the numeric keypad exist only on the right panel, so they are not available while ▦ hides it.
- **Full keyboard**: TAB, ESC, F1–F10 and the character keys (14 columns). The two rightmost columns hold INS, ROLL UP, DEL, ROLL DOWN, BS, RET, SHIFT and SPACE.

**Key legends**: Character keys show up to four characters in the same positions as on a PC-98 keyboard (since v0.86-a29).

- Lower left: the character typed as is. Upper left: the character with SHIFT.
- Lower right: the character in Kana mode. Upper right: the character with SHIFT in Kana mode (only on keys where it differs; small kana are drawn small).
- Letter keys show just one large letter on the left.
- Only the characters that would be typed in the current SHIFT and Kana state are drawn in bold white. While CTRL or GRPH is held, everything is dimmed.
- The characters were checked by actually typing each key in MS-DOS. CAPS swaps upper and lower case, but the legends do not change.
- Choose "One character" under "Key legends" in "Settings" to go back to the single-character display used up to v0.86-a28.

**Mechanical SHIFT, CTRL and GRPH**: If you turn on mechanical SHIFT, CTRL or GRPH under Device → Keyboard in "Advanced settings (np2 built-in menu)", that key toggles between pressed and released each time you press it. While it is "pressed", it is shown in the same color as a locked CAPS or カナ (since v0.86-a29).

- The setting is saved in np2.cfg and stays on at the next launch (since v0.86-a29; off with an np2.cfg from an earlier version).
- Opening a menu or dialog, or sending the app to the background, releases a "pressed" key (CAPS and カナ stay locked).

**Mouse**: The PC-98 screen works as a touchpad. Clicks go to where the mouse cursor is, not to where you tap.

- Slide one finger: moves the cursor.
- Tap: left click. By default, the click arrives about 0.3 seconds late, because the app waits to see whether you press again (for the drag described below).
- Tap twice: double-click.
- Tap with two fingers: right click.
- Drag: tap, press again right away, and slide without lifting your finger (when "Double-tap and drag" is on). Or hold L (L Click in portrait) and slide another finger on the screen. Holding R (R Click) while sliding is a right drag. While L or R is held, tapping the screen does not click; your finger only moves the cursor.
- You can change the mouse speed in "Settings".
- Since v0.86-a71, mouse movement reaches the guest evenly within each frame. Up to v0.86-a70, a mistake in the time calculation could deliver a whole frame of movement at once (the total amount of movement is the same).
- Turning off "Double-tap and drag" in "Settings" sends tap clicks immediately (since v0.86-a26; on by default). Tapping and pressing again right away is then a double-click. To drag, hold L and slide.

| Menu item | Description |
|---|---|
| FDD1, FDD2 | Insert and eject floppies |
| HDD1, HDD2 | IDE (SASI) HDDs. Changes take effect after a reset |
| SCSI HDD… | SCSI HDDs (#0–#3). Changes take effect after a reset |
| CD-ROM | Insert and eject a CD-ROM (takes effect immediately) |
| Create a new disk image… | Create an empty FDD or HDD image (up to 4 GB for IDE HDDs) |
| Save state / Load state | Save to and load from four slots (when loading, you can also choose the quick save) |
| Reset | Reset the PC |
| Advanced settings (np2 built-in menu) | The original settings screens of Neko Project II |
| Manage files | Open the work folder in the Files app of the device |
| Settings | Mouse speed, tap clicks, keyboard height, extended memory, CPU multiplier and more |

## Disk images

There are two ways to insert an image.

- **Open a file on this device directly**: Uses a file on the device (in the Download folder, for example) as is. Writes go to the original file. Files you have opened stay in the history in the menu. When there are too many, the oldest are dropped, but those used by a state or the resume data are kept (since v0.86-a63). Items that can't be opened now, for example because the SD card is removed, are marked "can't be opened now" (tap one and you can also remove it from the history). The same file can't be inserted into two drives (even if you pick it through different locations in the file picker, such as "SD card" and "Downloads").
- **Import from this device (copy)**: Copies the file to the app's work folder and uses the copy. If an image with the same name is in use, it is not replaced even if you choose "Overwrite" (since v0.86-a55). Eject it first, then import. For an HDD, a reset is needed after removing it. Long names, over about 60 Japanese characters, are shortened at the end when imported (since v0.86-a63).

The same image can't be inserted into two drives (it would be corrupted).
Images in use can't be rewritten, deleted or renamed from the file manager.

### Supported formats

| Type | Formats (extensions) |
|---|---|
| FDD | D88 (.d88 .88d .d98 .98d), FDI (.fdi), raw (.xdf .hdm .dup .2hd .tfd .flp .img), DCP/DCU (.dcp .dcu), NFD (.nfd), Virtual98 (.fdd), BKDSK (.hdb and others) |
| HDD (IDE) | .thd, .nhd, .hdi, .slh, .vhd (VirtualPC fixed and dynamic), raw without a header (.img .raw, since v0.86-a58) |
| HDD (SCSI) | .hdd, .nhd, .hdi, .hdn/.hds (RaSCSI), .vhd |
| CD-ROM | .iso, raw images (.bin .img), .cue + .bin, .ccd/.cdm + .img, .mds + .mdf |

FDI and raw floppy images can represent only disks whose layout is the same throughout. For disks where only the first track has a different sector length, such as N88-BASIC 2HD disks, use D88, or BKDSK (.hdb, 1,021,696 bytes) or DCP in that layout.

Since v0.86-a71, FDI and raw floppy images can be formatted with 256 bytes/sector (26 sectors for 2HD, 16 sectors for 2DD) and still be used after formatting or reinserting. Formatting a 1.25 MB, 80-cylinder raw image in the same 1.25 MB format no longer shrinks it to 77 cylinders. A raw 640 KB image with 256 bytes/sector can't be told apart from one with 512 bytes/sector by size alone, so give it the extension .ddb.

v0.86-a73 fixed cases where a failed floppy read or write was reported to the guest as a success. If the image can't be written (no free space, SD card removed and so on), or a side or sector that is not on the disk is accessed, an error is returned. Sectors written to a D88 are written to the image file immediately. It also fixed a case where, with D88 images in two drives, formatting one could overwrite one track of the other with the formatted data.

Since v0.86-a73, the first track (128 bytes/sector) of N88-BASIC 2HD .hdb and DCP images is read and written correctly.

For raw HDD images without a header (.img .raw), the number of heads and sectors is taken from the PC-98 partition table in the image. If it can't be determined from the table, the image is opened with 8 heads and 17 sectors (16 heads and 63 sectors for 4351 MB or larger). Decompress .gz and .xz files first. An image made from a disk with a layout other than 8 heads and 17 sectors (such as 5 heads) does not boot if the layout can't be determined from the partition table. Floppy .img files and files whose size is not a multiple of 512 can't be opened. Do not select CD .img files either (most show a message that they can't be opened, but some, such as those starting with an audio track, may be opened as an HDD).

Connecting a SCSI disk makes the SCSI BIOS appear (D2000h–D5FFFh). It may conflict if the guest has a fixed UMB range set in EMM386 or similar. In that case, exclude this range from the UMBs.

## CD-ROM

The CD-ROM drive is connected as the IDE secondary master (PC-9821 configuration). Since v0.86-a85, "CD-ROM position" in "Settings" can move it to the HDD2 position (primary slave). This is for systems such as FreeBSD(98) 15.1 that do not use the second IDE channel. It is off by default and takes effect after a reset. It can't be used together with HDD2 (while an image is in HDD2, the drive stays the secondary master). For Windows and MS-DOS, leaving it off is recommended.

- **.iso and raw images**: Select the file as is.
- **Formats split into a table-of-contents file and an image file**: Select both together in the file picker (long-press to select multiple files). If you select only the table-of-contents file, you are asked to select the image file.
  - .cue and .bin (the FILE name written in the .cue)
  - .ccd or .cdm, and the .img with the same name
  - .mds, and the .mdf with the same name
- Audio tracks (CD-DA) can be played from .cue and .ccd. A .cue with a separate file for each track (multiple FILE lines, WAVE) can't be used. Use an image combined into a single .bin.
- "CD プレーヤー" (CD Player) in Windows 98 can play audio CDs (since v0.86-a50): play, pause, stop, track skip, fast-forward and rewind work. Adjust the volume with the slider under "音楽 CD" (CD Music) in "マルチメディアのプロパティ" (Multimedia Properties). Up to v0.86-a49, pressing play produced no sound.
- With MS-DOS 6.2 and NECCDD.SYS, audio tracks can be played from a specified position (since v0.86-a50). Up to v0.86-a49, the track list and the playback position could be off. DOS software can't change the volume of audio tracks (NECCDD.SYS does not support it).
- In the Windows NT 4.0 CD Player, stop works right away (since v0.86-a50). Up to v0.86-a49, the sound did not stop.
- If you continue an MS-DOS session from resume data or a state saved by v0.86-a49 or earlier, the driver may still remember the old track list. Reinsert the CD or reset to fix this.
- Trying to play a data track as audio returns an error (since v0.86-a53). When playback runs from an audio track into a data track, it stops just before the data. Up to v0.86-a52, this could produce noise at full volume.
- Audio tracks play at the correct pitch and speed even if the "sampling rate" is not 44100 (since v0.86-a54). Up to v0.86-a53, the pitch and speed changed.
- The "デジタル CD 再生" (digital CD playback) option of Windows 2000 (in the CD-ROM properties in Device Manager) can also play audio tracks (since v0.86-a49; tested with .cue). It needs the Mate-X PCM driver. Windows asks you to confirm because the drive is "not supported", but you can go ahead and use it. The loudness is set by the "CD オーディオ" (CD Audio) slider in "ボリューム コントロール" (Volume Control). On the Windows 2000 installation used for testing it was at about 1/4 at first; at maximum, it is as loud as analog playback. It uses a lot of CPU, so with a low multiplier there are short dropouts. On the XZ3, it broke up at 16x but not at 24x (except for the first few minutes after startup).
- If you swap or eject a CD while Windows 2000, 98 or NT 4.0 is reading it, that read returns an error (since v0.86-a53). Copy any file that was being copied again. COPY in a Windows 98 DOS window may say that the file was copied even after the error and leave a short file. Up to v0.86-a52, data from the new CD could be mixed in without any error. It is best to swap CDs only after reading has finished.
- In MS-DOS and FreeDOS(98), swapping a CD during a read can still mix in data from the new CD. Always wait until reading has finished. In FreeDOS(98) (PATACD.SYS), the listing of the previous CD may still appear after a swap. Reset if that happens.
- With PREGAP in a .cue (a gap that is not in the image), the gap is silent and the track plays from the correct position (since v0.86-a68). Up to v0.86-a67, the start of the next track played during the gap, and with a .cue whose data is 2048 bytes/sector (MODE1/2048), audio tracks sometimes did not play.
- MODE2 (CD-ROM XA) data tracks can be read (since v0.86-a68): MODE2/2352 and MODE2/2336 in .cue, MODE=2 in .ccd, .mds, and raw images with 2352 bytes/sector. Up to v0.86-a67, they could not be opened, or the contents were shifted by 8 bytes.
- The CD capacity (READ CAPACITY) is reported correctly, and the track list and playback position are returned in the form the guest asks for (time or address) (since v0.86-a68). Nothing visible changes in Windows 2000, 98, NT 4.0 or MS-DOS. The FreeBSD(98) 15.1 kernel does not use the second IDE channel, so turn on the "CD-ROM position" setting to make it recognize the CD-ROM drive (since v0.86-a85).

### Guest setup example (MS-DOS 6.2)

Add these two lines to CONFIG.SYS.

```
DEVICE=NECCDD.SYS /D:CD101
LASTDRIVE=Z
```

After startup, this command makes the CD-ROM drive Q:.

```
MSCDEX /D:CD101 /L:Q
```

### Guest setup example (FreeDOS(98))

FreeDOS(98) has been confirmed to work with the combination of PATACD.SYS and SHSUCDX.COM.

## Installing Windows 2000

Setup of Windows 2000 Professional (the PC-98 version) has been confirmed to complete on the XZ3 (v0.86-a13). It takes a long time, so keep the device charging.

### What to prepare

- **Extended memory and CPU multiplier**: Under "Extended memory and CPU multiplier" in "Settings", set the extended memory to 63 MB and choose a CPU multiplier (see "[CPU multiplier guidelines](#cpu-multiplier-guidelines)" below). When you close the settings, you are asked whether to reset now; choose "Reset" (since v0.86-a26; before that, you had to edit `ExMemory=` and `clk_mult=` in np2.cfg).
- **HDD image**: Choose "Create a new disk image…" in the menu, then "HDD IDE (nhd)" and 2GB (since v0.86-a26; 1GB, 2GB and 4GB are available). Creating it takes a few minutes, and the storage that holds the work folder needs slightly more free space than the image size. You can also put an .nhd made on a PC on the device.
- **An MS-DOS HDD image with a CD-ROM driver**: The first part of setup starts from MS-DOS (see the [guest setup example](#guest-setup-example-ms-dos-62)).
- Leave "Decode I/O ports with all 16 bits (PC-9821)" in "Settings" on (the default).

### Steps

1. Put the MS-DOS image in HDD1 and the image for Windows 2000 in HDD2, then reset.
2. Use FORMAT in MS-DOS to create a partition on the Windows 2000 image and format it.
3. Insert the Windows 2000 CD into the CD-ROM drive, run MSCDEX, then run `NEC98\WINNT.EXE` on the CD. For example, if the CD is Q: and the partition for Windows 2000 is B:

```
Q:\NEC98\WINNT.EXE /s:Q:\NEC98 /t:B:
```

4. When the files have been copied, the PC restarts and goes on to text-mode setup and then GUI setup. Follow the instructions on the screen.

You can also start from the setup boot disks (since v0.86-a19). Copy the boot disk images `BOOTDISK\NEC98\CDBOOT1.IMG` to `CDBOOT4.IMG` (1.44 MB) from your own Windows 2000 CD to the device. They are not included in this app or this repository. CDBOOT1.IMG to CDBOOT4.IMG directly under `BOOTDISK\` are for PC/AT; on a PC-98 the screen stays black and nothing starts (the volume labels and sizes are the same, so take care not to mix them up). Be sure to use the ones in `BOOTDISK\NEC98\`. Insert the first disk into FDD1 and reset, then swap the disk in FDD1 when asked. This has been confirmed up to the point where text-mode setup creates partitions and starts copying files from the CD.

### How long it takes

On the XZ3 with a CPU multiplier of 32x, GUI setup takes about two and a half hours.

- During "最後のタスクの実行" (Performing Final Tasks), "設定を保存しています" (Saving settings) may look stuck for a long time. It is not; just wait.
- Do not close the app or switch to another app partway through (resume data is saved, but it is best not to interrupt a long process).

### CPU multiplier guidelines

The CPU multiplier in "Settings" can be set from 1x to 256x (since v0.86-a26; up to 128x until v0.86-a84; the slider in the built-in menu goes up to 16x). Raising it does not make things faster than the device can manage. Beyond that point, the guest clock and sound just fall behind real time, and more frames are dropped. On the XZ3, 256x was almost the same as 128x. On the Pixel 9a, 256x made Windows 2000 startup shorter still (see the table below).

When the clock and sound need to stay in step (games, music and so on), use a multiplier at which time does not fall behind. To speed up installing or starting Windows 2000, go higher.

Since v0.86-a39, the guest clock (the emulator's calendar) advances by the actual length of each screen frame. Up to v0.86-a38, each frame was counted as 1/56.4 seconds, so on 31 kHz screens (such as 640×480 in Windows 98) the clock ran about 6.6% fast. It still falls behind at multipliers the device can't keep up with.

The PC-98 timestamp counter that software uses to measure short times (ARTIC, I/O 5Ch–5Fh) keeps running without stopping in x86_64 environments (such as the Android emulator on a PC) since v0.86-a80. Up to v0.86-a79, on x86_64, it could stop for a while about 27 seconds after startup at 16x, or about 7 seconds at 64x. This does not happen on arm64 devices such as phones (confirmed on the XZ3).

Since v0.86-a60, memory access is faster in operating systems that use paging, such as Windows. On the XZ3, compared with v0.86-a59, Windows 2000 startup was about 27% shorter at 64x and about 8% shorter at 32x, and copying files at 32x was about 18% shorter. Windows 98 startup (32x) barely changed. Most MS-DOS software does not use paging, so its speed is the same.

Since v0.86-a62, instruction execution and memory access are faster still, including in MS-DOS and other systems without paging. On the XZ3, compared with v0.86-a61, startup at 64x was shorter by about 18% for Windows 2000, 16% for Windows 98 and 27% for FreeBSD, and a calculation-heavy MS-DOS task at 128x was about 17% shorter. At multipliers the device could already keep up with, the time does not change (such as Windows 2000 startup and file copying at 32x on the XZ3).

Since v0.86-a82, frequently used instructions run back to back in a dedicated loop, which is faster again. On the XZ3, compared with v0.86-a81, Windows 2000 startup was about 27% shorter at 128x and about 24–31% shorter at 64x with No Wait; copying files (64x with No Wait) was about 28% shorter, N88-BASIC calculations (128x) about 59%, and a calculation-heavy MS-DOS task (128x) about 9%. Windows 98 startup (64x with No Wait) was about 5% shorter. At 64x or lower without No Wait, startup time barely changes, but the device's CPU is busy for less time.

In v0.86-a82, when MS-DOS itself was placed in the HMA (DOS=HIGH in CONFIG.SYS), DOS ran slower than in v0.86-a81 (though correctly). v0.86-a83 fixed this, and that code also runs in the dedicated loop. On the XZ3, compared with v0.86-a82, repeating DIR 240 times (128x) was about 60% shorter, and Windows 2000 and Windows 98 startup (64x with No Wait) about 6% shorter.

Since v0.86-a84, the arm64 build is optimized with a profile of the most frequently executed code, recorded by actually running various operating systems (PGO). On the XZ3, compared with v0.86-a83, Windows 98 startup (64x with No Wait) was about 16% shorter and Windows 2000 startup (128x) about 5% shorter. Windows 2000 at 64x with No Wait, MS-DOS calculations and file copying barely changed. How to record the profile is described in [app/src/main/cpp/pgo/README.txt](app/src/main/cpp/pgo/README.txt) (in Japanese).

| Device | Multiplier at which the clock and sound keep up | For speed |
|---|---|---|
| Xperia XZ3 (Snapdragon 845) | 24x (for light work only, the clock keeps up even at 128x) | 32x–128x (to the logon screen: about 1 min 20 s at 32x, about 55 s at 64x, about 40 s at 128x. During heavy work such as copying files, the clock and sound fall behind by a little under 10% at 32x and 48x, about 10% at 64x and about 40% at 128x) |
| Pixel 9a (Tensor G4) | 64x (measured with v0.86-a26) | 128x–256x (to the logon screen: with the LAN board on, about 33 s at 128x and 26–31 s at 256x; with it off, about 17 s at 256x. With the LAN board on, waiting for the network connection makes startup longer, and the time varies from run to run) |

The times are for Windows 2000 from power-on. They are up to the logon screen, measured on the XZ3 with v0.86-a60 for 32x, and with v0.86-a82 for 64x, 128x and the clock delays, and on the Pixel 9a with v0.86-a85 and v0.86-a86 (63 MB of extended memory at 256x).

"No Wait" and "Auto frame" to "1/4 frame" under "Screen" in "Advanced settings (np2 built-in menu)" also affect speed (measured on the XZ3).

- **No Wait**: Runs as fast as the device can, without keeping time. Disk-heavy work such as installation and copying files gets about 10–20% faster (at 32x on the XZ3, Windows 2000 startup went from about 125 to about 100 seconds, and copying 11.7 MB from about 15 to about 11.5 seconds). However, while the guest is idle, the clock and sound run dozens of times faster than real time, and a single key press may enter the same character many times. Use it only for the duration of such work, and turn it off when typing or when you are done.
- **Frame skip (Auto frame, Full frame, 1/2 to 1/4 frame)**: The speed barely changes. Normally, leave it at Auto frame.

### Service Pack 4 and Update Rollup 1

Service Pack 4 and Update Rollup 1 (both the NEC98 versions) have been confirmed to work (v0.86-a14).

### Notes on use

- **Swapping CDs**: If you change the CD-ROM image while Windows 2000 is running, the new CD appears within a few seconds (since v0.86-a15). Any open Explorer window for it closes, as on a real machine. When Windows asks you to insert a CD, change the CD in the menu first, then press OK.
- **Floppies**: Windows 2000 can read and write floppies (since v0.86-a19). If a bootable floppy is in any drive at power-on or reset, the PC starts from it before the HDD. Eject floppies before starting Windows 2000, and insert them afterwards.
- **COM1**: COM1 is installed normally as "通信ポート (COM1)" (Communications Port) under "ポート (COM と LPT)" (Ports) in Device Manager (since v0.86-a25; before that, it appeared under "その他のデバイス" (Other devices) with a "!"). Nothing is connected to COM1. A Windows 2000 installed with v0.86-a24 or earlier is updated automatically when started with v0.86-a25 or later. If you return to Windows 2000 from resume data saved by v0.86-a24 or earlier, restart Windows once to update it.
- **Shutdown**: When you shut down Windows 2000 and it says that it is safe to turn off the computer, "The guest has stopped" appears about 2 seconds later (since v0.86-a27). "Exit the app" closes the app, and the next launch starts from power-on without resuming. "Reset" starts the PC again. "Close" leaves the stopped screen as it is; even if you then use "Exit" in the menu, the next launch starts from power-on. The message does not appear when you restart Windows.
- **Normally, use resume**: With an OS that keeps writing to the disk while it runs, such as Windows 2000, loading a quick save (or a state) shows a message that the disks differ from the current ones. "Load anyway" can corrupt the disk, so normally use resume (close the app and open it again).
- **If the app is stopped**: If the app stops while it is in the foreground (force-stopped, crashed, updated and so on), it is the same as turning off the power of a real PC. Windows may check the disk (CHKDSK) at the next start. In rare cases the disk is damaged and won't boot, just as on a real machine, so shut down Windows before you finish, and keep backups of important disk images. If it no longer boots, see "If Windows stops booting with STOP 0x7B" below.

### If Windows stops booting with STOP 0x7B

After the app has been stopped, for example, Windows 2000 may stop during startup with STOP 0x0000007B (INACCESSIBLE_BOOT_DEVICE) and no longer boot. You can sometimes repair this with the app alone, using `chkdsk /p` in the Windows 2000 Recovery Console. Make a backup of the damaged disk image before you begin.

What you need:

- The four setup boot disks (`BOOTDISK\NEC98\CDBOOT1.IMG` to `CDBOOT4.IMG` on your own Windows 2000 CD; see [Steps](#steps))
- The Windows 2000 Administrator password

Steps:

1. Leave the damaged disk image in the HDD. Insert the first boot disk into FDD1 and choose "Reset" in the menu.
2. Following the instructions on the screen, change FDD1 to disks 2, 3 and 4, pressing Enter each time.
3. Press R at "セットアップへようこそ" (Welcome to Setup), then C (Recovery Console) at "修復オプション" (Repair Options).
4. When asked which Windows 2000 installation to log on to, press 1 and Enter, then type the Administrator password and press Enter.
5. Run `chkdsk e: /p` (`e:` is the drive that contains Windows; it is shown in the prompt). It finishes with a message that one or more errors were found.
6. Remove the floppy with FDD1 → "Eject" in the menu, then run `exit`. Windows 2000 restarts.

## Installing Windows 98 SE

Since v0.86-a37, Windows 98 Second Edition (the PC-98 version) can be set up on a new image all the way to a usable desktop (confirmed on the XZ3 at 16x). The desktop and taskbar appear, folders open with a double-click, and the "Windows の終了" (Shut Down Windows) dialog works. Since v0.86-a39, Windows 98 uses IDE disks with its protected-mode (32-bit) driver. Since v0.86-a41, it uses the CD-ROM drive in protected mode as well. The "ようこそ" (Welcome) screen after logon opens at 16x, 24x and 32x ([Known limitations](#known-limitations)).

Up to v0.86-a36, helper programs stopped responding during the final configuration after a restart ("日付と時刻" (Date/Time) and so on), and the desktop showed only the background. Even on an image where setup had been completed, Explorer stopped responding when you double-clicked a folder. Windows 98 measures time with the high-resolution timer of the PC-9821 (I/O 22h and 128h, IRQ 15, INT 1Ch AH=80h and 81h). Because this timer was missing, its waits never ended. Since v0.86-a37, the same high-resolution timer as in Neko Project 21/W rev107 runs on all models. The upper 2 bits of 0000:04F3 in the BIOS work area (elapsed days) are set so that the date in Windows 98 matches the calendar (this differs by one from NP21/W).

In v0.86-a37, Welcome ended with a divide-by-zero error at every logon. Welcome reads QueryPerformanceCounter (a Windows timer) when it measures the CPU speed. The compatible BIOS (INT 1Ch) was restoring the timer period that Windows 98 had set, so this value did not advance and the measured time was 0. Since v0.86-a38, the compatible BIOS does not write to the timer in V86 mode when Windows protects the timer ports (the same check as Neko Project 21/W). The same version also sets the "buffer empty" flag of the PC-9801-86 PCM under the same condition as NP21/W (Windows 98 could keep waiting for this flag with interrupts disabled).

Up to v0.86-a38, Windows 98 used the disks in "互換モード" (compatibility mode, through INT 1Bh of the BIOS). The Windows 98 IDE driver looks for IDE devices in 0000:05BAh of the BIOS work area, then has the BIOS read the disk and watches whether the BIOS uses the IDE ports. The compatible BIOS of this app did not write to the work area or go through the IDE ports, so Windows 98 did not use its IDE driver. In compatibility mode, the Windows timer stopped for a while each time the disk was read, and Welcome sometimes ended with a divide-by-zero error. Since v0.86-a39, the app writes 05BAh as NP2kai does, and INT 1Bh for HDDs actually reads and writes the IDE ports (the "BIOS I/O emulation" of NP2kai, used only when Windows protects the IDE ports in V86 mode). The CD-ROM stayed in compatibility mode (NECCDD.SYS) until v0.86-a40 (see below).

Since v0.86-a40, when the IDE data port (640h) is read or written in blocks with REP INSW, INSD, OUTSW or OUTSD, each word takes one clock. This is faster than a real machine, and it makes copying files and disk access in Windows 98 about twice as fast at 16x on the XZ3.

Since v0.86-a41, the CD-ROM drive also runs in protected mode (32-bit) (no drive is listed in compatibility mode on the "パフォーマンス" (Performance) tab any more). The Windows 98 IDE driver sends IDENTIFY DEVICE (ECh) to the device, and uses the CD in protected mode if the CD-ROM device refuses while leaving the ATAPI signature (EB14h in the cylinder registers), as ATA specifies. Up to v0.86-a40, this app only refused and did not leave the signature, so the CD stayed in compatibility mode with NECCDD.SYS and MSCDEX. Since v0.86-a41, it leaves the signature as Neko Project 21/W and NP2kai do. You do not need to edit CONFIG.SYS or AUTOEXEC.BAT. When Windows 98 starts using the CD in protected mode, it disables the MSCDEX line in AUTOEXEC.BAT by adding "rem - By Windows Setup -" at the beginning (as on a real machine).

In v0.86-a39 and a40, reading the CD drive (Q:) from a Windows 98 DOS window, for example, could hang or report that the device was not ready (because the HDD in protected mode and the CD in compatibility mode were connected to the same IDE). Since v0.86-a41, the CD is also in protected mode and this no longer happens.

v0.86-a42 fixed a case at 16x–32x where, after exiting with folder windows open, the next startup could stop with exception 0E (in VWIN32 or VMM) shortly after logon. When a page fault occurred while a protected-mode far CALL was pushing onto the stack, the instruction was retried with ESP already moved (it now works the same way as in NP2kai and NP21/W).

Since v0.86-a43, when a page fault occurs while pushing onto the new stack in a call gate from an outer to an inner privilege level, the instruction is retried from its original state. The privilege checks on the return of RETF and IRET now also follow the Intel documentation (the same as NP2kai and NP21/W). Windows 98 SE, 2000, NT 4.0 and MS-DOS do not use these forms, so their behavior does not change.

Since v0.86-a44, segment limit checks (accesses that exceed the limit by one byte, expand-down segments) work the same way as in Neko Project 21/W and NP2kai. Also, when a fault occurs while pushing onto the stack at the entry of an interrupt or exception, or in ENTER, the instruction is retried from its original state, and a fault at the entry of an interrupt such as the timer no longer crashes the app. Windows 98 SE, 2000, NT 4.0 and MS-DOS hardly use these forms, so their behavior does not change.

Since v0.86-a45, DISKINIT.EXE on the Windows 98 boot disk can initialize a new IDE disk. DISKINIT builds its list from 0000:0457h in the BIOS work area (the device types of DA/UA 80h and 81h). Up to v0.86-a44, the compatible BIOS did not write here and it stayed 0, so nothing appeared under "現在接続されている装置" (currently connected devices) (btnpart and FDISK of FreeDOS do not look here, so they worked). Since v0.86-a45, the same value as in Neko Project 21/W is written at power-on and reset. On the XZ3, new 512 MB, 2 GB and 4 GB nhd images appeared in the list, and initialization of the 512 MB image was confirmed to complete.

v0.86-a45 fixed the "MS-DOS プロンプト" (MS-DOS Prompt) in Windows 98 staying black. When a DOS window opens, the BIOS (INT 18h) is asked, inside DOS, to start the display. Up to v0.86-a44, the compatible BIOS started the display without performing I/O to the GDC, so Windows believed the display was still stopped and drew the window black. It also stayed black in full screen, and without the window accelerator it could open in full screen with your typing not shown. Since v0.86-a45, when Windows protects the GDC ports in V86 mode, starting and stopping the display (INT 18h AH=0Ch, 0Dh, 40h and 41h) uses real I/O, as in Neko Project 21/W. On the XZ3, text was confirmed to appear both in a window and in full screen, with the window accelerator on (640×480 with 256 colors and 800×600 with 16-bit color) and off.

v0.86-a46 fixed the problem where, after installing Windows 98 or 2000 on an HDD image made with "Create a new disk image…", booting from the HDD stopped with "このハードディスクイメージはフォーマットされていません" (This hard disk image is not formatted). (The image starts with a small IPL that displays this message, and setup takes it to mean that the disk is already initialized and does not replace it.) Only while this small IPL is still at the start of the disk, the compatible BIOS looks for a bootable partition in the partition table and boots from the start of that partition in the same way as a real IPL. If there is no partition, or it is not formatted yet, the message appears as before. On the XZ3, images of Windows 98 (512 MB) and Windows 2000 (2 GB) that had been set up with v0.86-a45 or earlier and could not boot were confirmed to boot as they are and continue setup.

v0.86-a61 fixed the problem where Windows 98 installed on an HDD image made with "Create a new disk image…" used the HDD in compatibility mode. The small IPL at the start of the image lacked a mark that the real IPL written by FDISK and similar tools has (55AAh at 00FEh of the first sector), and Windows 98 does not use its protected-mode IDE driver for an HDD without it. In compatibility mode the Windows timer stops now and then, so Welcome sometimes ended with a divide-by-zero error (more often at higher CPU multipliers). New images now have the mark, and it is added to images made with v0.86-a60 or earlier when you boot from the HDD. You do not need to reinstall.

v0.86-a64 fixed the problem where connecting two IDE HDDs (HDD1 and HDD2) made Windows 98 use both in compatibility mode. When the Windows 98 IDE driver saw the flag that lets Windows 2000 find the second drive (bit 6 of I/O 430h), it took it for a different kind of controller and gave up initializing. Since v0.86-a64, this flag is not set only when the Windows 98 IDE driver reads it. The mark at 00FEh is also added at HDD boot when an image made with "Create a new disk image…" of v0.86-a60 or earlier is used as the second drive. Both take effect after a reset. If you put copies of the same HDD image in HDD1 and HDD2, they stay in compatibility mode (Windows 98 tells the two drives apart by a number it writes in the first sector, so it can't distinguish copies).

v0.86-a65 fixed the problem where creating a partition with `FDISK` in a Windows 98 DOS window stopped responding after the message that the MS-DOS partition was created, and no partition was made. `FDISK` times its beep with the BIOS timer (INT 1Ch AH=02h). Since v0.86-a38, the compatible BIOS does not write to the timer when Windows protects its ports, so the notification from this timer (INT 07h) did not arrive in a DOS window. Since v0.86-a65, the same write is done with x86 instructions and passed to Windows. Other DOS programs that use this timer also work in DOS windows now. Takes effect after a reset.

When you add an empty HDD as the second drive, create a partition with `FDISK`, restart Windows 98, format it, and restart once more (up to v0.86-a64, exit with "MS-DOS モードで再起動する" (Restart in MS-DOS mode) before using `FDISK`). Until it is formatted, the "パフォーマンス" (Performance) tab shows that drive in compatibility mode.

v0.86-a66 fixed the problem where Kana could stay on without being pressed after you opened a DOS window in Windows 98. Characters were entered as kana, "ファイル名を指定して実行" (Run) could not be chosen by key from the Start menu, and even after you turned Kana off, it came on again when you moved to another window. When a DOS window opened, the keyboard initialization of the compatible BIOS (INT 18h AH=03h) reset the keyboard without going through Windows. If Windows was turning on the Kana lamp at that moment, Windows was told that the Kana key had been pressed. Since v0.86-a66, the same write is passed to Windows. A state or resume data saved by an earlier version with Kana stuck on stays that way when loaded, so reset the PC.

v0.86-a47 fixed the problem where a Windows NT 4.0 SP6a image reported at logon that you could not log on because the NetLogon service was not started. IDE disks now answer the power state query (CHECK POWER MODE) in the same way as Neko Project 21/W (up to v0.86-a46 it was answered as unsupported, so the SP6a IDE driver logged warnings and startup stalled for about 2 minutes).

v0.86-a48 fixed a case where the app or the guest could stop while the PC-9801-86 PCM was playing. In Windows NT 4.0, it could stop with the hourglass showing when the logon sound played. The code that generates missing sound could erase scheduled screen and timer events. A rare miscount of the PCM data was fixed as well.

v0.86-a36 fixed the divide-by-zero error during setup (confirmed on the XZ3 at 16x and 32x).

Up to v0.86-a35, setup stopped with "システム エラー：0で除算することはできません。" (System error: cannot divide by zero) at "セットアップの準備をしています" (Preparing setup) after restarting from the HDD (it worked with a CPU multiplier of 2x or lower). When setup measures the CPU speed, it looks at bit 2 of 0045Bh in the BIOS work area (which indicates that the counter at I/O 5Ch exists) and changes how it measures. The compatible BIOS did not set this bit, so on a fast CPU the measured time was 0 and setup divided by 0. Since v0.86-a36, the compatible BIOS sets it.

### How to install

The method tested was installing to an .nhd of about 510 MB (HDD1).

1. Put the image of the Windows 98 boot disk (for PC-98) in FDD1 and the image of the Windows 98 CD in the CD-ROM drive, then reset.
2. In the boot menu, choose the number for "PC-9821Cs2／Xs／Xp…内蔵用" (built into the PC-9821Cs2/Xs/Xp…; NECCDD.SYS). With the default number ("上記ドライバで使用不可の…", for drives that do not work with the drivers above), the CD can't be read and setup does not start.
3. A new image has no partition, so create one with "未アロケート領域を設定" (Configure unallocated space) in setup. Setup formats it. If setup stops and tells you to initialize the disk with DISKINIT.EXE (for example, when the start of the image is blank), press F3 to cancel setup, go to `A:`, initialize the disk with `DISKINIT` or create an MS-DOS partition with `FDISK`, then reset and start again from step 1. Creating a partition with `FDISK` and installing the system with `FORMAT C: /S` is not enough to boot from the HDD. Set BOOT to "可" (enabled) under "状態を変更" (Change status) in `FDISK`.
4. When you are told to remove the disk from the floppy drive, eject it with FDD1 → "Eject" in the menu, then press Enter. After the PC starts from the HDD, choose the same CD driver as in step 2 in the boot menu.
5. Follow the instructions on the screen. Setup copies files, configures hardware and performs the final configuration, and after a restart the desktop appears (about 3 hours at 16x from copying files to the desktop). On the Pixel 9a at 256x with 240 MB of extended memory, it took 17 minutes to the logon screen and 18 minutes to the "ようこそ" (Welcome) screen (measured with v0.86-a86; an earlier measurement at 64x was 48 and 51 minutes). No drive was in compatibility mode, and Device Manager showed no "!" marks.

### When updating from an older version

- The compatible BIOS sets the 0045Bh bit at power-on and reset. If you continue from resume data or a state saved by v0.86-a35 or earlier, the old behavior remains until you reset. Takes effect after a reset.
- The high-resolution timer starts from its initial state even when you continue from resume data or a state saved by v0.86-a36 or earlier. However, the time in the BIOS work area (0000:04F1–04F3) takes effect after a reset. Reset once before using Windows 98.
- The compatible BIOS writes the IDE work area (0000:05BAh) at power-on and reset. If you continue from resume data or a state saved by v0.86-a38 or earlier, Windows 98 stays in compatibility mode. Takes effect after a reset.
- Protected mode for the CD-ROM is decided when Windows 98 starts. If you continue from resume data or a state saved by v0.86-a40 or earlier, the CD stays in compatibility mode. Takes effect after a reset.
- If you start a Windows 98 that has run once on v0.86-a41 with v0.86-a40 or earlier, the CD drive disappears (because the MSCDEX line in AUTOEXEC.BAT is disabled). When going back to v0.86-a40 or earlier, remove "rem - By Windows Setup - " from the beginning of the MSCDEX line in AUTOEXEC.BAT (in v0.86-a39 and a40, the CD may still be unreadable because of the problem described above).
- The fix for exception 0E (v0.86-a42) changes how an instruction works, so it applies without a reset even when you continue from resume data or a state saved by v0.86-a41 or earlier.
- The call gate, RETF and IRET fixes (v0.86-a43) also change how instructions work, so they apply without a reset even when you continue from resume data or a state saved by v0.86-a42 or earlier.
- The stack and segment limit fixes (v0.86-a44) also change how instructions work, so they apply without a reset even when you continue from resume data or a state saved by v0.86-a43 or earlier.
- The compatible BIOS writes 0000:0457h at power-on and reset. If you continue from resume data or a state saved by v0.86-a44 or earlier, the disk does not appear in the DISKINIT list. Takes effect after a reset.
- The DOS window display fix changes the form of the INT 18h entry in the compatible BIOS, so if you continue from resume data or a state saved by v0.86-a44 or earlier, DOS windows stay black as before. Takes effect after a reset (continuing from resume data of a version equivalent to v0.86-a44 was confirmed on the XZ3).
- The fix for booting from new images (v0.86-a46) is in what the compatible BIOS does at boot, so it takes effect after a reset if you continue from resume data or a state saved by v0.86-a45 or earlier (the image is not modified).
- The Windows NT 4.0 SP6a logon fix (v0.86-a47) only changes how IDE answers; the state format is the same. Resume data and states from v0.86-a46 or earlier can be read as they are.
- The fix for stopping with the PC-9801-86 PCM (v0.86-a48) does not change the state format. Resume data and states from v0.86-a47 or earlier can be read as they are. However, anything saved after it had stopped stays stopped when loaded in v0.86-a48. Reset the PC.
- Digital CD playback and the choice of LAN board IRQ (v0.86-a49) do not change the state format. Resume data and states from v0.86-a48 or earlier can be read as they are. However, in a Windows 2000 session continued from them, "デジタル CD 再生" (digital CD playback) still makes no sound (Windows checks at startup whether the CD-ROM supports it and remembers the result). It works after you restart Windows.
- The audio CD fixes (v0.86-a50) do not change the state format. Resume data and states from v0.86-a49 or earlier can be read as they are.
- The sound dropout fix (v0.86-a51) does not change the state format. Resume data and states from v0.86-a50 or earlier can be read as they are.
- The change that lets NT 4.0 use both the PC-9801-86 and the Mate-X PCM, and the Mate-X PCM IRQ 5 fix (v0.86-a52), do not change the state format. Resume data and states from v0.86-a51 or earlier can be read as they are. If they were saved with IRQ 5 by v0.86-a51 or earlier, the IRQ becomes correct after you restart Windows.
- The fixes for playing data tracks and for swapping CDs during a read (v0.86-a53) do not change the state format. Resume data and states from v0.86-a52 or earlier can be read as they are.
- The fixes for resume when going to the background and for the pitch of audio tracks (v0.86-a54) do not change the state format. Resume data and states from v0.86-a53 or earlier can be read as they are.
- The CD image and CD command fixes (v0.86-a68) do not change the state format. Resume data and states from v0.86-a67 or earlier can be read as they are.
- What happens when you use the BIOS of a real machine (BIOS.ROM) has not been checked.

## Larger screens (window accelerator)

You can use the window accelerator (Cirrus Logic CL-GD5430) that was built into the PC-9821Xe10 and other models (since v0.86-a33; screens of 800×600 or larger and 16-bit color since v0.86-a34). With its driver installed, Windows 2000 runs on the window accelerator screen. Since v0.86-a89, you can also choose the CL-GD5446, a PCI window accelerator (see [Using the PCI CL-GD5446](#using-the-pci-cl-gd5446)). Unless noted otherwise, this section describes the CL-GD5430.

- Available modes are 640×480 (256 colors, High Color (16-bit), True Color (24-bit)), 800×600 (256 colors, High Color (16-bit)) and 1024×768 (256 colors). All were confirmed on the XZ3. As on a real PC-9821Xe10 (1 MB of VRAM), 1024×768 offers no more than 256 colors.
- At 800×600 with 16-bit color, the driver fills areas with the CPU because there is only 1 MB of VRAM, as on the real machine. Dragging windows was slow in v0.86-a34, but in the current version it is about as fast as in the other modes (confirmed with Windows 2000 on the XZ3).
- v0.86-a88 speeds up software that draws directly to VRAM. In a test program on the XZ3, fills and copies ran about 80 times as fast as in v0.86-a87, and pixel-by-pixel drawing about 13 times as fast. The speed of dragging windows in Windows 2000 is almost unchanged.
- Since v0.86-a90, only the screen rows that changed are converted and sent to the display. With Windows 2000 on the XZ3, the time spent on showing the screen is 6–23% shorter than in v0.86-a89 (16–23% while dragging windows). This is expected mainly to reduce battery use and heat; everyday speed stays about the same.
- While the menu is open, the window accelerator screen is reduced to 640×480 and shown below the menu.
- The window accelerator screen is scaled smoothly so that the strokes of characters have an even width (the PC-98 screen is shown as before).
- At power-on, the PC starts with the PC-98 screen, and switches to the window accelerator screen when the Windows 2000 driver starts. When you exit Windows, it returns to the PC-98 screen.
- Both screens have an aspect ratio of 4:3. Mouse and touch operation is also the same.
- Startup speed does not depend on this setting. On the XZ3, the time until the Windows 2000 logon screen was about 103 seconds with it on and about 105 seconds with it off.
- In Device Manager of Windows 98, the display adapter appears as "PC-9821 GD5430,GD5440 (Cirrus)". The Windows 98 INF gives this name to the built-in window accelerators of the PC-9821Xe10 and others, so a real machine is expected to show the same. The driver used is the same as for the entry named "Xe10".

### Where the setting is

In "Settings" from the menu, choose "CL-GD5430 (built into the PC-9821Xe10)" for "Window accelerator" under "Screen". It takes effect after a reset. If Windows 2000 is running, shut it down before you reset.

### Before you begin

Make a backup of the disk image (the HDD image that contains Windows 2000). You will need it if you want to go back after installing the driver, or if Windows no longer starts properly. Exit the app, then copy the image under another name with "Manage files", or copy it to a PC.

### Installing the driver

The driver is on the Windows 2000 CD.

1. Turn on the window accelerator in the settings and start Windows 2000. At this point it still uses the PC-98 screen.
2. Insert the image of the Windows 2000 CD with CD-ROM in the menu.
3. In Control Panel, open "ハードウェアの追加と削除" (Add/Remove Hardware) and press "次へ" (Next).
4. Choose "デバイスの追加/トラブルシューティング" (Add/Troubleshoot a device) and press "次へ".
5. When detection finishes, choose "新しいデバイスの追加" (Add a new device) in the list and press "次へ".
6. Choose "いいえ、一覧からハードウェアを選択します" (No, I want to select the hardware from a list) and press "次へ".
7. Choose "ディスプレイ アダプタ" (Display adapters) as the hardware type and press "次へ".
8. Choose "NEC" as the manufacturer and "内蔵アクセラレータ(CIRRUS LOGIC社製GD5430)" (Built-in accelerator, Cirrus Logic GD5430) as the model, press "次へ", then "次へ" again.
9. Press "完了" (Finish) and restart Windows.
10. After the restart, the screen switches to the window accelerator before logon. You can choose the screen area and colors under "設定" (Settings) in "画面のプロパティ" (Display Properties).

### Turning it off again

- Shut down Windows 2000, turn the setting off, and reset. Even with the driver still installed, Windows starts on the PC-98 screen when the setting is off (confirmed on the XZ3).
- Resume data and states saved with it on can't be read with it off (those saved with it off can be read with it on). If you close the app with Windows running and the setting on, then turn it off before opening the session again, the previous session can't be loaded with the current configuration, and the PC starts from power-on. Windows was not shut down in this case, so it may check the disk at the next start.
- Resume data and states saved with it on include the contents of the window accelerator screen, so they are about 4 MB larger than with it off. v0.86-a32 and earlier can't read them.

### Using the PCI CL-GD5446

If you choose "CL-GD5446 (PCI)" for "Window accelerator" under "Screen" in "Settings", the PC acts as a PC-98 with a PCI bus and a CL-GD5446 board (2 MB of VRAM) (since v0.86-a89; takes effect after a reset). It works with Windows 2000, 98 and NT 4.0, but not with MS-DOS or Windows 95.

The PCI bus is always on while the CL-GD5446 is chosen. Since v0.86-a91, you can also turn it on with the CL-GD5430 or with the window accelerator off, using "Use the PCI bus" under "Screen" (off by default; it starts on if the CL-GD5446 was chosen in v0.86-a90 or earlier). Choose this if you want to use Windows 2000 with both the CL-GD5430 and the CL-GD5446.

- It offers larger screens and more colors than the CL-GD5430. With Windows 2000, High Color (16-bit) at 800×600 and 1024×768 and 256 colors at 1280×1024 were confirmed on the XZ3.
- Dragging windows is about as fast as with the CL-GD5430 (with Windows 2000 on the XZ3, the number of screen updates was the same or slightly higher, and CPU time was 3–4% longer).
- True Color (24-bit) at 800×600 also works. Up to v0.86-a91, small color glitches appeared on scroll bars and similar parts (fixed in v0.86-a92).
- Make a backup first if you want to try it with a Windows image you already use.

For each OS:

- **Windows 2000**: Choose the CL-GD5446, reset, and then set up Windows 2000 from scratch. The CL-GD5446 and the PCI bus are detected during setup, and you do not have to install the driver by hand (about 48 minutes at 128x on the XZ3, not counting the time spent waiting for input). If a PCI bus is added or removed after setup, Windows 2000 stops at a blue screen (STOP 0x0000007B) while starting. If it stops, set "Use the PCI bus" and the window accelerator back to the choices used for the setup and reset, and it starts as before. An image set up with the PCI bus off can't be used with the CL-GD5446.
- **Switching between the CL-GD5430 and the CL-GD5446 in Windows 2000**: If Windows 2000 was set up with the CL-GD5446, you can switch the window accelerator as long as "Use the PCI bus" is on. The CL-GD5430 is not detected automatically, so add its driver once, the first time you start with the CL-GD5430 (the screen is 640×480). In "ハードウェアの追加と削除" (Add/Remove Hardware) in Control Panel, choose to add a device, then a new device, then to select it from a list, then ディスプレイ アダプタ (Display adapters) → NEC → "内蔵アクセラレータ(CIRRUS LOGIC社製GD5430)", and restart. After that, it starts with either one. With the CL-GD5446, Device Manager shows "!" on the CL-GD5430, but you can leave it as it is.
- **Windows 98**: You can use your existing image. Add "PCI バス" (PCI bus) with "ハードウェアの追加" (Add New Hardware) in Control Panel, and the CL-GD5446 is found automatically. On an image that was used with the CL-GD5430, the old "PC-9821 GD5430,GD5440 (Cirrus)" may conflict. Remove the old one in Device Manager and restart. In v0.86-a89 and a90, "PCI ステアリング用 IRQ ホルダ" (IRQ Holder for PCI Steering) takes IRQ 3 and 5, so the Mate-X PCM conflicts if it is set to 3 or 5 (10 works). Since v0.86-a91, PCI does not take any IRQ. If you already set it to 10, you can leave it as is.
- **Windows NT 4.0**: You can use your existing image. An 800×600 screen with 65536 colors appeared with the driver that was already installed (confirmed with SP6a).

Resume data and states can't be shared between the CL-GD5430 and the CL-GD5446, or between the PCI bus on and off. Video overlay is not supported.

## LAN (connecting to the Internet)

You can use a LAN board (MELCO LGY-98, NE2000 compatible) (since v0.86-a35). With its driver installed in Windows 2000, the guest can view websites and download files by FTP.

- The NAT inside the app (libslirp 4.9.8) connects to the outside. It uses the Wi-Fi or mobile connection of the device as is, and needs no device settings or other apps.
- The guest gets its IP address and other settings automatically by DHCP (10.0.2.15, gateway 10.0.2.2, DNS 10.0.2.3).
- Devices on your home LAN (routers, PCs, NAS, printers and so on) and this device itself (127.0.0.1 of Android) can't be reached. This is to keep the guest from being used as a stepping stone to devices in your home.
- Nothing outside can connect into the PC-98 (there is no port forwarding). A server running in the guest is not visible from outside.
- IPv6 is not used. On a network where the device has only IPv6 DNS servers, names can't be resolved.
- When the device switches between Wi-Fi and mobile data, DNS uses the servers of the new network. Connections made before the switch (downloads in progress and so on) are dropped.
- PING reaches sites on the Internet (on some devices Android does not allow apps to use PING, so it does not get through; this is not a bug). PING to devices on your home LAN returns that the destination is unreachable.
- Loading a state or resetting drops the connections open at that time.

> **About security**: All of the guest operating systems (Windows 2000, 98, NT 4.0 and so on) no longer get updates, and their security is out of date. If you open a malicious site or file in the guest, the guest can be harmed. Avoid browsing today's websites with an old browser, and limit yourself to getting files from sites and FTP servers you know. Turn the LAN off when you are not using it. The damage stays inside the guest (the disk image), but it is a good idea to keep a backup of the disk image.

### Where the setting is

Turn on "LAN board (MELCO LGY-98)" under "LAN" in "Settings" from the menu. It is off by default and takes effect after a reset. If Windows 2000 is running, shut it down before you reset.

- The defaults are I/O port 10D0h and IRQ 6 (INT2). You can choose the IRQ from 3 (INT0), 5 (INT1), 6 (INT2) and 12 (INT5) under "LAN" in "Settings" (since v0.86-a49). Takes effect after a reset.
- **Match the IRQ to the value set in the guest driver.** If they do not match, the guest can't get an IP address. The default in Neko Project 21/W is 5, so disk images made with Neko Project 21/W often use 5. Do not use the same number as the Mate-X PCM. 12 is also used by the FM sound of the PC-9801-86, so another number is recommended.
- In NT 4.0, even if you installed the driver with IRQ 6, the network properties may show 3 when you open them later. If you try to change it to 6, you are told that another board is using this IRQ level, but as long as the app is set to 6, communication has been confirmed to work as is. When installing, specify the same number as in the app settings.
- The settings are saved in np2.cfg under the same names as in NP21/W (USELGY98, LGY98_IO, LGY98IRQ, LGY98MAC). LGY98_IO can be read both in hexadecimal (10d0) and in the decimal form of NP21/W (4304). The I/O port can't be changed in "Settings".
- The MAC address is created the first time you turn the LAN on (the first half is 00:40:26 for MELCO, the second half is random).

### Installing the driver

The driver is on the Windows 2000 CD.

1. Turn on the LAN in the settings, reset, and start Windows 2000.
2. Insert the image of the Windows 2000 CD with CD-ROM in the menu.
3. In Control Panel, open "ハードウェアの追加と削除" (Add/Remove Hardware) and press "次へ" (Next).
4. Choose "デバイスの追加/トラブルシューティング" (Add/Troubleshoot a device) and press "次へ". Choose "新しいデバイスの追加" (Add a new device) in the list and press "次へ".
5. Choose "いいえ、一覧からハードウェアを選択します" (No, I want to select the hardware from a list) and press "次へ". Choose "ネットワーク アダプタ" (Network adapters) and press "次へ".
6. On the screen with the list of manufacturers, press "ディスク使用" (Have Disk), specify `VALUEADD\3RDPARTY\DRIVERS.JPN\NEC98\MELCO\LGY98` on the CD, and press "OK" (the drive letter of the CD depends on your setup; for example, `F:\VALUEADD\...`).
7. When "MELCO LGY-98" appears in the list, press "次へ". If you are told that the device settings could not be detected, press "OK".
8. On the resource screen, the IRQ and I/O range are shown as "?". Select each one, press "設定の変更" (Change Setting), set the IRQ to **06** and the I/O range to **10D0 - 10DF**, and press "OK" (you can choose the value with the up and down arrow keys).
9. Press "次へ". When told that no digital signature was found, press "はい" (Yes). The driver is installed. After "完了" (Finish), press "はい" if asked to restart.
10. After the restart, DHCP sets the address and you are connected to the Internet (if `ipconfig` in the command prompt shows 10.0.2.15, you are connected).

### Opening Internet Explorer for the first time

- "インターネット接続ウィザード" (Internet Connection Wizard) appears. Choose to set up the connection manually or through a local area network (LAN), then to connect through a LAN, turn off automatic proxy detection ("自動検出"), answer "いいえ" (No) for the mail account, and press "完了" (Finish).
- If the "オフライン作業" (Work Offline) screen appears, press "再試行" (Try Again).
- Internet Explorer 5 in Windows 2000 is old, and most of today's sites use only https, so they can't be opened or show script errors. Use it for sites that open with http, and for FTP.
- FTP sites open if you turn off "FTP サイト用のフォルダ ビューを使用する" (Enable folder view for FTP sites) under "詳細設定" (Advanced) in "インターネット オプション" (Internet Options). If it is on, the browser connects in a form (active mode) that the NAT inside the app does not pass, and fails.

### Moving between versions

- Resume data and states saved with the LAN on can't be read with it off or by v0.86-a34 or earlier (the PC starts from the beginning). Those saved with it off can be read with it on (the LAN board starts in its state after a reset).
- Resume data and states saved with the LAN off have the same format as before.

### Messages in Windows NT 4.0

- In an NT with the host drive driver installed, if "Also use it from Windows NT/2000" in "Settings" is off, a message appears after logon that at least one service or driver failed during system startup (see [Using it from Windows NT/2000](#using-it-from-windows-nt2000)).
- In a workgroup NT with networking installed, the same message with Net Logon event 3095 also occurs in Neko Project 21/W. It stops if you set Net Logon to "手動" (Manual) under "サービス" (Services) in Control Panel.
- With an NT 4.0 image whose display was configured in Neko Project 21/W, "無効なディスプレイ設定" (Invalid Display Settings) may appear after logon. This is because the saved refresh rate is not one that this app offers; the display still runs at the saved resolution and colors (confirmed at 800×600 with 65536 colors). In "画面のプロパティ" (Display Properties), which opens next, choose the mode you want from "モードの一覧" (List All Modes) and press "適用" (Apply). It does not appear from the next startup.

## Host drive

DOS can read and write the `HOSTDRV` folder in the app's work folder as a drive. You can exchange files between Android and the PC-98 without making a disk image.

1. Turn on "Use the host drive" in "MENU" → "Settings" (and "Allow writing" if you want to write from DOS). A `HOSTDRV` folder is created in the work folder.
2. Get the Neko Project II utility disk `np2tool.d88` and insert it into an FDD (it is not included in this app; get it from the [Neko Project 21/W download page](https://simk98.github.io/np21w/download.html) or elsewhere).
3. Load `HOSTDRV.COM` in DOS. For example, if the FDD is drive E: and you want to assign G:, enter the following. `LASTDRIVE=Z` is needed in CONFIG.SYS.

```
E:HOSTDRV G
```

You can add and take out files in the `HOSTDRV` folder with the Files app of the device, under "Neko Project II for Android" → `HOSTDRV`.

- Reset the guest after turning the setting on or off (when it is off, a HOSTDRV.COM that is already loaded no longer works).
- DOS can read, create, append to and overwrite files. It can't delete or rename files, or create or delete folders.
- Software that opens an existing file to write to it, and appending with `ECHO text>> file`, work since v0.86-a69. Up to v0.86-a68, the file could be opened but writing failed. Also, with some software that recreates an existing file (and moves to the end of the file while writing), an empty part as long as the old contents was left at the beginning.
- When "Allow writing" is off, opening a file for writing returns an access error (since v0.86-a69; up to v0.86-a68, the error came when writing). Reading works as before.
- Software that saves by creating a temporary file and renaming it (such as some editors) can't save on the host drive. Work on an HDD image, and COPY the finished file to the host drive.
- DOS sees names in 8.3 format. Long names are truncated (`LongFileName.text` → `LONGFILE.TEX`). If several files have the same name after truncation, only one of them is visible, and overwriting from DOS affects that one. Before writing to important files from DOS, make their names fit 8.3.
- Do not touch files from DOS while they are being copied on the Android side (the temporary file names may be visible from DOS).

### Using it from Windows NT/2000

NT-family systems such as Windows 2000 can also use the `HOSTDRV` folder as a drive (since v0.86-a18). Install the host shared drive driver of Neko Project 21/W (hstdrvnt, by SimK) in the guest. The driver is included in this app.

1. Turn on "Use the host drive" and "Also use it from Windows NT/2000" in "MENU" → "Settings", then reset the guest.
2. Start Windows, then choose "MENU" → "CD-ROM" → "Host drive driver for Windows NT/2000". The driver CD is inserted into the CD-ROM drive (replacing any CD in it; you can select the original CD again from the same menu).
3. At the command prompt, install the driver as follows (when the CD-ROM is F:).

```
rundll32 setupapi,InstallHinfSection DefaultInstall 132 f:\hostdrv.inf
```

4. After you restart Windows, the `HOSTDRV` folder appears at one of the last free drive letters (usually Z:).

- For reading, nothing more is needed. To write, also turn on "Allow writing"; to delete or rename files and folders, also turn on "Allow deleting and renaming" (you can change these two at any time, and they apply from the next operation). DOS can't delete files even when deleting is allowed.
- When "Allow deleting and renaming" is off, apps that create temporary files as "delete on close" may fail when saving or working on Z:. In that case, turn on "Allow deleting and renaming", or work on a local drive in Windows.
- Up to v0.86-a69, using `*` or `?` as in `dir *.txt`, `copy a.*` or `del a?.txt` reported that the file was not found, except in forms such as `*`, `*.*` and `a*`. Since v0.86-a70, files are found in the same way as on a Windows disk.
- Names can be up to about 180 characters long, including the folders inside Z:. Longer names can't be used (because the total, including the location of the folder on the Android side, must be under 260 characters).
- The read-only attribute is not kept because of how Android storage works. Files you set to read-only can still be overwritten and deleted. The hidden and system attributes are kept.
- In Explorer, Z: appears as a network drive with a red ×, but this does not affect reading or writing.
- Long names and Japanese names appear as they are. You can also open files by the short names shown by `dir /x` (such as `LONGFI~1.TXT`). For files added on the Android side while Windows is running, the short names may be out of date for a while (long names are correct).
- The capacity and free space of the drive are the actual values of the device storage.
- Turning off "Also use it from Windows NT/2000" with the driver still installed does no harm (the drive just does not appear). In that case, one error that the "Neko Project II Host Drive" service could not start (event ID 7000) is recorded in the Windows system log at each startup.
- Resume data and states saved with "Also use it from Windows NT/2000" on can't be read by v0.86-a17 or earlier. Those saved with it off can be read as before.
- As the NP21/W notes also say, a mistake in the guest or a bug in the emulator can change or erase files on the Android side. Do not leave important files in the `HOSTDRV` folder, and allow writing and deleting only when you need them.
- Files added on the Android side appear in Windows Explorer after you refresh the view (F5).
- With writing allowed, viewing a folder with images as "縮小版" (Thumbnails) in Explorer creates `Thumbs.db` (a thumbnail cache) in that folder. It is hidden in Windows but visible on the Android side. You can delete it if you do not need it.

## Sound

- **Sound board**: Choose it under "Sound" in "Settings", or under "Sound" in the built-in menu. Takes effect after a reset.
- **"Sound" in "Settings"** (since v0.86-a31): Besides the sound board, you can change the I/O, INT and ROM of the PC-9801-86 and PC-9801-26K, the volumes (FM, SSG, ADPCM, PCM, rhythm, BEEP) and the sound delay. Values are saved in np2.cfg, as with the built-in menu. Volumes apply immediately; the rest take effect after a reset.
  - The sound delay can be the default 100 ms or a shorter 50 ms. A shorter value reduces the delay before sound is heard, but the sound may break up on some devices. If it does, go back to the default.
- **Loading after changing the sampling rate**: The pitch stays the same even if you continue from a state or resume data saved with a different sampling rate (since v0.86-a67). Up to v0.86-a66, the pitch of the Mate-X PCM, the PC-9801-118 PCM and BEEP was off. States saved by earlier versions also play correctly.
- **Pitch of the PC-9801-86 PCM**: Up to v0.86-a80, when sound at 44.1 kHz, for example, was played continuously, the pitch rose by up to 0.19% after a few seconds (fixed in v0.86-a81; confirmed in NT 4.0). A small error with the sampling rate set to 48000 Hz was also fixed. The state format is unchanged, so resume data and states from v0.86-a80 or earlier can be read as they are.
- **Volume of the PC-9801-118 PCM** (since v0.86-a32): When a game driver lowers the PCM volume (the DAC attenuation of the CS4231), the emulator now follows it as a real machine does. It may sound quieter than up to v0.86-a31 (about half as loud when the driver lowers it by 6 dB). If it is too quiet, raise the PCM volume under "Sound" in "Settings".
- **OPL sound** (since v0.86-a93): On the OPL sound source of the Sound Orchestra and Sound Orchestra V boards, the 1.5 dB and 3 dB per octave settings that lower the volume of higher notes were swapped, and a note with an attack rate of 0 (silent on a real machine) could be heard. Both are fixed. In music that uses these settings, the volume balance changes slightly from earlier versions.
- **Compressed WAVE formats** (since v0.86-a76): Software that uses the Mate-X PCM or the PC-9801-118 PCM (CS4231) directly can also play u-Law, A-Law and 4-bit ADPCM. Up to v0.86-a75, there was no sound and playback never ended.
- **Recording**: No recording input (such as a microphone) is connected, so recording with the PCM of the PC-9801-86, Mate-X PCM or PC-9801-118 gives silence. With the Mate-X PCM and PC-9801-118 PCM (CS4231), up to v0.86-a76, some formats such as u-Law and A-Law contained values that were not silence (fixed in v0.86-a77). Up to v0.86-a77, recorded data did not reach the software, and recording in "サウンド レコーダー" (Sound Recorder) of Windows 2000 and similar software stayed at 0 seconds (fixed in v0.86-a78; confirmed in Windows 2000 and NT 4.0). Recording with the PC-9801-86 PCM was not implemented up to v0.86-a78, so no data arrived (supported since v0.86-a79; confirmed in NT 4.0).
- **RS-232C**: Nothing is connected to the other end, so characters you send go nowhere, and nothing is received. Up to v0.86-a79, if some time had passed after the communication speed was set, the transmit interrupt did not come even when enabled, and software that sends by interrupt did not start sending (fixed in v0.86-a80). `echo text> com1` in Windows 2000 does not finish because nothing is connected (Ctrl+C does not stop it either). If you run `mode com1 to=on` first, it waits a while, reports that it can't write to the specified device, and returns. The 8251 does not send until it receives CTS (the signal that it may send) from the other end, so a real machine with nothing connected is expected to behave the same (not checked on a real machine). A Windows 98 DOS window reports that the device is not ready.
- **Rhythm sounds (`2608_*.wav`)**: The sounds of the rhythm source of the PC-9801-86, 118 and others (six sounds, such as bass drum and snare) are not included in the app. Put these six files in the work folder to hear them. If one is missing, only that rhythm sound is silent (FM, SSG, PCM and so on still play).
  - `2608_bd.wav`, `2608_sd.wav`, `2608_top.wav`, `2608_hh.wav`, `2608_tom.wav`, `2608_rim.wav`
  - The work folder does not distinguish upper and lower case, so names such as `2608_BD.WAV` also work (confirmed on the XZ3).
- **Missing sounds** (since v0.86-a72): Fixed a case where rhythm or FM sounds were very occasionally dropped when processing could not keep up.
- **Sound board ROM**: Sound works with the built-in substitute ROM, without a ROM from a real machine (such as `SOUND.ROM`).

### Sound in Windows 2000 (Mate-X PCM)

WAV sounds (the logon sound, Sound Recorder and so on) play in Windows 2000 (since v0.86-a32). The only sound driver in the PC-98 version of Windows 2000 is for the Mate-X PCM (Windows Sound System), so choose one of these sound boards. The CS4231 implementation is taken from Neko Project 21/W.

| Sound board | Contents |
|---|---|
| PC-9801-86 + Mate-X PCM (recommended) | PC-9801-86 (with Chibi-oto; the same as "PC-9801-86 + ADPCM") and Mate-X PCM. DOS games play with the 86 and Windows 2000 with the Mate-X PCM, so you can use both without switching the sound board |
| Mate-X PCM | Mate-X PCM only. There is no FM sound |

- There is no driver for FM sound (OPNA) in Windows 2000. MIDI plays with the Windows software synthesizer.
- **If the sound breaks up or crackles**: First, lower the CPU multiplier to one that the device can keep up with (see "Multiplier at which the clock and sound keep up" in the table under "[CPU multiplier guidelines](#cpu-multiplier-guidelines)").
  - **Right after Windows 2000 starts**: For a few minutes after the desktop appears, Windows keeps working in the background and there is no CPU time to spare. On the XZ3, this lasted about 3 to 6 minutes. During this time, the sound may drop out for several seconds even with a lower multiplier. Wait a while before playing. The same applies when you continue from resume data or a state saved during this time.
  - **At a multiplier the device can't keep up with**: Since v0.86-a51, only while emulation is behind real time, the app reads more Mate-X PCM sound ahead. At 32x on the XZ3, the many short dropouts right after startup were greatly reduced. They are not gone completely, and some short dropouts may remain. Right after startup, up to about 2 seconds of sound may be missing a few seconds into playback.
  - **"デジタル CD 再生" (digital CD playback)**: It uses more CPU than playing WAV. On the XZ3, even long after startup, there were short dropouts at 16x but none at 24x.
  - If the sound delay under "Sound" in "Settings" is 50 ms, also try the default 100 ms.
  - On the Pixel 9a, there are no dropouts at 64x.

**Installing the driver** (the Mate-X PCM is not detected automatically, so install it by hand)

1. Choose the sound board, reset, and start Windows 2000.
2. In Control Panel, open "ハードウェアの追加と削除" (Add/Remove Hardware) and press "次へ" (Next).
3. Choose "デバイスの追加/トラブルシューティング" (Add/Troubleshoot a device) and press "次へ". Choose "新しいデバイスの追加" (Add a new device) in the list and press "次へ".
4. Choose "いいえ、一覧からハードウェアを選択します" (No, I want to select the hardware from a list) and press "次へ". Choose "サウンド、ビデオ、およびゲーム コントローラ" (Sound, video and game controllers) and press "次へ".
5. Choose "NEC" as the manufacturer and "Mate-X PCM (WDM)" as the model, and press "次へ".
6. If you are told that the device settings could not be detected, press "OK". On the resource screen, the IRQ is shown as "?". Select it, press "設定の変更" (Change Setting), set the value to **3** and press "OK". Close the screen with "OK", and press "はい" (Yes) when told that some resource settings were adjusted manually.
7. "次へ" installs the driver. After "完了" (Finish), press "はい" if asked to restart.

- IRQ 3 is recommended. 5 can be used since v0.86-a52 (up to v0.86-a51, the emulator raised IRQ 6 when IRQ 5 was chosen, so the sound did not play correctly). 10 and 12 also work, but 12 is the same number as the FM sound of the PC-9801-86 (INT5), which is confusing even if it causes no problem inside Windows 2000. You can change it after installation under "リソース" (Resources) in the properties of "Mate-X PCM (WDM)" in Device Manager.
- The emulator follows the IRQ and DMA chosen by the Windows driver. You do not need to choose them in "Settings".
- With the PC-9801-118 as the sound board, installing the Mate-X PCM driver in the same way also works (confirmed with IRQ 12 and DMA 1). However, "PC-9801-86 + Mate-X PCM" with IRQ 3 is recommended.
- A Mate-X PCM that was installed with v0.86-a31 or earlier and reported "このデバイスを開始できません（コード 10）" (This device cannot start (Code 10)) works as is if you start with one of the sound boards above.

### Sound in Windows NT 4.0 (PC-9801-86 and Mate-X PCM)

In Windows NT 4.0, with "PC-9801-86 + Mate-X PCM" as the sound board, the drivers for both the PC-9801-86 and the Mate-X PCM work (since v0.86-a52; confirmed with SP1, SP3 and SP6a). Up to v0.86-a51, only the PC-9801-86 driver worked with this board.

| Driver | Device | IRQ and DMA |
|---|---|---|
| Snd4231 | Mate-X PCM | IRQ 3, DMA 1 |
| Snd98 | PC-9801-86 | IRQ 12 |

- This was checked with an NT 4.0 that has both drivers installed. You can see whether they are running in the IRQ list under "リソース" (Resources) in "Windows NT 診断プログラム" (Windows NT Diagnostics).
- **Normally, the Mate-X PCM plays the sound.** Up to v0.86-a51, the PC-9801-86 played it with the same board, so WAV sounds are now quieter (about 0.57 times as loud, measured on the XZ3). If it is too quiet, adjust the Volume Control of NT 4.0, or "PCM volume" under "Sound" in "Settings". "PCM volume" also affects the PCM of the PC-9801-86, so raising it makes the PCM in DOS games louder too.
- If you play two sounds at the same time, the second plays on the PC-9801-86.
- Under "優先するデバイス" (Preferred device) in "マルチメディア" (Multimedia), two devices with the same name are listed. NT 4.0 remembers devices by name, so the Mate-X PCM is used even if you choose the second one. To always play on the PC-9801-86, set the sound board to "PC-9801-86".
- If you continue from resume data or a state saved by v0.86-a51 or earlier, the Mate-X PCM can't be used until you restart NT 4.0.

## Save states and resume

- **Saving and loading states**: Save the current state to one of four slots and return to it later. You are asked to confirm when saving to a slot that is already used.
- **Quick save**: Hold "SAVE" on the soft keyboard ("S" in landscape) briefly to save to the quick save location (separate from slots 1–4) without confirmation. The previous quick save is overwritten. Return to it by holding "LOAD" ("L" in landscape) or with "Load state" in the menu. Save important states to the slots in the menu.
- The files are `np2sdl2.s00` (quick save) and `np2sdl2.s01` to `np2sdl2.s04` (slots 1–4) in the work folder.
- **Resume**: When the app goes to the background, the state is saved automatically, and the next launch continues from there. However, while the guest is stopped, such as after Windows 2000 was shut down, nothing is saved and the resume file (`np2sdl2.sav`) is deleted; the next launch starts from power-on (since v0.86-a27). The slots and the quick save are kept. You can switch to another app even during a disk write and continue from there (since v0.86-a54). Up to v0.86-a53, a write right after saving could make the next launch report that the session could not be resumed or that a disk had been modified.
- **If the app stops while it is in the foreground**: This is when it is force-stopped, crashes, is updated and so on. The resume file is from the last time the app went to the background, and it does not match what was written to the hard disk after that. Continuing from it would corrupt the disk, so the next launch shows "Can't resume the previous session" and starts without resuming (since v0.86-a30; before that, you could choose "Resume anyway"). As with turning off a real PC, some operating systems may check the disk (such as CHKDSK in Windows) at the next start. The app decides by whether the guest wrote to the hard disk after the resume data was saved. In cases such as when only the date changed because you copied the image on a PC, you can still resume after confirming.
- **Moving between versions**: Resume data and states saved by v0.86-a32 or later with the PC-9801-118, Mate-X PCM or PC-9801-86 + Mate-X PCM as the sound board can't be read by v0.86-a31 or earlier. Those saved with the PC-9801-118 by v0.86-a31 or earlier can be read by v0.86-a32. With other sound boards, both directions work as before.

Since v0.86-a74, when a damaged state, for example, can be read only partway, the PC is reset and you are told. Up to v0.86-a73, the app could say that it was loaded and run with the HDDs disconnected.

Since v0.86-a74, you can change the font size or display size of the device while the app is in the background and still continue. When Android recreates the app screen, for example after a wallpaper change, the app continues from the resume data.

Since v0.86-a75, even if Android recreates the app screen while you are selecting a disk image, the selected image is inserted into the drive after the app continues from the resume data. In v0.86-a74, the selected image was ignored without notice.

A state also contains the paths of the disks at the time of saving. Loading it switches the disks to those, and the HDD settings change to match.

If a disk has been modified since the state was saved, you are asked to confirm.

> Loading it anyway may corrupt the guest file system. Normally, choose "Cancel" (or "Start without resuming" for resume).

A confirmation that shows what will change also appears when a disk can't be found, or when the HDDs differ from those currently connected.

## File management and settings

- **Manage files**: Opens the work folder of the app (which holds np2.cfg, states and imported images) in the Files screen of the device. It also appears as "Neko Project II for Android" in the file pickers of other apps.
  - Edits to np2.cfg take effect the next time you start the app. It is safest to exit the app before editing.
- **Settings**: Mouse speed, full keyboard height (landscape), soft key opacity, key legends, keys in the right margin (landscape), vibration on key press, tap clicks, extended memory and CPU multiplier, [sound](#sound), screen (window accelerator), [LAN](#lan-connecting-to-the-internet), [host drive](#host-drive), and I/O port decoding.
  - Extended memory (0–239 MB; up to 63 MB until v0.86-a84) and the CPU multiplier are saved in np2.cfg, like the settings in the built-in menu, and take effect after a reset. If you change them and close the settings, you are asked whether to reset now (with "Later", the PC keeps running as it is until the next reset). When you load a state, it runs with the extended memory and multiplier at the time of saving. More extended memory makes the state and auto-save files larger (about 257 MB with 239 MB). Since v0.86-a86, the memory count at startup is shown up to the end of the selected extended memory (in v0.86-a85 it appeared to stop at about 129000KB, but the memory available to the OS was correct).
  - "Make the CPU a 586 (Pentium)" is a switch for operating systems that need a 586 or later (such as FreeBSD) (since v0.86-a59). It is off (486) by default and takes effect after a reset. For Windows and MS-DOS, leaving it off is recommended. States saved with it on can't be read by v0.86-a58 or earlier.
  - "CD-ROM position" is a switch that moves the CD-ROM to the HDD2 position (since v0.86-a85; off by default). See [CD-ROM](#cd-rom).
  - "Window accelerator" under "Screen" offers off (default), CL-GD5430 (built into the PC-9821Xe10) and CL-GD5446 (PCI). "Use the PCI bus" turns on the PCI bus with choices other than the CL-GD5446 too (off by default; always on with the CL-GD5446). These are saved in np2.cfg under the same names as in NP21/W (USEGD5430 and GD5430TYPE) and NP2kai (USE98PCI) and take effect after a reset. With the driver installed, Windows 2000 can use the window accelerator screen. See [Larger screens (window accelerator)](#larger-screens-window-accelerator).
  - "LAN board (MELCO LGY-98)" under "LAN" is off by default. You can also choose the IRQ (6 by default). They are saved in np2.cfg under the same names as in NP21/W (USELGY98, LGY98IRQ) and take effect after a reset. See [LAN (connecting to the Internet)](#lan-connecting-to-the-internet).
  - "Decode I/O ports with all 16 bits (PC-9821)" is on by default (the same as NP21/W). When off, the built-in devices ignore the upper byte of the I/O port, as on older PC-98 models. If some old software does not run, try turning it off. Reset the guest after changing it.

## Known limitations

| Item | Status |
|---|---|
| Opening images on an SD card directly | Confirmed (XZ3). If you open the app while the SD card can't be read, you are told that images can't be opened now. Choose "Exit", make the SD card readable and open the app again, and everything is as before (since v0.86-a16; the history is kept. Since v0.86-a17, items picked through "Downloads" or "Recent" in the file picker are also kept when you start with the card removed) |
| Floppies in Windows 2000 | Can be read and written (since v0.86-a19; confirmed with raw images of 1.44 MB, 1.25 MB and 720 KB). Up to v0.86-a18 they could not be read, and trying to could corrupt memory |
| Split screen (multi-window) | Not supported. It runs, but with a top/bottom split the soft keys cover the screen and the lower rows are cut off. With a left/right split the screen and keys become small and the lower rows of the keyboard are cut off |
| Special reads of NFD r1 (READ DIAGNOSTIC and so on) | Not tested |
| .hdn (RaSCSI) images with contents | Not tested (same handling as .hds) |
| N88-BASIC BKDSK (.HDB, .DDB) and DCP | Reading, writing and booting confirmed with images made for testing (v0.86-a73; not tested with real N88-BASIC disks) |
| Audio tracks on CDs with subchannels (.mds + .mdf with 2448 bytes/sector) | Not tested (data tracks are confirmed) |
| .nrg (Nero) | Not supported |
| Windows 98 SE | Installs from setup to the desktop (since v0.86-a37; opening folders with a double-click and "Windows の終了" (Shut Down Windows) are also confirmed). Since v0.86-a39 it uses IDE disks with the protected-mode driver, and the divide-by-zero error in the "ようこそ" (Welcome) screen after logon did not occur at the first logon after a cold start on the XZ3 in 5 runs at 16x, 3 at 24x and 5 at 32x (nor at the second and third logons). Disk access after logon is, since v0.86-a40, about as fast as in v0.86-a38, which used compatibility mode. When an image set up with v0.86-a38 or earlier is first started with v0.86-a39 or later, Windows 98 registers the IDE disks and the CD-ROM drive as new devices, so it takes time after logon until Welcome appears (about 3 minutes at 16x on the XZ3; not from the second startup on). On an image set up from scratch with v0.86-a44, both are registered during setup and there is no such wait. Windows 98 also backs up the registry at the first logon of each day (Registry Checker), so that logon takes a little longer (normal Windows behavior). |
| Extended memory | Up to 239 MB (chosen in "Settings"; up to 63 MB until v0.86-a84; up to 7 MB in the built-in menu) |
| CPU multiplier | Up to 256x (chosen in "Settings"; up to 128x until v0.86-a84; the slider in the built-in menu goes up to 16x. Pressing OK in the built-in menu without moving the slider does not change the multiplier) |
| Sound in Windows 2000 | Works (since v0.86-a32. Set the sound board to "PC-9801-86 + Mate-X PCM" or "Mate-X PCM" and install the Mate-X PCM driver by hand; see [Sound in Windows 2000](#sound-in-windows-2000-mate-x-pcm)). Up to v0.86-a31, the driver could be installed but reported "このデバイスを開始できません（コード 10）" (This device cannot start (Code 10)) |
| LAN | Connects only to the Internet (since v0.86-a35. LGY-98, I/O 10D0h, IRQ chosen from 3, 5, 6 and 12; 6 by default). Devices on your home LAN, the device itself, IPv6 and connections from outside (port forwarding) are not supported |
| zedBSD (PC-98) | The distributed HDD image (decompressed from .img.gz) boots (since v0.86-a58; nightly-690 of December 2026 confirmed on the XZ3). Reading and writing files in the shell was confirmed with both the PC-9801NS and PC-9821 versions. On the PC-9821 version, you can log in with user name root and password root |
| FreeBSD 15.1 (PC-98 port) | The distributed raw HDD image (decompressed from .raw.xz) boots (since v0.86-a59; freebsd-15.1-pc98-live-ide confirmed on the XZ3). In "Settings", turn on "Make the CPU a 586 (Pentium)", set the extended memory to 63 MB, and reset. It takes about 3.5 minutes at 32x, or about 6.5 minutes at 16x, to reach the login screen. You can log in with user name root and password pc98root. Reading and writing files in the shell, restarting, and saving and loading states were confirmed. Since v0.86-a85, it also works with the window accelerator on, and the extended memory can be larger than 63 MB (up to v0.86-a84, with the accelerator on there was not enough usable memory and it hardly ran). The CD-ROM can be used if you turn on "CD-ROM position" in "Settings" (since v0.86-a85). It was installed from the distributed installation CD image (freebsd-15.1-pc98-install) to an empty 4 GB HDD, and booting from that HDD and logging in worked (about 26 minutes on the XZ3). With `cdcontrol`, playing a whole audio CD (`play`) and playing by time work. Playing by track number may play the wrong track, stop partway or return an error, because of how FreeBSD works. The network, X, and sound such as the Mate-X PCM are not tested |
| Debian 13 (PC-98 port of Linux) | The HDD image distributed at [linux-pc98](https://github.com/awemorris/linux-pc98) by Awe Morris boots (confirmed with v0.86-a59). It booted with "Make the CPU a 586 (Pentium)" in "Settings" both on and off (486). In both cases, X also started with `startx` when the window accelerator was on. With the window accelerator off, X fails to start. For "Window accelerator" under "Screen" in "Settings", choose "CL-GD5430 (built into the PC-9821Xe10)" (the distributed kernel has no driver for the PCI CL-GD5446, so with CL-GD5446 the screen stays in text mode and X does not start). With the 586, it was tested with 63 MB of extended memory and a CPU multiplier of 128x |
| New disk images (HDD) | Up to 4 GB for IDE (nhd), up to 512 MB for SCSI (hdd) |

## Building from source

- Android Studio (with its bundled JDK), the Android SDK, and NDK 28
- `./gradlew :app:assembleRelease` (signing needs `keystore.properties`; without it, you can make a debug build with `assembleDebug`)

The changes for Android, and the parts taken from NP2kai and Neko Project 21/W, are described in these files in the source (in Japanese).

- [app/src/main/cpp/np2/fdd/README-ANDROID.txt](app/src/main/cpp/np2/fdd/README-ANDROID.txt) (HDD, CD-ROM, states)
- [app/src/main/cpp/np2/diskimage/README-ANDROID.txt](app/src/main/cpp/np2/diskimage/README-ANDROID.txt) (FDD)
- [app/src/main/cpp/np2/generic/README-ANDROID.txt](app/src/main/cpp/np2/generic/README-ANDROID.txt) (host drive)
- [app/src/main/cpp/np2/i386c/README-ANDROID.txt](app/src/main/cpp/np2/i386c/README-ANDROID.txt) (IA-32 CPU core)
- [app/src/main/cpp/np2/bios/README-ANDROID.txt](app/src/main/cpp/np2/bios/README-ANDROID.txt) (compatible BIOS)
- [app/src/main/cpp/np2/sdl2/README-ANDROID.txt](app/src/main/cpp/np2/sdl2/README-ANDROID.txt) (screen display)
- [app/src/main/cpp/np2/font/README-ANDROID.txt](app/src/main/cpp/np2/font/README-ANDROID.txt) (kanji font)
- [app/src/main/cpp/np2/io/README-ANDROID.txt](app/src/main/cpp/np2/io/README-ANDROID.txt) (I/O port dispatch, FDC, DMA)
- [app/src/main/cpp/np2/wab/README-ANDROID.txt](app/src/main/cpp/np2/wab/README-ANDROID.txt) (window accelerator)
- [app/src/main/cpp/np2/io/pci/README-ANDROID.txt](app/src/main/cpp/np2/io/pci/README-ANDROID.txt) (PCI bus)
- [app/src/main/cpp/np2/network/README-ANDROID.txt](app/src/main/cpp/np2/network/README-ANDROID.txt) (LAN board)
- [app/src/main/cpp/libslirp/README-ANDROID.txt](app/src/main/cpp/libslirp/README-ANDROID.txt) (NAT for the LAN; the libslirp version and what was changed)

## Licenses and acknowledgments

The code written for the Android version is under the modified BSD license ([LICENSE](LICENSE)). Each part taken from elsewhere follows its own license.

| Part | License |
|---|---|
| Neko Project II / Xnp2 0.86 (the Neko Project II development team (ねこさん開発ちーむ), NONAKA Kimihiro and others) | Modified BSD License |
| IA-32 CPU core (i386c) | BSD License |
| FPU emulation (NP2kai; NONAKA Kimihiro and SimK) | BSD License |
| Berkeley SoftFloat 3e (The Regents of the University of California) | BSD License (3-clause) |
| NP2kai (AZO234 and others. Includes the IDE BIOS I/O emulation (parts of bios/bios.c, bios1b.c and sxsibios.c), which NP2kai took from Neko Project 21/W ver0.86 rev46) | MIT License |
| From Neko Project 21/W: the host drive for Windows NT and its guest driver hstdrvnt, the FDC (io/fdc.c) and the upper 8 bits of the DMA address (part of io/dmac.c), one BIOS feature flag (bios/bios.c), the CS4231 (sound/cs4231*.c, cbus/cs4231io.c), the common part of the window accelerator (wab/wab.c, wab.h), the declarations for LAN sending and receiving (network/net.h), the high-resolution timer (parts of io/upd4990.c, bios/bios1c.c and bios/bios.c), the BIOS I/O emulation (parts of bios/bios.c, bios1b.c and sxsibios.c, by way of NP2kai), the PCI bus (io/pcidev.c, io/pci/ and part of bios/bios1a.c, by way of NP2kai), and the V86 I/O permission bitmap check (part of i386c/ia32/cpu_io.c) (SimK, NP2 developer team) | Modified BSD License (3-clause) |
| Cirrus CL-GD54xx emulation (wab/cirrus_vga*.c and *.h, vga_int.h. From QEMU, by Fabrice Bellard and Makoto Suzuki; taken from NP21/W) | MIT License |
| MELCO LGY-98 LAN board emulation (network/lgy98.c, lgy98.h, lgy98dev.h. From the QEMU NE2000, by Fabrice Bellard; adapted to the LGY-98 by SimK and taken from NP21/W) | MIT License |
| The part that connects the LAN to the outside (network/net_android.c, netandroid.h; written for the Android version) | Modified BSD License |
| libslirp 4.9.8 (libslirp/src/; Danny Gasparovski, Fabrice Bellard, Red Hat, Inc. and others) | BSD License (3-clause); some files are under the MIT License |
| The glib substitute for libslirp (libslirp/glib/; written for the Android version) | Modified BSD License |
| SDL2 | zlib License |
| zlib | zlib License |
| DotGothic16 (The DotGothic16 Project Authors, Fontworks; the kanji font. `app/src/main/assets/font16.bin` and `tools/font16/override/`) | SIL Open Font License 1.1 (see [tools/font16/README.md](tools/font16/README.md) for how it was made) |

Thanks to everyone who created Neko Project II, Xnp2, NP2kai and Neko Project 21/W and published their source code. The kanji font is thanks to the people at Fontworks, who made DotGothic16 and released it for free use.
