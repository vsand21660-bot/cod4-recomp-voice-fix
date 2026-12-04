"""A run on a phone: the device's lock, the test app beside the owner's, the recording.

The test app is the debug build under another package name (`-PappSuffix=.vq`),
installed fresh for a round and removed after it. It plays from the disc
image in the phone's Download folder and takes the executables from the
owner's installed game, which is read and never written, or for a game the
owner's app is not read for from a folder of test files on the phone
(scenarios.TEST_FILES). Switches go in through `options.txt`, which only a
debug build reads.
"""
from contextlib import contextmanager
from datetime import datetime, timedelta
from pathlib import Path
import os
import re
import shutil
import subprocess
import threading
import time
import xml.etree.ElementTree as ET

# The longest a slot is held (device-locks/README.txt allows 30 minutes).
SLOT_SECONDS = 28 * 60
LOCK_RETRY_SECONDS = 120
# `screenrecord` stops at three minutes whatever it is asked; a segment ends
# before that, and the next starts this long before it does so that no frame
# falls between two.
SEGMENT_SECONDS = 170
SEGMENT_OVERLAP = 3
# 1080p at this rate keeps a 32 pixel block's edges and a 13 level flash
# (measured: a flash of 13.4 levels reads 13.4 at 4 Mbit/s and at 20).
BIT_RATE = 12_000_000
ACTIVITY = "com.mw2.recomp.MainActivity"
# In a test app's `dlc` folder while it has the packages of a folder of test files: the record of what was lent
# (the folder they go back to, then each package's sha-256, size and name; Device.lend, Device.restore_lent).
LENT = "lent-from.txt"
# A lend copies a package into the app's folder, which is another mount than Download: `mv` there is a copy and
# unlink, and on this Flip 2 it ends short with exit status 0 when the phone has less free space than the file (a
# 2 GB file came back 1.3 GB with its old date), and a copy that is cut leaves a partial file that the next `mv` back
# put over the whole one. Each copy is checked, and needs its size and this much free.
LEND_MARGIN = 256 * 1024 * 1024


class LendError(RuntimeError):
    """A package that cannot be lent or put back whole."""


def lend_room(free, size, margin=LEND_MARGIN):
    """Whether a copy of `size` bytes fits in `free` bytes with `margin` to spare."""
    return free >= size + margin


def restore_choice(home_ok, lent_ok):
    """What to do with a package that was lent: "keep" what the folder it came from has (whole: the lent copy is
    only deleted), "return" the lent copy (whole, while the folder's is missing or short), or "lost" (whole in neither)."""
    if home_ok:
        return "keep"
    return "return" if lent_ok else "lost"


def format_lent(home, entries):
    """The record in the marker: the folder, then `sha256 size name` for each package."""
    return "\n".join([home] + [f"{sha} {size} {name}" for sha, size, name in entries]) + "\n"


def parse_lent(text):
    """(folder, [(sha256, size, name)]) from a record, or None when it is not one (a one-line marker of the harness
    that lent with mv has no checksums)."""
    lines = [line.strip() for line in text.splitlines() if line.strip()]
    entries = []
    for line in lines[1:]:
        parts = line.split(None, 2)
        if len(parts) != 3 or not re.fullmatch(r"[0-9a-f]{64}", parts[0]) or not parts[1].isdigit():
            return None
        entries.append((parts[0], int(parts[1]), parts[2]))
    return (lines[0], entries) if len(lines) > 1 and entries else None


# The run's live input script, in the app's external folder (MW2_INPUT_LIVE).
LIVE = "live-input.txt"
# What a run sets in an app that is already set up: the first-run help dims the picture until it is closed,
# and the touch controls and the statistics line are drawn over it; neither is the game's.
RUN_PREFS = {"seenGameHelp": True, "touchControls": False, "showStats": False, "seenWelcome": True,
             "seenPadWarning": True, "playerNameAsked": True, "autoLaunch": True}


def find_adb():
    named = os.environ.get("ADB")
    if named:
        return named
    found = shutil.which("adb")
    if not found:
        raise SystemExit("adb is not on the PATH: set ADB to platform-tools/adb")
    return found


class DeviceLock:
    """One slot of a lock folder (`mkdir <name>.lock`), held for no longer than a slot at a time."""

    def __init__(self, folder, name, owner, purpose):
        self.path = Path(folder) / f"{name}.lock" if folder else None
        self.owner = owner
        self.purpose = purpose
        self.taken = None

    def reserved_for(self):
        """Who the device is kept for next (`<name>.next`, which only the parent writes), or None."""
        try:
            return self.path.with_suffix(".next").read_text(errors="replace").strip() or None
        except OSError:
            return None

    def acquire(self, say=print):
        if self.path is None:
            return
        while True:
            # A device kept for somebody else is not taken even when it is free.
            named = self.reserved_for()
            if named and named != self.owner:
                say(f"waiting for {self.path.name}: reserved next for {named}")
                time.sleep(LOCK_RETRY_SECONDS)
                continue
            try:
                # mkdir either makes the folder or fails: two agents cannot both take it.
                self.path.mkdir()
                break
            except FileExistsError:
                holder = ""
                try:
                    holder = (self.path / "owner.txt").read_text(errors="replace").strip()
                except OSError:
                    pass
                say(f"waiting for {self.path.name}: {holder or 'held'}")
                time.sleep(LOCK_RETRY_SECONDS)
        self.taken = time.monotonic()
        until = datetime.now() + timedelta(seconds=SLOT_SECONDS)
        (self.path / "owner.txt").write_text(f"{self.owner} until {until:%H:%M} - {self.purpose}\n")
        if named == self.owner:
            # The one it was kept for removes the reservation once it holds the device.
            self.path.with_suffix(".next").unlink(missing_ok=True)
        say(f"took {self.path.name} until {until:%H:%M}")

    def release(self):
        if self.path is None or self.taken is None:
            return
        shutil.rmtree(self.path, ignore_errors=True)
        self.taken = None

    def room_for(self, seconds, before_release=None, say=print):
        """Gives the slot up and queues again when the next run would overrun it."""
        if self.path is None or self.taken is None:
            return
        if time.monotonic() - self.taken + seconds > SLOT_SECONDS:
            if before_release:
                before_release()
            self.release()
            say(f"released {self.path.name} at the end of the slot; queueing again")
            # Whoever waited goes first: their retry comes within two minutes.
            time.sleep(LOCK_RETRY_SECONDS + 10)
            self.acquire(say)

    @contextmanager
    def held(self, say=print):
        self.acquire(say)
        try:
            yield self
        finally:
            self.release()


_CLOCKED = re.compile(r"^\s*(\d+\.\d+)\s.*\b(?:at|since) (\d+\.\d+) s\b")
_PLAYING = re.compile(r"stutters: in play at (\d+\.\d+) s\b")


class RunClock:
    """When, by the phone's time, the run's own clock was at nought.

    The log counts seconds from the game's start and the recording from its
    own; the phone's system log has every line of the game's with the time
    it was written. A line that names its second of the run ("in play at
    30.339 s", "queued ... at 25.00 s", every STUTTER) gives the phone's time
    of the run's nought, and the middle one of all of them is used.
    """

    def __init__(self, device):
        # From now on only: the phone's log before this is other runs'.
        self.process = subprocess.Popen(
            [device.adb_path, "-s", device.serial, "logcat", "-v", "epoch", "-T", "1", "-s", "mw2"],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL, text=True, errors="replace")
        self.noughts = []
        # The seconds of the run at which the log said a level came into play, in order.
        self.plays = []
        self.played = threading.Condition()
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        for line in self.process.stdout:
            found = _CLOCKED.match(line)
            if found:
                self.noughts.append(float(found.group(1)) - float(found.group(2)))
            playing = _PLAYING.search(line)
            with self.played:
                if playing:
                    self.plays.append(float(playing.group(1)))
                self.played.notify_all()

    def wait_play(self, count, timeout):
        """The second of the run the `count`th level (counting from 1) came into play at; None after `timeout` seconds."""
        with self.played:
            if not self.played.wait_for(lambda: len(self.plays) >= count, timeout):
                return None
            return self.plays[count - 1]

    def close(self):
        self.process.terminate()
        self.reader.join(timeout=10)

    def nought(self):
        """The phone's time at the run's second nought; None when no line of the log said."""
        if not self.noughts:
            return None
        ordered = sorted(self.noughts)
        return ordered[len(ordered) // 2]


class Device:
    def __init__(self, serial, suffix=".vq", adb=None):
        self.serial = serial
        self.suffix = suffix
        self.adb_path = adb or find_adb()

    def adb(self, *arguments, timeout=900, check=False):
        done = subprocess.run([self.adb_path, "-s", self.serial, *arguments], capture_output=True, text=True,
                              errors="replace", timeout=timeout, stdin=subprocess.DEVNULL)
        if check and done.returncode:
            raise RuntimeError(f"adb {' '.join(arguments[:3])}: {(done.stdout + done.stderr).strip()[:400]}")
        return (done.stdout + done.stderr).strip()

    def shell(self, command, timeout=900):
        return self.adb("shell", command, timeout=timeout)

    def package(self, game):
        return f"com.{game}.recomp{self.suffix}"

    def external(self, game):
        return f"/sdcard/Android/data/{self.package(game)}/files"

    def owner_game(self, game):
        return f"/sdcard/Android/data/com.{game}.recomp/files/game"

    def has(self, path):
        return self.shell(f"[ -e '{path}' ] && echo yes").strip() == "yes"

    def disc_image(self, game, names):
        """The first of a game's disc images that is in the phone's Download folder, or in a memory card's."""
        for name in names:
            path = f"/sdcard/Download/{name}"
            if self.has(path):
                return path
        # A phone whose own storage has no room for another image keeps it on the card.
        for name in names:
            found = self.shell(f"ls -d /storage/*-*/Download/'{name}' 2>/dev/null").splitlines()
            if found and found[0].startswith("/storage/"):
                return found[0].strip()
        return None

    def install(self, game, apks):
        """Installs the test app and its game code, fresh."""
        self.remove(game)
        for name in (f"{game}{self.suffix}.apk", f"{game}-game{self.suffix}.apk"):
            apk = Path(apks) / name
            if not apk.is_file():
                raise RuntimeError(f"{apk} is not built (docs/visualqa.md, Building the test apps)")
            said = self.adb("install", "-r", str(apk), timeout=1200)
            if "Success" not in said:
                raise RuntimeError(f"installing {name}: {said[-300:]}")

    # What a lend does on the phone, one command each (the decisions are `lend_room` and `restore_choice`).
    def _size(self, path):
        said = self.shell(f"stat -c %s '{path}' 2>/dev/null").strip()
        return int(said) if said.isdigit() else None

    def _sha(self, path):
        said = self.shell(f"sha256sum '{path}' 2>/dev/null").split()
        return said[0] if said else None

    def _free(self, path):
        fields = self.shell(f"df -k '{path}' | tail -1").split()
        return int(fields[3]) * 1024

    def _copy(self, source, target):
        return "copied" in self.shell(f"cp '{source}' '{target}' && echo copied")

    def _rename(self, source, target):
        self.shell(f"mv '{source}' '{target}'")

    def _remove(self, path):
        self.shell(f"rm -f '{path}'")

    def _read(self, path):
        return self.shell(f"cat '{path}' 2>/dev/null")

    def _write(self, path, text):
        self._push_text(text, path)

    def _names(self, folder):
        return [name for name in self.shell(f"ls '{folder}' 2>/dev/null").split() if not name.endswith(".part")]

    def _whole(self, path, size, sha):
        """Whether the file is `size` bytes of `sha` (the sha is only read when the size is right)."""
        return self._size(path) == size and self._sha(path) == sha

    def _copy_whole(self, source, target, size, sha):
        """Copies `source` to `target` through a `.part` file beside it, and puts it in place by a rename only when the
        copy is `size` bytes of `sha`; whatever is at `target` stays until then. LendError when it is not."""
        part = f"{target}.part"
        self._remove(part)
        if not self._copy(source, part) or not self._whole(part, size, sha):
            got = self._size(part)
            self._remove(part)
            raise LendError(f"copying {source} to {target} came out {got} bytes of {size} (or its sha-256 is wrong, or the "
                            f"copy failed): the phone is full or the copy was cut; nothing was replaced or removed")
        self._rename(part, target)

    def lend(self, files, external):
        """Copies the content packages of `files` (every file but the executables) into the app's `dlc` folder.

        The sha-256 and size of each are written in the marker before anything is copied (what `restore_lent` checks
        against); each needs its size and `LEND_MARGIN` free first, and a package is removed from `files` only after
        its copy is whole. LendError names what failed and leaves the package where it was."""
        dlc = f"{external}/dlc"
        names = [name for name in self._names(files) if not (name.startswith("default") or name == "nxeart")]
        if not names:
            return
        self.shell(f"mkdir -p {dlc}")
        entries = []
        for name in names:
            size = self._size(f"{files}/{name}")
            if not size:
                raise LendError(f"{files}/{name} cannot be read")
            entries.append((self._sha(f"{files}/{name}"), size, name))
        self._write(f"{dlc}/{LENT}", format_lent(files, entries))
        for sha, size, name in entries:
            free = self._free(dlc)
            if not lend_room(free, size):
                raise LendError(f"{name} is {size >> 20} MB and the phone has {free >> 20} MB free, where the copy "
                                f"needs {(size + LEND_MARGIN) >> 20}: free space on the phone; {files}/{name} was not touched")
            self._copy_whole(f"{files}/{name}", f"{dlc}/{name}", size, sha)
            self._remove(f"{files}/{name}")

    def restore_lent(self, external):
        """Puts back what was lent to the app (`lend`), whether the run ended well or was cut: for each package, the
        folder it came from keeps its copy when that is whole (the one in `dlc` is only deleted then), gets the one from
        `dlc` when only that is whole, and a package that is whole in neither place is a LendError, naming both, with
        both left where they are (nothing is deleted, and the app is not removed over it)."""
        dlc = f"{external}/dlc"
        text = self._read(f"{dlc}/{LENT}")
        if not text.strip():
            return
        record = parse_lent(text)
        if record is None:
            raise LendError(f"{dlc}/{LENT} is not a record this harness wrote (an older one lent with mv, unchecked): "
                            f"look at {dlc} and the folder it names by hand; nothing was moved")
        home, entries = record
        for sha, size, name in entries:
            at_home, lent = f"{home}/{name}", f"{dlc}/{name}"
            home_ok = self._whole(at_home, size, sha)
            lent_ok = not home_ok and self._whole(lent, size, sha)
            choice = restore_choice(home_ok, lent_ok)
            if choice == "lost":
                raise LendError(f"{name} is not whole in either place: {at_home} is {self._size(at_home)} bytes, {lent} is "
                                f"{self._size(lent)}, of {size}; both are left as they are")
            if choice == "return":
                self._copy_whole(lent, at_home, size, sha)
            self._remove(lent)
            self._remove(f"{lent}.part")
        self._remove(f"{dlc}/{LENT}")

    def provision(self, game, image, files, packages=False, more_prefs=None):
        """The executables out of `files` and the preferences of a set-up app.

        `files` is only read, but for its content packages when `packages` says it has some (Advanced Warfare's
        install disc's two): they are lent to the app, copied into the `dlc` folder beside its game folder,
        where the launcher counts the game as set up, and `remove` copies them back (`lend`, `restore_lent`: every
        copy is checked by size and sha-256 before the one it came from is touched; a plain `mv` between Download
        and the app's folder is a copy, which on a full phone ends short without an error). Not a second copy kept
        for the run: that would be four gigabytes more on the phone than the lend needs.
        """
        package, external = self.package(game), self.external(game)
        if not self.has(f"{files}/default.xex"):
            raise RuntimeError(f"{files} has no game")
        self.restore_lent(external)
        self.shell(f"mkdir -p {external}/game")
        self.shell(f"cd {files} && for f in default.xex default_mp.xex nxeart; do "
                   f"[ -e $f ] && cp -r $f {external}/game/; done")
        if packages:
            self.lend(files, external)
        # The app reads the image where it lies, which needs all-files access.
        self.shell(f"appops set {package} MANAGE_EXTERNAL_STORAGE allow")
        values = {"gameDirectory": f"{external}/game", "discImage": image or "", "seenWelcome": True,
                  "fpsCapFollowsScreen": True, "seenPadWarning": True, "playerNameAsked": True,
                  # The help over the game at a run's start dims the picture until it is closed.
                  "seenGameHelp": True,
                  # Left false, the driver the build carries becomes the default, as on a player's phone.
                  "driverChoiceMade": False,
                  # The touch controls and the statistics line cover the picture and are not the game's.
                  "touchControls": False, "showStats": False, "autoLaunch": True}
        values.update(more_prefs or {})
        rows = []
        for name, value in values.items():
            if isinstance(value, bool):
                rows.append(f'    <boolean name="{name}" value="{str(value).lower()}" />')
            elif isinstance(value, int):
                rows.append(f'    <int name="{name}" value="{value}" />')
            elif isinstance(value, float):
                rows.append(f'    <float name="{name}" value="{value}" />')
            else:
                rows.append(f'    <string name="{name}">{value}</string>')
        xml = "<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n<map>\n" + "\n".join(rows) + "\n</map>\n"
        self._push_text(xml, "/data/local/tmp/vq_prefs.xml")
        # files/ must be there before a run request is written, or the app starts its first title. The game
        # folder and the image move out of the preferences into files/install-place.properties the first time
        # the app reads them (InstallPlace.kt): without that file, these are read again.
        self.shell(f"run-as {package} sh -c 'mkdir -p shared_prefs files; rm -f files/install-place.properties; "
                   f"cp /data/local/tmp/vq_prefs.xml shared_prefs/mw2.xml'")
        self.shell("rm -f /data/local/tmp/vq_prefs.xml")

    def _push_text(self, text, remote):
        local = Path(os.environ.get("TEMP", "/tmp")) / f"vq_{os.getpid()}_{Path(remote).name}"
        local.write_text(text, newline="\n")
        try:
            self.adb("push", str(local), remote, check=True)
        finally:
            local.unlink()

    def set_prefs(self, game, values):
        """Sets preferences of an app that is already set up and leaves every other one as it is.

        `provision` writes a whole file, for an app it has just installed. An app set up by hand (Black Ops III's
        takes minutes to build its game code on the phone) keeps its driver choices and what it has learnt of the
        phone; what a run has to change is the help over the picture and the touch controls, which are not the game's.
        """
        package = self.package(game)
        self.shell(f"am force-stop {package}")
        said = self.shell(f"run-as {package} cat shared_prefs/mw2.xml")
        root = ET.fromstring(said) if said.lstrip().startswith("<?xml") else ET.Element("map")
        for name, value in values.items():
            for old in [element for element in root if element.get("name") == name]:
                root.remove(old)
            if isinstance(value, bool):
                ET.SubElement(root, "boolean", name=name, value=str(value).lower())
            elif isinstance(value, int):
                ET.SubElement(root, "int", name=name, value=str(value))
            else:
                ET.SubElement(root, "string", name=name).text = str(value)
        self._push_text("<?xml version='1.0' encoding='utf-8' standalone='yes' ?>\n"
                        + ET.tostring(root, encoding="unicode") + "\n", "/data/local/tmp/vq_prefs.xml")
        self.shell(f"run-as {package} sh -c 'mkdir -p shared_prefs; cp /data/local/tmp/vq_prefs.xml shared_prefs/mw2.xml'")
        self.shell("rm -f /data/local/tmp/vq_prefs.xml")

    def package_titles(self, game):
        """The display names of the content packages in a test app's `dlc` folder: what each package's header says.

        A package (STFS) has its display name in UTF-16 at 0x411. A run of a map that is a pack's asks for
        it by name, and a phone without the pack is not a failed run.
        """
        folder = f"{self.external(game)}/dlc"
        titles = []
        for name in self.shell(f"ls {folder}").split():
            done = subprocess.run([self.adb_path, "-s", self.serial, "exec-out", f"head -c 4352 {folder}/{name}"],
                                  capture_output=True, timeout=120, stdin=subprocess.DEVNULL)
            header = done.stdout
            if header[:4] in (b"LIVE", b"PIRS", b"CON "):
                titles.append(header[0x411:0x411 + 0x80].decode("utf-16-be", "ignore").split("\0")[0])
        return titles

    def live(self, game, line):
        """Adds a line to the run's live input script (MW2_INPUT_LIVE): its times count from the moment the game reads it."""
        self.shell(f"printf '%s\\n' '{line}' >> {self.external(game)}/{LIVE}")

    def start(self, game, title, options):
        """Starts a run with these switches; returns the clock that places the phone's time in the run."""
        package, external = self.package(game), self.external(game)
        self.shell(f"am force-stop {package}")
        self._push_text("".join(f"{name}={value}\n" for name, value in options.items()), f"{external}/options.txt")
        self.shell(f"run-as {package} sh -c 'printf \"{title}\\n\\n\" > files/run_request.txt'")
        self.shell(f"rm -f {external}/game.log {external}/{LIVE}; run-as {package} rm -f files/game.log; "
                   f"rm -rf {external}/vqframes; mkdir -p {external}/vqframes")
        clock = RunClock(self)
        self.shell(f"input keyevent KEYCODE_WAKEUP; svc power stayon true; am start -n {package}/{ACTIVITY}")
        deadline = time.monotonic() + 40
        while time.monotonic() < deadline:
            if self.running(game):
                return clock
            time.sleep(1)
        clock.close()
        raise RuntimeError(f"{package} did not start a game (is its game code current, and the game folder whole?)")

    def running(self, game):
        return bool(self.shell(f"pidof {self.package(game)}:game").strip())

    def stop(self, game):
        self.shell(f"am force-stop {self.package(game)}; svc power stayon false")

    def remove(self, game):
        """Takes the test app, its game code and everything they wrote off the phone."""
        package = self.package(game)
        self.shell(f"am force-stop {package}")
        # Before the app goes, and its folder with it: the packages it was lent (provision) go back, checked. A
        # package that cannot be put back whole stops the removal, so the copy that is left is not deleted with the app.
        self.restore_lent(f"/sdcard/Android/data/{package}/files")
        for name in (package, f"{package}.game"):
            self.adb("uninstall", name)
        self.shell(f"rm -rf /sdcard/Android/data/{package} /sdcard/vq_*.mp4")

    def battery(self):
        said = self.shell("dumpsys battery")
        values = {}
        for line in said.splitlines():
            name, _, value = line.strip().partition(": ")
            if name in ("level", "temperature") and value.isdigit():
                values[name] = int(value)
        return values.get("level", 0), values.get("temperature", 0) / 10.0

    def record(self, seconds, folder, stem):
        """Records the screen for this long, in segments; returns [(file, the phone's time at its start)].

        Each segment is its own `screenrecord`, started while the last one
        still runs. The phone's time is read in the same shell just before
        it starts, which places the segment in the run (RunClock) to a few
        tenths of a second.
        """
        segments = []
        threads = []
        errors = []

        def one(index, length):
            remote = f"/sdcard/vq_{stem}_{index}.mp4"
            try:
                said = self.shell(f"date +%s.%N; screenrecord --bit-rate {BIT_RATE} "
                                  f"--time-limit {length} {remote}", timeout=length + 60)
                segments.append((index, remote, float(said.split()[0])))
            except (RuntimeError, ValueError, IndexError, subprocess.TimeoutExpired) as error:
                errors.append(f"segment {index}: {error}")

        started = time.monotonic()
        begin = 0.0
        index = 0
        while begin < seconds:
            time.sleep(max(0.0, started + begin - time.monotonic()))
            length = max(2, int(min(SEGMENT_SECONDS, seconds - begin)))
            thread = threading.Thread(target=one, args=(index, length))
            thread.start()
            threads.append(thread)
            begin += SEGMENT_SECONDS - SEGMENT_OVERLAP
            index += 1
        for thread in threads:
            thread.join()
        if errors:
            raise RuntimeError("; ".join(errors))
        # The file is whole a moment after screenrecord returns.
        time.sleep(1)
        pulled = []
        for index, remote, uptime in sorted(segments):
            local = Path(folder) / f"{stem}_{index}.mp4"
            self.adb("pull", remote, str(local), timeout=600, check=True)
            self.shell(f"rm -f {remote}")
            pulled.append((local, uptime))
        return pulled

    def pull_log(self, game, local):
        self.adb("pull", f"{self.external(game)}/game.log", str(local), check=True)
        return local

    def pull_dumps(self, game, folder):
        """The frames the game wrote itself, when it was asked to; the folder, or None."""
        remote = f"{self.external(game)}/vqframes"
        if not self.shell(f"ls {remote} | head -1").strip():
            return None
        self.adb("pull", remote, str(folder), timeout=1200, check=True)
        self.shell(f"rm -rf {remote}")
        return Path(folder)
