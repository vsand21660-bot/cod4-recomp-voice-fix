// The graphics driver's variables a game folder's .env gives Turnip
// (settings::LoadDriverVariables, runtime/settings.cpp): FD_, TU_, IR3_ and
// MESA_ names only, quotes and blanks and comments dealt with, a variable the
// environment already has left alone, and none of the runtime's own MW2_
// switches or any other variable (LD_PRELOAD) taken from the file.
#include "settings.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    std::string Get(const char* name)
    {
        const char* value = std::getenv(name);
        return value ? value : "<unset>";
    }

    void Set(const char* name, const char* value)
    {
#ifdef _WIN32
        _putenv_s(name, value);
#else
        setenv(name, value, 1);
#endif
    }
}

int main()
{
    const auto file = std::filesystem::temp_directory_path() / "mw2_driver_variables_test.env";
    {
        std::ofstream out(file, std::ios::binary);
        out << "# a comment\r\n"
               "MW2_FPS_LIMIT=30\r\n"                               // a switch: not taken
               "  FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1  \r\n" // blanks round it, '=' inside
               "TU_DEBUG=\"noubwc,nolrz\"\n"                        // quoted
               "IR3_SHADER_DEBUG=\n"                                // empty: not set
               "MESA_VK_ABORT_ON_DEVICE_LOSS=1\n"
               "MESA_lower=1\n"                                     // not a variable name
               "LD_PRELOAD=/data/evil.so\n"                         // not a driver's
               "TU_AUTOTUNE_ALGO=bandwidth\n"                       // the environment has it
               "no equals sign\n"
               "=FD_NOTHING\n";
    }
    for (const char* name : { "MW2_FPS_LIMIT", "FD_DEV_FEATURES", "TU_DEBUG", "IR3_SHADER_DEBUG",
                              "MESA_VK_ABORT_ON_DEVICE_LOSS", "MESA_lower", "LD_PRELOAD" })
    {
#ifdef _WIN32
        _putenv_s(name, "");
#else
        unsetenv(name);
#endif
    }
    Set("TU_AUTOTUNE_ALGO", "prefer_sysmem");

    const std::string set = settings::LoadDriverVariables(file);

    Check(Get("FD_DEV_FEATURES") == "enable_tp_ubwc_flag_hint=1", "FD_DEV_FEATURES is the whole value after the first =, trimmed: " + Get("FD_DEV_FEATURES"));
    Check(Get("TU_DEBUG") == "noubwc,nolrz", "a quoted value is taken without its quotes: " + Get("TU_DEBUG"));
    Check(Get("MESA_VK_ABORT_ON_DEVICE_LOSS") == "1", "a MESA_ variable is taken");
    Check(Get("TU_AUTOTUNE_ALGO") == "prefer_sysmem", "a variable the environment has keeps its value: " + Get("TU_AUTOTUNE_ALGO"));
    Check(Get("MW2_FPS_LIMIT") != "30", "an MW2_ switch is not taken from this file");
    Check(Get("LD_PRELOAD") != "/data/evil.so", "LD_PRELOAD is not taken");
    Check(Get("MESA_lower") != "1", "a name that is not upper case is not taken");
    Check(std::string(Get("IR3_SHADER_DEBUG")).empty() || Get("IR3_SHADER_DEBUG") == "<unset>", "an empty value is not set");
    Check(set == "FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1 TU_DEBUG=noubwc,nolrz MESA_VK_ABORT_ON_DEVICE_LOSS=1",
          "the log line names what was set, in file order: " + set);

    // No file: nothing set, nothing said.
    Check(settings::LoadDriverVariables(file.string() + ".missing").empty(), "a missing file sets nothing");

    std::filesystem::remove(file);
    if (g_failures == 0) std::printf("driver variables: ok\n");
    return g_failures ? 1 : 0;
}
