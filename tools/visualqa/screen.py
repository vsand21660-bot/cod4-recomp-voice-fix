"""Reading what a phone's screen says, for a script that must wait for a menu instead of for a time.

A title's menus open when they open: a Flip 2 at 60 Hz takes seconds longer than a Thor to load the multiplayer
lobby, and a script by the clock presses into the loading. The game's log says little of its menus, so the
screen is read: a picture of it (`adb screencap`) goes through Windows' own text recognition (`ocr.ps1`, built
into Windows 10 and 11, no package to install) and the words are matched loosely, as the recognition mistakes
letters ("Browse" comes back "Erowse") and a menu's highlighted entry cannot be told from the rest by it.
"""
import difflib
import os
import re
import subprocess
import tempfile
import time
from pathlib import Path

_SCRIPT = Path(__file__).resolve().parent / "ocr.ps1"
_TOKEN = re.compile(r"[a-z0-9]+")


def normalise(text):
    return " ".join(_TOKEN.findall(text.lower()))


def shows(text, phrase):
    """Whether the words of a screen show the phrase, to the letters the recognition gets wrong.

    A phrase that starts with `!` is shown when the screen does not show the rest of it. Several phrases
    separated by `|` are shown when any one is; separated by `&` (binding closer than `|`), when all are:
    `choose class|!choose team&!yes no` is a class menu, or a screen with neither the team menu nor a dialog."""
    if "|" in phrase:
        return any(shows(text, part) for part in phrase.split("|"))
    if "&" in phrase:
        return all(shows(text, part) for part in phrase.split("&"))
    if phrase.startswith("!"):
        return not shows(text, phrase[1:])
    words = normalise(text).split()
    wanted = normalise(phrase).split()
    if not wanted:
        return True
    # The recognition may join or split words: the letters alone, then the words one by one.
    if "".join(wanted) in "".join(words):
        return True
    for start in range(len(words) - len(wanted) + 1):
        if all(difflib.SequenceMatcher(None, words[start + at], word).ratio() >= 0.75 for at, word in enumerate(wanted)):
            return True
    return False


def absent(phrase):
    """The phrase a screen shows when it shows none of the alternatives of `phrase` (`a|b` -> `!a&!b`): a menu
    known by several of its words is gone only when every one of them is. `!` before a list would only negate its
    first alternative."""
    return "&".join("!" + part for part in phrase.split("|"))


def read(device, folder=None):
    """The text on the phone's screen now."""
    folder = folder or tempfile.gettempdir()
    picture = Path(folder) / f"vq_screen_{os.getpid()}.png"
    shot = subprocess.run([device.adb_path, "-s", device.serial, "exec-out", "screencap", "-p"],
                          capture_output=True, timeout=60, stdin=subprocess.DEVNULL)
    if not shot.stdout.startswith(b"\x89PNG"):
        raise RuntimeError("the phone gave no screenshot")
    picture.write_bytes(shot.stdout)
    try:
        done = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(_SCRIPT), str(picture)],
                              capture_output=True, text=True, errors="replace", timeout=60, stdin=subprocess.DEVNULL)
    finally:
        picture.unlink(missing_ok=True)
    if done.returncode:
        raise RuntimeError(f"reading the screen needs Windows' text recognition (ocr.ps1): {done.stderr.strip()[:300]}")
    return done.stdout.strip()


def wait_for(device, phrase, timeout, every=1.0):
    """(whether the screen showed the phrase before `timeout` seconds, the last text read)."""
    deadline = time.monotonic() + timeout
    text = ""
    while True:
        text = read(device)
        if shows(text, phrase):
            return True, text
        if time.monotonic() >= deadline:
            return False, text
        time.sleep(every)
