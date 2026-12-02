"""Put the full-quality video of each game under its README clip, once its MP4 is uploaded to GitHub.

add_player.py <game>=<URL> [<game>=<URL> ...]      (changes the README files of the repository this script is in)

GitHub shows a video player for a github.com/user-attachments/assets/<id> URL that stands alone on a
line of a README, and the only way to get such a URL is to upload the MP4 in GitHub's web editor (drag
the file into a README being edited there, copy the URL it writes, cancel the edit: no API makes one).
Each game's MP4 is <game>-cutscene.mp4, made by encode.sh (1080p, 60 FPS); see README.md here. The games
are mw3 (README.md), mw2, cod4, aw, bo3, waw, bo1 and ghosts (README-<GAME>.md).

The paragraph goes after the clip's caption in README.md (mw3) or README-<GAME>.md, and a second run
with another URL replaces the first.
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
URL = re.compile(r"https://github\.com/user-attachments/assets/[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}")
LABEL = "*The same recording in full quality (1080p, 60 FPS):*"


def readme(game):
    return ROOT / ("README.md" if game == "mw3" else f"README-{game.upper()}.md")


def add(game, url):
    path = readme(game)
    lines = path.read_bytes().decode("utf-8").split("\n")
    clip = next((i for i, line in enumerate(lines) if f"docs/media/{game}-cutscene.avif" in line), None)
    if clip is None:
        raise SystemExit(f"add_player: {path.name} has no clip of {game}")
    caption = clip + 2  # the clip, a blank line, the caption
    if not lines[caption].startswith("*"):
        raise SystemExit(f"add_player: {path.name} line {caption + 1} is not the clip's caption")
    if lines[caption + 2:caption + 3] == [LABEL]:
        lines[caption + 4] = url  # LABEL, a blank line, the URL
    else:
        lines[caption + 1:caption + 1] = ["", LABEL, "", url]
    path.write_bytes("\n".join(lines).encode("utf-8"))


def main(arguments):
    pairs = [argument.split("=", 1) for argument in arguments]
    if not pairs or any(len(pair) != 2 or not readme(pair[0]).is_file() or not URL.fullmatch(pair[1]) for pair in pairs):
        raise SystemExit(__doc__)
    for game, url in pairs:
        add(game, url)
        print(f"{readme(game).name}: {url}")


if __name__ == "__main__":
    main(sys.argv[1:])
