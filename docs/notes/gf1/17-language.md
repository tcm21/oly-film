# Menu languages on a Japanese GF1

Dec 25, 2026. Read in the 1.22 firmware and run in the simulator. No image built, nothing tried on a camera.

**Result:** every GF1 has the texts of all 24 language entries. A Japanese one (setting word 0x74001FAE = 0x100) is held to Japanese by three checks in the code. Five bytes open them, in the normal update file.

## The three checks

| What | Where | Effect with region 0x100 |
|---|---|---|
| Language at start | `FUN_40016ed6`, table at file 0x363DA4 | Any language but Japanese (0) is set back to 0 |
| LANGUAGE item | `FUN_400396aa` | Hidden, in both menus that have it (item 0x40) |
| Language list | `FUN_4003852d`, table at file 0x368098 | Only Japanese is offered |

- The language is the byte 0x74001DF5. The first and the third check run only when the initial settings are done (0x74001FAC = 1); the second always.
- Each table has an entry of two words for a region: its number, and the address of the code for it. So the region 0x100 can be sent to the code of another region.
- `FUN_40033223` takes the choice in the menu only if the list has it, so it follows the third check. The page with the list has its own handler (0x40045571), which stores the highlighted row. Nothing else writes the byte directly except the default settings (`FUN_4001bc49`).

## The edits

**A, preferred: the 15 languages of region 0x102.** English, German, French, Spanish, Italian, Polish, Czech, Hungarian, Dutch, Turkish, Portuguese, Finnish, Danish, Swedish, Japanese.

| File offset | Stock | New |
|---|---|---|
| 0x363DA8 | `aa 70 01 40` | `30 6f 01 40` |
| 0x36809C | `25 86 03 40` | `7a 85 03 40` |
| 0x0396B4 | `c9` | `ca` |

**B: all 24 entries.** 0x016EDE and 0x038535 from `c8 05` to `cb cb`, and 0x0396B4 as above. The camera erased the font block 0x740000 (10-recovery.md), and languages 6 and 7 (very likely the two Chinese ones) need it: 544 and 193 of
their characters are gone. The other languages lack the same 3 characters as Japanese does.

**In the simulator** (`research/gf1/ghidra-mn103/out/lang/sim.py`, the camera's own three functions):

| Image | Region 0x100: languages kept at start | LANGUAGE item | List |
|---|---|---|---|
| Stock | 0 | hidden | 0 |
| A | the 15 | shown | the 15 |
| B | 0 to 23 | shown | 0 to 23 |

Choosing English (1) or Swedish (22) in the menu then sets it with A, and does nothing in stock (`sim2.py`). Images 0x3D and 0x3E have Panasonic's bytes in all these places, so A goes with the looks.

Regions 1 and 0x102 are the same with A as in stock. The region stays Japan, so NTSC, 30 fps, the film mode tables and Standard's colours do not change.

**Not known:**

- How screens look on a camera. The code at 0x400A5000 to 0x400A8AFF draws some texts at other places when the region is 0x100, so a few may sit badly in another language.
- The other places that read the region word were not all read (0x400BF87F, 0x400C0D22, 0x400C164B, 0x400CF668, 0x400D057A, 0x400D0A35, 0x4016F555, and the callers of `FUN_4002a69a` and `FUN_4002a758`).
- `gf1fw` refuses these edits today, as it lets in only its own.

A reset of the settings very likely goes back to Japanese (`FUN_4001bc49` writes 0), and Panasonic's own file does so at the first start. The menu can then set it again only with the edit in.

## Other ways, and why not

- **Service mode, INITIAL SETTINGS (manual p. 14): does not work, and loses the settings.** For a camera of region 0x100 or 1, `FUN_40038639` offers only the region it has. This is the manual's "just one time".
- **Changing the region word** (a `GF1.AHX` from the backup with another word at 0x7F02FA and 0x7F22FA, or the USB write commands): not checked whether the camera would take it, and it changes more. 0x102 means 25 fps movies and Standard's second colour tables in P, A, S and M; 1 has
  only four languages. It also needs the recovery writer or a command that writes to the camera.
- **PTool, "All Interface Languages"** (2010, for GH1 and GF1): the same idea, a patched update file. Owners report a GF1 changed to English with it, and others that the camera did not take the file, which was the version number
  ([DVXuser](https://www.dvxuser.com/threads/gf1-stuck-in-japanese-after-first-firmwar-ptool-update.215226/), [mu-43](https://www.mu-43.com/threads/change-language-on-a-japanese-gf1.2834/)). Which bytes it changes was not looked up. A PTool file of the stock firmware would
  also remove the looks.
- **GM1, GM5, GF7 (service mode and "ROM backup")** and the [XS1 patch](https://github.com/bradleyjnorman-glitch/lumix-xs1-english-menu): other models; keys and addresses do not apply.

## If it is wanted

1. Edit A in `gf1fw`, exact bytes only as for the other code edits, an option in `looks/gf1.toml`, and the three functions as a test.
2. In the simulator: draw the FILM MODE screen in English.
3. With the author's go-ahead, in the next image. Then on the camera: LANGUAGE in the setup menu, English, power off and on, a look at every menu page, back to Japanese.
