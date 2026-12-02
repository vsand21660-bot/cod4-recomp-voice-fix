# README clips

The clip at the top of each game's README (`docs/media/<game>-cutscene.avif`, `<game>` being mw3, mw2, cod4, aw, bo3,
waw, bo1 or ghosts) is a recording of the app on an AYN Thor. Three scripts make and check it:

| file | what it does |
|---|---|
| `encode.sh <name> <start s> <length s>` | `raw/<name>.mp4` (an `adb shell screenrecord` file) cut into `<name>.mp4` (H.264, 1920x1080, 60 FPS: the full-quality video) and `<name>.avif` (the clip), then `check_clip.py` on the AVIF. `AVIF_ONLY=1` makes the AVIF from the existing `<name>.mp4`, which is how the eight clips were remade: their recordings were not kept. The script's header lists every setting. |
| `check_clip.py <clip.avif> <video.mp4>` | Decodes the AVIF and compares every frame with the picture the encoder was given: frame count, worst 8x8 block, mean difference and mean colour shift. Exits 1 on a missing frame, a block above 30, a mean above 4 or a colour shift above 2 levels. |
| `add_player.py <game>=<URL> ...` | Puts the full-quality video under the clip in the game's README, after its MP4 is uploaded (below). |

`tests/readme_clips_test.py` (run by the tests workflow) reads each AVIF's boxes, without a decoder: 960x540, 30 FPS, one frame time, an edit
list that repeats (a viewer loops it), the BT.709 label, at most 6 MB; and that each README shows its own clip.

    set FFMPEG=C:\Users\solim\mw3-android-work\toolchain\ffmpeg\ffmpeg.exe
    set CLIPS=D:\recomp\ReadmeClips\cutscenes2
    set AVIF_ONLY=1
    bash tools/readme_clips/encode.sh mw3-cutscene        (one of the eight; the folder has <game>-cutscene.mp4)

## Why an AVIF, 960x540, 30 FPS

The clips were WebPs of 1280x720 at 10 FPS and quality 40, every frame whole, lowered further to stay under 4.5 MB: blocky and choppy.
A WebP frame has no relation to the one before it (no motion prediction), so a smooth clip costs frames x frame size: at quality 75 and
960x540, 12.5 s is 4.6 MB at 20 FPS and AW's 20 s is 10 MB at 20 FPS, 15 MB at 30. An animated AVIF is AV1 video in an image file: with
motion prediction the same pictures at 30 FPS are 2.1 MB and 5.8 MB, and the dark gradients stay smooth where a WebP shows a mosaic.
A GIF (gifski, 960 wide) is 14 to 34 MB for the 12.5 s clip, with dithered grain in every dark scene.

- **Size limit 6 MB** (`AVIF_MB`: the crf rises by 2 until it fits; the eight are 1.3-5.8 MB, 29 MB together, the WebPs were 33 MB). A README
  picture from the repository is served from `github.com/<owner>/<repo>/raw/...`, not through GitHub's image proxy (Camo), whose limit is 5 MB
  for pictures from other sites, so that limit does not apply. What a clip costs is that every game's mirror carries all eight
  clips for ever (Publishing, below).
- **960x540**: a README column is 830-890 CSS pixels wide, and the recordings (1080p from a hardware encoder at about 1.8-5 Mbit/s, with
  blocks in every dark scene) have no detail that a larger picture would show.
- **30 FPS**: every second frame of the MP4's 60. AV1 spends 15-20% more on it than on 24 FPS.
- **The colours**: the recordings are BT.601 (`bt470bg`), and every browser reads an AVIF labelled BT.709 as such, so encode.sh converts the
  matrix (zscale) and labels the clip BT.709, limited range. ffmpeg's `scale` does not convert between YUV matrices: a clip made with it and
  labelled BT.709 has its green 2.6 levels low, which `check_clip.py` reports as a colour shift.
- Needs Chrome 85, Firefox 113, Safari 16.4 or Edge 121 (caniuse.com/avif); a browser without AVIF shows the alt text. Chrome 158 plays the
  clip at its own rate and loops it, Firefox 149 and WebKit decode it; Safari itself was not available to try.

## The full-quality video

GitHub shows a video player only for a `https://github.com/user-attachments/assets/<id>` URL alone on a line of a README, and no API
makes one: the MP4 has to be dragged into the web editor. A repository `.mp4` link does not play (the file's page has no player and `raw`
is `application/octet-stream`, so it downloads), and eight MP4s would be 59 MB more in every mirror for ever, so they are not committed.
For each game:

1. Open the game's README on github.com in the editor (the pencil), drag `<game>-cutscene.mp4` (1080p, 60 FPS, 5.8-7.6 MB, under the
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
eight files, about 29 MB at this size, to every mirror for ever.
