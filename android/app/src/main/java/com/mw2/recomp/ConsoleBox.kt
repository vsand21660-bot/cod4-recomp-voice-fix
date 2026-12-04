package com.mw2.recomp

/**
 * What the Console box (GameActivity.showConsoleDialog, "[CMD]" in the
 * performance card) offers in a title: only the entries that title's
 * executable has a command or a dvar for. The box used to give every title
 * the same eight; Black Ops III and Advanced Warfare ignored God mode and
 * All weapons (eight players asked why "the cmd commands don't work",
 * Discord C0301 and others). What each title has is in docs/android.md, "The
 * Console box"; it was read from the titles' executables, not guessed.
 *
 * Only a hidden entry changes: a player can still type any command into the
 * box, and the entries that stay do what they did.
 */
internal object ConsoleBox {
    /** The titles by what their executables register, not by the app's flavour (Ghosts is Advanced Warfare's engine and is not the same here). */
    enum class Game { MW2, MW3, COD4, AW, GHOSTS, BO3, WAW, BO1 }

    enum class Chip(val command: String, val label: Int) {
        FOV_WIDE("cg_fov 85", R.string.console_fov_wide),
        FOV_DEFAULT("cg_fov 65", R.string.console_fov_default),
        SHOW_FPS("cg_drawFPS 1", R.string.console_show_fps),
        GOD("god", R.string.console_god),
        ALL_WEAPONS("give all", R.string.console_all_weapons),
        FLY("ufo", R.string.console_ufo),
        FULL_BRIGHT("r_fullbright 1", R.string.console_full_bright),
        HIDE_GUN("cg_drawGun 0", R.string.console_hide_gun),
    }

    /**
     * `god`, `give` and `ufo`: commands the executable has a handler for.
     * Modern Warfare 3's, Advanced Warfare's and Ghosts' executables have
     * none: the names are in no string of any of the three. Black Ops III
     * registers `god` and `demigod` on the client alone, which forward it to
     * a server that has no handler (BO3-BRINGUP.md: `god` changes nothing).
     * Modern Warfare 2's multiplayer is the same: the client forwards it and
     * the server's table is not in that executable. Call of Duty 4, World at
     * War and Black Ops have it in the multiplayer as in the campaign.
     */
    private fun hasCheatCommands(game: Game, multiplayer: Boolean): Boolean = when (game) {
        Game.MW2 -> !multiplayer
        Game.COD4, Game.WAW, Game.BO1 -> true
        Game.MW3, Game.AW, Game.GHOSTS, Game.BO3 -> false
    }

    /** `r_fullbright`: a dvar of the older engines and of Modern Warfare 3. Advanced Warfare's and Ghosts' executables do not register it (nor `r_lightmap`, which is the same kind); Black Ops III's dvar names are hashed, so nothing was read there and the entry stays. */
    private fun hasFullBright(game: Game): Boolean = game != Game.AW && game != Game.GHOSTS

    fun chips(game: Game, multiplayer: Boolean): List<Chip> = Chip.entries.filter { chip ->
        when (chip) {
            Chip.GOD, Chip.ALL_WEAPONS, Chip.FLY -> hasCheatCommands(game, multiplayer)
            Chip.FULL_BRIGHT -> hasFullBright(game)
            else -> true
        }
    }

    /** The box's example line: the one that names `god` and `give all` only where those are entries. */
    fun hint(game: Game, multiplayer: Boolean): Int =
        if (hasCheatCommands(game, multiplayer)) R.string.console_hint else R.string.console_hint_no_cheats

    /** This app's title. */
    fun game(): Game = when {
        Title.isBo3 -> Game.BO3
        Title.isMw3 -> Game.MW3
        Title.isCod4 -> Game.COD4
        Title.isWaw -> Game.WAW
        Title.isBo1 -> Game.BO1
        Title.isGhosts -> Game.GHOSTS
        Title.isAw -> Game.AW
        else -> Game.MW2
    }
}
