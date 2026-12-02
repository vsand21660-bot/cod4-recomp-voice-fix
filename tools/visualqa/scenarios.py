"""The standard scenarios: what each title is asked to do while it is recorded.

A scenario starts one title, loads a level or a match from the console
(`MW2_CONSOLE`), and walks the player through it with a pad script
(`MW2_INPUT_SCRIPT`) for a fixed time. The suite is one campaign level and
one match for every title, and Survival where the title has it;
`visualqa.py suite` runs them all.

A scenario is calm, a fight, or calm and then a fight. Shots, sparks and
explosions light patches of the picture for single frames, which is what a
flickering shadow does too, so the single-frame checks judge the calm part
alone: a match is walked through empty first, and its bots join (and the
player fires) from `combat_from`.
"""
from dataclasses import dataclass, field

# The disc images a game is played from, by the names they have had in a
# phone's Download folder; the first one there is used.
DISC_IMAGES = {
    "mw2": ["mw2.iso", "Call of Duty - Modern Warfare 2.iso"],
    "mw3": ["mw3.iso", "Call of Duty - Modern Warfare 3.iso"],
    "cod4": ["Call of Duty 4 - Modern Warfare (USA, Europe).iso", "cod4.iso"],
    "aw": ["Call of Duty - Advanced Warfare (USA, Europe) (En,Fr,De,Es,It,Pl,Ru) (Game Disc).iso", "aw.iso"],
    "waw": ["Call of Duty - World at War (USA, Europe).iso", "waw.iso"],
    "bo1": ["Call of Duty - Black Ops (USA, Europe).iso", "bo1.iso"],
    "ghosts": ["Call of Duty - Ghosts (USA, Europe) (Disc 1) (Game Disc).iso", "ghosts.iso"],
}

# The games the owner's app is not read for, and the folder in a phone's
# storage their test files are pushed to once instead. Advanced Warfare's
# install is the owner's and eleven gigabytes; the folder has the two
# executables (`aw/tu0/default.xex`, `default_mp.xex` of a set-up checkout)
# and the install disc's two packages (`aw/install/content/.../00000002/*`),
# and the game is played from the Game Disc's image like the others.
TEST_FILES = {
    "aw": "/sdcard/Download/visualqa-aw",
    # World at War has no owner's app to read: its two executables (`waw/tu0/default.xex`,
    # `default_mp.xex` of a set-up checkout) are pushed here once.
    "waw": "/sdcard/Download/visualqa-waw",
    # Black Ops has no owner's app to read: the folder has its two executables
    # (`bo1/tu0/default.xex`, `default_mp.xex` of a set-up checkout) and no packages.
    "bo1": "/sdcard/Download/visualqa-bo1",
    # Ghosts has no owner's app to read: the folder has its two executables (`ghosts/tu0/default.xex`,
    # `default_mp.xex` of a set-up checkout) and the install disc's package
    # (`ghosts/install/content/.../00000002/*`), lent to the test app as Advanced Warfare's are.
    "ghosts": "/sdcard/Download/visualqa-ghosts",
}

# The devices the suite runs on: the name of each one's lock, and its serial.
DEVICES = {
    "thor": "f4ecf93d",  # AYN Thor, Adreno 740, 120 Hz
    "flip": "f315edc9",  # Retroid Pocket Flip 2, Adreno 650, 60 Hz
}


def shifted(script, delay):
    """A pad script with every entry `delay` seconds later."""
    entries = []
    for entry in script.split(","):
        if entry:
            at, _, rest = entry.partition(":")
            entries.append(f"{float(at) + delay:g}:{rest}")
    return ",".join(entries)


def walk(start, end, fire_from=None, rest=0.0):
    """A pad script that walks and turns from `start` to `end` seconds, and fires from `fire_from`.

    Forward for 2.4 s of every 3, a turn between (left and right by turns of
    unequal length, so the path does not close on itself), a sidestep and a
    jump now and then, and in a fight a burst of fire every twelve seconds:
    enough to load new parts of a level, cross lit and shadowed ground and
    draw the weapon's effects. With `rest` the player stands that long after
    every twelve seconds of it: a shadow that flickers is seen best in a
    view that does not move.
    """
    turns = ("rx+:0.25", "rx-:0.5", "rx-:0.35", "rx-:0.35", "rx-:0.5", "rx-:0.25", "rx+:0.5", "rx+:0.25",
             "rx-:0.35", "rx+:0.5", "rx+:0.5", "rx+:0.25")
    entries = []
    step = 0
    at = float(start)
    while at + 3.0 <= end:
        entries.append(f"{at:.1f}:ly+:2.4")
        entries.append(f"{at + 2.5:.1f}:{turns[step % len(turns)]}")
        if fire_from is not None and at >= fire_from and step % 4 == 1:
            entries.append(f"{at + 1.0:.1f}:rt:0.4")
        if step % 7 == 4:
            entries.append(f"{at + 0.5:.1f}:lx+:1.2")
        if step % 9 == 6:
            entries.append(f"{at + 0.2:.1f}:a")
        at += 3.0
        step += 1
        if rest and step % 4 == 0:
            at += rest
    return ",".join(entries)


@dataclass
class Scenario:
    name: str
    game: str                 # mw2, mw3, cod4, aw
    title: str                # CAMPAIGN or MULTIPLAYER: which of the app's two titles
    seconds: int              # the run's length (MW2_RUN_SECONDS)
    console: str              # MW2_CONSOLE
    inputs: str               # MW2_INPUT_SCRIPT up to play; the walk is added from `play_from`
    play_from: float          # seconds of the run from which the picture is judged as play
    what: str                 # a line for the report
    # Seconds of the run from which there is a fight on screen; None for a scenario that stays calm.
    combat_from: float = None
    options: dict = field(default_factory=dict)
    # Seconds of play (from the log's "in play at") after which the level is over by its own design
    # and what the screen shows is no longer judged; None for a level that lasts the run.
    over_after: float = None
    # Seconds the player stands still after every twelve of walking.
    rest: float = 0.0

    # An app that is already set up (Black Ops III builds its game code on the phone in minutes, from a disc
    # and map packs): the run neither installs nor removes it, and only sets the preferences that keep the
    # help and the touch controls out of the picture.
    prepared: bool = False
    # The display name of the content package a map is (the Giant is a pack's); without it on the phone the
    # scenario is skipped, not failed: the map is not in the game's menu.
    needs_pack: str = None
    # A level that loads when it loads (the zombies' maps take 53 to 105 s, by what the phone has already
    # compiled) and ends when the player goes down: its walk starts, and the picture is judged, from the
    # log's own "in play at" of the level, `level` counting those lines from 0 (the title's lobby is the
    # first). The walk is a live script (MW2_INPUT_LIVE), written once the level is in play; `inputs` are only
    # the menus before it. `level_skips` are its opening film's, `level_walk_from` the seconds after the
    # level's start at which the player stands in it, `combat_after` those after which zombies are on screen.
    level: int = None
    level_skips: str = "0:a,3:a"
    level_walk_from: float = 8.0
    combat_after: float = None
    # It rains on the map: a drop close to the camera is a bar of one frame (Thresholds.streak_wide).
    rain: bool = False
    # The map shows a frame of another view now and then, on the PC build as well (Thresholds.view_jump_share).
    view_jumps: bool = False
    # The menus a profile that has never been used asks for, added to `inputs` when the app has no profile of
    # its own yet (a fresh install): Black Ops III's multiplayer opens on Choose Specialist, a tutorial that
    # waits for RB, then for the left stick (to the right), then A (Unlock), A (Unlock and Equip).
    first_run: str = ""
    # Why the scenario cannot yet start what it names: it is skipped and says so, never run to a pass that
    # looked at a menu.
    blocked: str = None
    # Live menus (`menu_script`): `menu` up to the first run's menus, `later` after them, `first_run_delay` seconds
    # later when there is a first run.
    menu: str = ""
    later: str = ""
    first_run_delay: float = 0.0

    def judged_from(self, log):
        """The second of the run from which the picture is judged as play."""
        if self.level is None or log is None or len(log.plays_from) <= self.level:
            return self.play_from
        return log.plays_from[self.level]

    def combat_at(self, log):
        """The second of the run from which there is a fight on screen, or None."""
        if self.combat_after is None or log is None or len(log.plays_from) <= self.level:
            return self.combat_from
        return log.plays_from[self.level] + self.combat_after

    def live_script(self):
        """The line the walk of a level is, with times counted from the moment the level is in play."""
        fire = None if self.combat_after is None else self.level_walk_from + self.combat_after
        walking = walk(self.level_walk_from, self.seconds, fire)
        return f"{self.level_skips},{walking}" if self.level_skips else walking

    def over_at(self, log):
        """The second of the run from which nothing is judged, or None."""
        if self.over_after is None or log is None or log.in_play_at is None:
            return None
        return log.in_play_at + self.over_after

    def menu_script(self, fresh=False):
        """The menus that are written live once the title's first level (its lobby) is in play, or ''.

        Their times count from that moment, so a title that is slower or faster to its lobby does not move them.
        A fresh profile's first-run menus come between, and the rest of them later by `first_run_delay`."""
        if fresh and self.first_run:
            parts = (self.menu, self.first_run, shifted(self.later, self.first_run_delay))
        else:
            parts = (self.menu, self.later)
        return ",".join(part for part in parts if part)

    def input_script(self, fresh=False):
        inputs = self.inputs
        if self.level is not None:
            return inputs
        steps = walk(self.play_from, self.seconds - 2, self.combat_from, self.rest)
        return f"{inputs},{steps}" if inputs else steps

    def switches(self, dump_folder=None, dump_every=0, fresh=False):
        values = {
            "MW2_REPORT": "1", "MW2_REPORT_SECONDS": "1", "MW2_STUTTERS": "1",
            "MW2_RUN_SECONDS": str(self.seconds), "MW2_CONSOLE": self.console,
            "MW2_INPUT_SCRIPT": self.input_script(fresh),
        }
        if dump_folder and dump_every:
            values["MW2_DUMP_FRAMES"] = dump_folder
            values["MW2_DUMP_FRAME_EVERY"] = str(dump_every)
            values["MW2_DUMP_FRAMES_AFTER_SECONDS"] = str(int(self.play_from))
        values.update(self.options)
        return values


# Start five times over the first twenty seconds: the title screen, and the
# screens a first run puts before the menu. Then A as the level opens: a
# fresh install has no save device and the title asks before it goes on.
_TO_LEVEL = "8:start,11:start,14:start,17:start,20:start,50:a,55:a,60:a"
# The multiplayer's title screen, then A through the team and class menus of a match.
_INTO_MATCH = "18:start,50:a,54:a,58:a,62:a,66:a"
_LOCAL_MATCH = "30:set onlinegame 0;30.5:set systemlink 1;33:map "
# A match is empty for its first forty seconds of play and has six bots after.
_MATCH_PLAY = 70
_MATCH_FIGHT = 110
_BOTS_JOIN = f";{_MATCH_FIGHT - 4}:bots 6"

SUITE = [
    Scenario("mw2-campaign", "mw2", "CAMPAIGN", 150, "24:set ui_autoContinue 1;25:devmap trainer;65:god", _TO_LEVEL, 65,
             "Modern Warfare 2, S.S.D.D.: the camp in sunlight"),
    Scenario("mw2-bots", "mw2", "MULTIPLAYER", 170, "16:map mp_rust" + _BOTS_JOIN, _INTO_MATCH, _MATCH_PLAY,
             "Modern Warfare 2, Rust: empty, then six bots", combat_from=_MATCH_FIGHT),
    Scenario("mw3-campaign", "mw3", "CAMPAIGN", 170, "24:set ui_autoContinue 1;25:devmap sp_ny_manhattan;65:god", _TO_LEVEL,
             95, "Modern Warfare 3, Black Tuesday: the street fight", combat_from=95),
    # Modern Warfare 3's `map` opens a lobby and stops there: its match is started through the menus
    # (A on the title screen, the second entry, A on Start Game with the map chosen by its dvar).
    Scenario("mw3-bots", "mw3", "MULTIPLAYER", 170, "46:set ui_mapname mp_dome" + _BOTS_JOIN,
             "30:a,36:down,37:a,48:a,58:a,62:a,66:a", _MATCH_PLAY,
             "Modern Warfare 3, Dome: empty, then six bots", combat_from=_MATCH_FIGHT),
    # The first wave kills a player who only walks 38 to 57 seconds after play begins (`god` and
    # `notarget` do nothing in Special Ops, with `devmap` either), and the results screen then
    # stands still, which is not a frozen picture: the mission is judged for its first 35 seconds.
    Scenario("mw3-survival", "mw3", "CAMPAIGN", 100, "24:set specialops 1;25:map so_survival_mp_dome",
             _TO_LEVEL, 55, "Modern Warfare 3, Survival on Dome: the first wave", combat_from=55, over_after=35),
    Scenario("cod4-campaign", "cod4", "CAMPAIGN", 150, "25:devmap bog_b;65:god", _TO_LEVEL, 65,
             "Call of Duty 4, The Bog: the first visit that stalled", combat_from=65),
    Scenario("cod4-bots", "cod4", "MULTIPLAYER", 170, _LOCAL_MATCH + "mp_crash" + _BOTS_JOIN, _INTO_MATCH, _MATCH_PLAY,
             "Call of Duty 4, Crash: empty, then six bots", combat_from=_MATCH_FIGHT),
    Scenario("aw-campaign", "aw", "CAMPAIGN", 210, "24:set ui_autoContinue 1;25:devmap seoul;65:god", _TO_LEVEL, 65,
             "Advanced Warfare, Induction (Seoul): the drop and the street", combat_from=65),
    Scenario("aw-match", "aw", "MULTIPLAYER", 200, "45:set ui_mapname mp_prison",
             "20:down:0.07,22:down:0.07,24:a,38:down:0.07,40:a,54:a,100:a,106:a,112:a", 125,
             "Advanced Warfare, Riot in a private match, empty"),
    # The sun's shadows are off where a phone would not hold its rate with them (MW2_SHADOWS); here
    # they are on, on the map a tester saw them flicker on, and the player stands half the time.
    Scenario("aw-shadows", "aw", "MULTIPLAYER", 230, "45:set ui_mapname mp_solar",
             "20:down:0.07,22:down:0.07,24:a,38:down:0.07,40:a,54:a,100:a,106:a,112:a", 125,
             "Advanced Warfare, Solar in a private match, empty, the sun's shadows on", options={"MW2_SHADOWS": "1"},
             rest=12.0),
    # Semper Fi opens with two and a half minutes the player is tied up for (the briefing, the camp,
    # the rescue): the walk and the fight begin where the pad is given back.
    Scenario("waw-campaign", "waw", "CAMPAIGN", 240, "34:devmap mak;176:god",
             "8:start,12:a,16:start,20:start,24:start", 178,
             "World at War, Semper Fi: the village after the rescue", combat_from=178),
    Scenario("waw-zombies", "waw", "CAMPAIGN", 180, "34:devmap nazi_zombie_prototype;80:god",
             "8:start,12:a,16:start,20:start,24:start", 86,
             "World at War, Nazi Zombies, Nacht der Untoten: the first rounds", combat_from=86),
    Scenario("waw-bots", "waw", "MULTIPLAYER", 170, _LOCAL_MATCH + "mp_dome" + _BOTS_JOIN, _INTO_MATCH, _MATCH_PLAY,
             "World at War, Dome: empty, then six bots", combat_from=_MATCH_FIGHT),
    # Black Ops. The Start presses skip the game's opening movie, a minute long with sound, as a player
    # would: the times after them are counted from a start without it. Operation 40 opens on its
    # briefing and the bar, and the fight in the street follows: the A presses are the first run's
    # screens and the notice that saves overwrite.
    Scenario("bo1-campaign", "bo1", "CAMPAIGN", 190, "30:devmap cuba;100:god",
             "8:start,11:start,14:start,22:a,26:a,75:a,80:a", 110,
             "Black Ops, Operation 40: the bar and the street", combat_from=110),
    # Zombies start by the launcher's level, as the app's Zombies entry starts them; the title loads
    # the map by itself about twenty seconds in.
    Scenario("bo1-zombies", "bo1", "CAMPAIGN", 160, "68:god", "8:start,11:start,14:start", 72,
             "Black Ops, Kino der Toten: the lobby and the first rounds", combat_from=72,
             options={"MW2_CONTENT_LEVEL": "zombie_theater"}),
    # The title's own bots (Combat Training's) are in the match from its start: there is no calm part.
    # The multiplayer loads the match at once, with no movie before it.
    Scenario("bo1-bots", "bo1", "MULTIPLAYER", 200, "", "60:a,66:a,72:a,78:a,84:a,90:a,96:a,102:a,108:a,114:a", 125,
             "Black Ops, Nuketown: Team Deathmatch with six of the title's bots", combat_from=125,
             options={"MW2_BOTS": "6"}),
    # Call of Duty: Ghosts, as a player starts each part on a first run: Start on the title screen, then A
    # on Campaign, New Game, the save notice and Regular. Ghost Stories opens on its loading movie and
    # its story, and the player walks the hill with his brother and father from where the pad is given back.
    Scenario("ghosts-campaign", "ghosts", "CAMPAIGN", 300, "", "20:start,24:a,27:a,30:a,33:a", 180,
             "Ghosts, Ghost Stories: the hill after the story"),
    # The multiplayer opens on its menu: Local Play (the second entry), Join Game, Continue, Start Match
    # (the lobby's Friendly and Enemy Bots are 3 each, from MW2_BOTS as from the app's Bots entry), then
    # A on Auto-Assign and the class while the match loads. The bots are in the match from its start.
    Scenario("ghosts-bots", "ghosts", "MULTIPLAYER", 220, "",
             "20:down,22:a,26:a,30:a,34:a,64:a,68:a,72:a,76:a,80:a,84:a,88:a,92:a", 110,
             "Ghosts, Prison Break: Team Deathmatch with six of the title's bots", combat_from=110,
             options={"MW2_BOTS": "6"}),
    # Extinction is the multiplayer in another mode, named in the launch data the app's Extinction entry
    # gives (MainActivity.pickMode): the same menu and Local Play, Start Match on Point of Contact.
    Scenario("ghosts-extinction", "ghosts", "MULTIPLAYER", 220, "",
             "20:down,22:a,26:a,30:a,34:a,64:a,68:a,72:a,76:a,80:a,84:a,88:a,92:a", 110,
             "Ghosts, Extinction, Point of Contact: the town before the first drill", combat_from=110,
             options={"MW2_LAUNCH_DATA": "".join("%02x" % {3: 10, 905: 4, 981: 1}.get(at, 0) for at in range(1000))}),
    # Black Ops III is an app that is set up already (`--suffix` names it: its game code is built on the phone
    # from the disc and the map packs in minutes), run as it is. The zombies title is the app's MULTIPLAYER
    # entry and the multiplayer its CAMPAIGN. The menus are A through the lobby; a zombies map comes into play
    # at 53 s (what the phone has compiled) to 105 s (a fresh install) and a player who only walks goes down
    # about 40 s after the spawn, which ends the game (docs/visualqa.md), so the walk starts when the log says
    # the level is in play and the picture is judged from there to the player going down.
    Scenario("bo3-soe", "bo3", "MULTIPLAYER", 190, "", "20:a,28:a,36:a,46:a,56:a,66:a,76:a,86:a", 48,
             "Black Ops III, Shadows of Evil: the street to the player going down", prepared=True, level=1,
             combat_after=20, rain=True),
    # The Giant is a map pack's; its opening film is skipped by A.
    Scenario("bo3-giant", "bo3", "MULTIPLAYER", 190, "", "20:a,28:a,33:a,40:down,42:a,56:a,62:a,70:a,80:a,90:a", 48,
             "Black Ops III, The Giant: the mainframe to the player going down", prepared=True, level=1,
             combat_after=20, needs_pack="The Giant", view_jumps=True),
    # Black Ops III's multiplayer is online ("Public Match"); a match with bots is the local one: Play Local,
    # Multiplayer, Setup Game, Setup Bots (three a side, with the right arrow), Start Game, on Combine's Team
    # Deathmatch, which is its default. A fresh profile meets Choose Specialist at Multiplayer (`first_run`)
    # and everything after it comes 16 s later. The match is the log's second level and opens on Choose Class
    # (A takes the first class); the bots are in it from its start.
    Scenario("bo3-bots", "bo3", "CAMPAIGN", 200, "", "20:a,28:a", 100,
             "Black Ops III, Combine: Team Deathmatch, local, with three bots a side", prepared=True,
             level=2, level_skips="1:a,4:a", level_walk_from=8.0, combat_after=0,
             menu="2:down,3:down,4:down,8:a,15:a", first_run="19:rb,23:lx+:0.4,27:a,31:a", first_run_delay=16.0,
             later="22:down,27:a,34:down,35:down,36:down,40:a,45:right,46:right,47:right,50:down,51:right,"
                   "52:right,53:right,56:b,58:b,60:up,62:a"),
]


def named(name):
    for scenario in SUITE:
        if scenario.name == name:
            return scenario
    raise SystemExit(f"no scenario {name}: one of {', '.join(scenario.name for scenario in SUITE)}")
