#pragma once
// What the player set in the launcher (launcher/settings.cpp) or wrote by
// hand, kept in the file .env as a line each of NAME=value. Any MW2_ switch
// can be there (docs/switches.md).
#include <filesystem>
#include <string>

namespace settings
{
    // Puts the file's switches in the environment, where the rest of the
    // runtime reads them. One already set there is left as it is, so a
    // switch given on the command line still decides. Called once, before
    // anything reads a switch. Returns what it set, for the log, with the
    // value of any *PASSWORD* switch hidden.
    std::string Load(const std::filesystem::path& file);

    // The graphics driver's own variables (Mesa's FD_DEV_FEATURES, TU_DEBUG,
    // IR3_SHADER_DEBUG, MESA_*) from a file of NAME=value lines, set the way
    // Load sets a switch and returning what it set. Only names that start
    // FD_, TU_, IR3_ or MESA_ are taken; the file's other lines are left
    // alone, as are blank values, comments (#) and a variable the
    // environment already has. The Android app reads the game folder's .env
    // with this: a player cannot start the process with variables of its own.
    std::string LoadDriverVariables(const std::filesystem::path& file);
}
