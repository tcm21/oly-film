# XZ-1: done work

> **Record**, true on its day and not kept up to date. Now: [the status table](../README.md#status).

Moved out of [05-next-steps.md](05-next-steps.md), which holds only open work. Section numbers are the same as there.

## Where it stood (Dec 24)

**Where it stands:** the film looks with grain are flashed, now with Film Look and Grain rows on the Picture Mode pages of the menu, kept over power-off, Grain grey while Film Look is Off (test 14, image `18b8fcdc...`, plugin `xzlook` `70fb1658...`).
The picture mode picks the look: at first Vivid Teal Orange, Natural stock, Flat Portra 400, Portrait Reggie Portra, Monotone stock; the menu or `FILMFX.CFG` changes them. They are in the JPEG, live view, movies and RAW Data
Edit. The loader still runs a `FILMDEV.BIN` from the card first. The first stage (one look, chosen in a card file) is done.

## 1. Memory check (camera test 3, passed Dec 23)

Is the plugin's memory, 0x6F4C0000 to 0x6F4FE000, and the loader's stack above it (to 0x6F502000) left alone while the camera is used?
Everything below depends on it.
- [x] The plugin is `plugin/memcheck`, with simulator tests (Dec 23).
- [x] Run: 369 checks in 390 s, nothing changed; the loader takes `FILMDEV.BIN` ([03](03-memory-and-colour-test.md), part A).

## 3. The image functions (done on the PC, Dec 22)

Found and compared with the E-P2's: [README](README.md), "The image functions". The hook points for the matrix, tone curve and sharpening are in
`cameras/xz1/arch/firmware.toml`, in RAM, with bytes that can be moved.
- [x] RAW Data Edit (MENU, Playback Menu, Edit, Sel. Image) uses the still builder, modes 1, 0 and 4 (test 4). It was not used in the memory check.

## 4. The camera's own colour (PC and photos)

The XZ-1 has another sensor (10 MP CCD), so its stock matrices and curves are not the E-P2's.
- [x] The read-only probe is `plugin/colourprobe`, with simulator tests and `decode.py` for its log (Dec 23).
- [x] Run (Dec 23): hooks in place, all 15 photos and one RAW Data Edit in the log ([03](03-memory-and-colour-test.md), part B).
- [x] The test's photos are as they should be, and the RAW Data Edit has the same pixels as the camera's JPEG.
- [x] The purple shadows at ISO 1600 are the camera's own (test 5, a photo without the plugin).
- [x] Stock matrix against the E-P2's: much stronger (265 on the diagonal, not 166), and it follows the white balance. All looks stay below `filmlook`'s limit
      (largest entry 371 of 512). Three looks match the model on this sensor (test 5).

## 5. First film look on the camera

- [x] `cameras/xz1/arch/hooks.c`: the E-P2's code (Dec 23). Works on the camera (test 4).
- [x] The plugin is `plugin/xzlook`, a small one of its own with simulator tests (Dec 23). `filmlook` is left alone: it is the E-P2's flashed plugin and needs parts
      the XZ-1 lacks. The picture mode picks the look; `FILMFX.CFG` says which.
- [x] Run it: camera test 5, passed (Dec 23), [04](04-first-look-test.md).
- [x] Skin by a window, movies, burst, flash, sleep (test 6, part A).
- [x] Highlight and Shadow for the four looks that have them (Reggie Portra, Reggie Superia, CineStill, Vision3 250D), and Portrait is Reggie Portra by default: built Dec 23.
- [x] From the card: camera test 7 part A, passed (Dec 23), [06](06-highlight-shadow-test.md).
- [x] Flashed: camera test 7 part B, passed (Dec 23). Its hashes are in `cameras/xz1/camera.toml`.
- [x] Toning, for Ektachrome, Kodachrome and Velvia, with a hook on the curve upload: built Dec 23.
- [x] From the card, then flashed: camera test 8, passed (Dec 24), [07](07-toning-test.md): the channel tables are at the E-P2's address, the three looks match the model, the movie lost no frame. Its hashes are in `cameras/xz1/camera.toml`.
- [x] The image is built, checked and laid out with its fallback (Dec 23).
- [x] Flashed: camera test 6 passed (Dec 23).

## 6. Later, once a look works

In the order suggested; each is its own piece of work.
1. **Choosing a look on the camera.** The E-P2's rows sit in its Shooting Menu and use its Fn button. The XZ-1's menu
   is another design, mapped on the PC on Dec 24 ([11](11-menu-map.md), static): one table of rows in RAM, each with its own get and set function, so a plugin can add a row by itself.
   - [x] The menu table, the names, the pop-up, and the likely button queue.
   - [x] Film Look and Grain rows on the pages of Vivid, Natural, Muted and Portrait (the author, Dec 24): built, with a simulator test in the camera's own menu code (Dec 24).
   - [x] Where the choice is kept: in the unused tail of the camera's own settings block, which it saves itself ([11](11-menu-map.md)). Built, with a simulator test in the camera's own code (Dec 24).
   - [x] Camera test 13, part A (card), passed (Dec 24).
   - [x] Flashed: camera test 13, part B, passed (Dec 24), [13](13-kept-choices-test.md). Its hashes are in `cameras/xz1/camera.toml`.
   - [x] Grain is grey while Film Look is Off (the author, Dec 24): built, with a simulator test.
   - [x] Camera test 14, part A (card), passed (Dec 24).
   - [x] Flashed: camera test 14, part B, passed (Dec 24), [14](14-grey-grain-test.md). Its hashes are in `cameras/xz1/camera.toml`.
   - [x] Camera test 12, from the card, passed (Dec 24), with the choice kept in memory only.
   - [x] A shorter name for Kodachrome 64 in the list ("Kodachrome", test 13).
5. **Grain, from the camera's own texture.** The E-P2 has mixed in Grainy Film's texture since its test 88; weakening the noise filter is only its fallback. The XZ-1's Grainy Film
   (rough monochrome) has the same texture and the same passes ([README](README.md), "Grain"; static only). In this order:
   - [x] On the PC: the semaphore of the raw frames is 0x6ECF7AD2 (`FUN_6ed64939` takes them under it), and the stack left in the stills task (0x6F0888A1, 0x1700 bytes): about 4.8 KB at `img_exec` ([09](09-grain-test.md)).
   - [x] The read-only probe is `plugin/poolprobe`, with simulator tests and `decode.py` for its log (Dec 24).
   - [x] Run: camera test 9, passed (Dec 24), [08](08-grain-room-test.md). **The JPEG heap has room** (7 blocks) for JPEG, JPEG sequences and RAW + JPEG taken singly or fast. Only a RAW + JPEG
         sequence has none from its second photo on. RAW Data Edit was not seen. It answered: which heap blocks and raw frames are in use when the JPEG is made, for JPEG, RAW + JPEG and a burst, and the times of one Grainy Film shot.
         It comes first because RAW + JPEG decided it on the E-P2, where the heap had no room.
   - [x] The plugin is `plugin/xzgrain`, the E-P2's grain code with the XZ-1's sizes, in 7 heap blocks, with simulator tests (Dec 24).
   - [x] Run: camera test 10, passed (Dec 24), [09](09-grain-test.md): the exact grain at all three strengths, same colours, about 0.7 s longer. RAW Data Edit has it too.
   - [x] In `xzlook`, with `xzlook.grain` in `FILMFX.CFG`, HIGH by default (the author, Dec 24), and two borrowed raw frames when the heap has no room: built, with simulator tests (Dec 24).
   - [x] Camera test 11, part A, passed (Dec 24), [10](10-grain-looks-test.md): the looks with grain, borrowed raw frames, RAW Data Edit, movie.
   - [x] Flashed: camera test 11, part B, passed (Dec 24). Its hashes are in `cameras/xz1/camera.toml`.
6. **Toning** (item 5): done, flashed (test 8).

## 7. Tools

- [x] `olyfw check` works for the XZ-1: loader, plugin, all else stock (Dec 23).
- [x] `tools/mkflashtest.py --camera xz1` (Dec 23).
- [x] `olyfw --camera xz1 build` writes to `out/xz1/`, with the XZ-1's own `cameras/xz1/FILMFX.CFG` (Dec 23).
