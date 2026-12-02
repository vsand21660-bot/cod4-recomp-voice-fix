# README clips

The clip at the top of each game's README (`docs/media/<game>-cutscene.avif`, `<game>` being mw3, mw2, cod4, aw, bo3,
waw, bo1 or ghosts) is a recording of the app on an AYN Thor. Five scripts make and check it:

| file | what it does |
|---|---|
| `record.py <game>` | One run of the game on the Thor (the scene of the first clips: console, input script and title per game are in the script) at the Best looking preset with the statistics line on, recorded by `adb shell screenrecord --bit-rate 40M` (or `--method scrcpy`). Writes `<out>/<game><tag>.mp4`, the run's `game.log` and the file's real bit rate. Needs the Thor's lock (docs/visualqa.md) and the test apps built under a suffix. |
| `findcut.py <new.mp4> <old clip.mp4> <expected start>` | Where in a new recording an old clip's scene starts (frame matching), to cut the same scene again. |
| `encode.sh <name> <start s> <length s>` | `raw/<name>.mp4` (a recording) cut into `<name>.mp4` (H.264, 1920x1080, 60 FPS, under the 10 MB GitHub's web editor takes: the full-quality video) and `<name>.avif` (the clip), then `check_clip.py` on the AVIF. The AVIF is made from the recording itself, never from the MP4: the MP4 is 3-9 Mbit/s and the AVIF made from it showed the MP4's blocks. `AVIF_ONLY=1` makes it from an existing `<name>.mp4` instead. The script's header lists every setting. |
| `check_clip.py <clip.avif> <video.mp4>` | Decodes the AVIF and compares every frame with the picture the encoder was given: frame count, worst 8x8 block, mean difference and mean colour shift. Exits 1 on a missing frame, a block above 30, a mean above 4 or a colour shift above 2 levels. |
| `add_player.py <game>=<URL> ...` | Puts the full-quality video under the clip in the game's README, after its MP4 is uploaded (below). |

`tests/readme_clips_test.py` (run by the tests workflow) reads each AVIF's boxes, without a decoder: 960x540, 30 FPS, one frame time, an edit
list that repeats (a viewer loops it), the BT.709 label, at most 6.5 MB; and that each README shows its own clip.

    set FFMPEG=C:\Users\solim\mw3-android-work\toolchain\ffmpeg\ffmpeg.exe
    python tools/readme_clips/record.py mw3 --apks <folder of mw3.rc4.apk, mw3-game.rc4.apk> --out raw --tag _sr40
    python tools/readme_clips/findcut.py raw/mw3_sr40.mp4 <the old mw3 clip, as an MP4> 69.7      (where the scene starts: 69.217)
    set CLIPS=<folder with raw\ and nothing else> & set SRC=mw3_sr40
    bash tools/readme_clips/encode.sh mw3-cutscene 69.217 12.52

## Recording (2 December 2026)

- **`adb shell screenrecord --size 1920x1080 --bit-rate 40M`**, one run of each game, the scene and settings of the first clips (Best looking,
  render multiplier 1x, the app's statistics line and MENU button visible, no touch controls). The Thor's encoder is variable-rate and treats
  the rate as a ceiling: the eight recordings average 2.8-28.6 Mbit/s (menus and loading screens are in the average; a dark Zombies map is
  at the bottom and AW's fast pod scene near the top). scrcpy (v5.0.1, `--method scrcpy`, `--cbr` for a constant rate) was prepared and not
  needed, and `MW2_DUMP_FRAMES` would have left out the app's overlay (it dumps the game's frames, not the screen).
- **The old clips' blocks were made after the recording**: their MP4s were made with a ceiling of 7.3 MB (about 3 Mbit/s for a 20 s clip at
  1080p60) and the AVIFs of the morning of 2 December were made from those MP4s. The recordings of 1 December were not kept (but for BO3's menus),
  so what they looked like cannot be checked; the new clips are cut from the recordings and the AVIF is made from them directly.
- **The BO3 run** needs a profile's first-run screens answered (brightness, safe area): `20:a,28:a,36:a,46:a,56:a,66:a,76:a`, the last press
  skips the character film so that the alley follows the flyover. The clip is the flyover (7 s), a dip to black and the alley (12 s), joined with
  fades by ffmpeg into `bo3_joined.mp4` (CRF 10, a lossless-enough intermediate) which `encode.sh` takes as SRC.
- Needs: the 16 test APKs (app and game code of each title, built under `-PappSuffix=.rc4` from the head, docs/visualqa.md; the game libraries
  of the titles are those the release gates and the earlier agents built), the discs in the phone's Download folder (Ghosts: its extracted
  `game` and `dlc` folders pushed into the test app's files, 7.4 GB), the lock of the Thor.

## Why an AVIF, 960x540, 30 FPS

The clips were WebPs of 1280x720 at 10 FPS and quality 40, every frame whole, lowered further to stay under 4.5 MB: blocky and choppy.
A WebP frame has no relation to the one before it (no motion prediction), so a smooth clip costs frames x frame size: at quality 75 and
960x540, 12.5 s is 4.6 MB at 20 FPS and AW's 20 s is 10 MB at 20 FPS, 15 MB at 30. An animated AVIF is AV1 video in an image file: with
motion prediction the same pictures at 30 FPS are about 2 MB and 6 MB, and the dark gradients stay smooth where a WebP shows a mosaic.
A GIF (gifski, 960 wide) is 14 to 34 MB for the 12.5 s clip, with dithered grain in every dark scene.

- **Size limit 6.5 MB** (`AVIF_MB`: the crf rises by 2 until it fits; the eight are 1.3-6.4 MB, 31 MB together, the WebPs were 33 MB). A README
  picture from the repository is served from `github.com/<owner>/<repo>/raw/...`, not through GitHub's image proxy (Camo), whose limit is 5 MB
  for pictures from other sites, so that limit does not apply. What a clip costs is that every game's mirror carries all eight
  clips for ever (Publishing, below). Ghosts' foliage and MW2's sea need crf 32 and 30 to fit; at crf 34 Ghosts' mean difference from its
  source was 4.1 and `check_clip.py` refused it.
- **960x540**: a README column is 830-890 CSS pixels wide.
- **30 FPS**: every second frame of the MP4's 60. AV1 spends 15-20% more on it than on 24 FPS.
- **The colours**: the recordings are BT.601 (`bt470bg`), and every browser reads an AVIF labelled BT.709 as such, so encode.sh converts the
  matrix (zscale) and labels the clip BT.709, limited range. ffmpeg's `scale` does not convert between YUV matrices: a clip made with it and
  labelled BT.709 has its green 2.6 levels low, which `check_clip.py` reports as a colour shift.
- Needs Chrome 85, Firefox 113, Safari 16.4 or Edge 121 (caniuse.com/avif); a browser without AVIF shows the alt text. Chrome 158 plays the
  clip at its own rate and loops it, Firefox 149 and WebKit decode it; Safari itself was not available to try.

## The full-quality video

GitHub shows a video player only for a `https://github.com/user-attachments/assets/<id>` URL alone on a line of a README, and no API
makes one: the MP4 has to be dragged into the web editor. A repository `.mp4` link does not play (the file's page has no player and `raw`
is `application/octet-stream`, so it downloads), and eight MP4s would be 70 MB more in every mirror for ever, so they are not committed.
For each game:

1. Open the game's README on github.com in the editor (the pencil), drag `<game>-cutscene.mp4` (1080p, 60 FPS, 7.2-9.7 MB, under the
   10 MB a free account may upload) into the text, copy the `user-attachments` URL it writes, and cancel the edit.
2. `python tools/readme_clips/add_player.py mw3=<URL> aw=<URL> ...` puts this after the clip's caption (a second run with another URL
   replaces the first):

```markdown
*The same recording in full quality (1080p, 60 FPS):*

https://github.com/user-attachments/assets/<id>
```

## Publishing

A game's README and `docs/media` reach the public mirrors with the rest of the branch: `python tools/release/release.py sync --push`
(`RELEASE_WORK` the folder with the mirrors' clones; docs/android-releases.md, The automated procedure). Every game is released, so
`unreleased.json` hides no clip and each mirror's main gets all eight. A mirror's main is never rewritten, so each re-encode adds the
eight files, about 31 MB at this size, to every mirror for ever.
