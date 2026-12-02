#include "settings.h"

#include <cstdlib>
#include <fstream>

std::string settings::Load(const std::filesystem::path& path)
{
    std::string set;
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);)
    {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const size_t equals = line.find('=');
        // The runtime's own switches, not a way to set any variable at all.
        if (equals == std::string::npos || line.rfind("MW2_", 0) != 0) continue;
        const std::string name = line.substr(0, equals), value = line.substr(equals + 1);
        if (std::getenv(name.c_str())) continue;
#ifdef _WIN32
        _putenv_s(name.c_str(), value.c_str());
#else
        setenv(name.c_str(), value.c_str(), 0);
#endif
        // A password stays out of the log, which a bug report publishes.
        const bool secret = name.find("PASSWORD") != std::string::npos;
        set += (set.empty() ? "" : " ") + (secret ? name + "=(hidden)" : line);
    }
    return set;
}

std::string settings::LoadDriverVariables(const std::filesystem::path& path)
{
    std::string set;
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);)
    {
        const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
        while (!line.empty() && blank(line.back())) line.pop_back();
        size_t first = 0;
        while (first < line.size() && blank(line[first])) ++first;
        line.erase(0, first);
        const size_t equals = line.find('=');
        if (line.empty() || line[0] == '#' || equals == std::string::npos) continue;
        const std::string name = line.substr(0, equals);
        // A driver's own variables only: not a way to set any variable at all
        // (LD_PRELOAD and the like), and not the runtime's switches, which a
        // stray .env copied in from a PC build would otherwise set.
        bool wanted = false;
        for (const char* prefix : { "FD_", "TU_", "IR3_", "MESA_" })
            wanted = wanted || name.rfind(prefix, 0) == 0;
        for (char c : name)
            wanted = wanted && ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_');
        if (!wanted) continue;
        std::string value = line.substr(equals + 1);
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
            value = value.substr(1, value.size() - 2);
        if (value.empty() || std::getenv(name.c_str())) continue;
#ifdef _WIN32
        _putenv_s(name.c_str(), value.c_str());
#else
        setenv(name.c_str(), value.c_str(), 0);
#endif
        set += (set.empty() ? "" : " ") + name + "=" + value;
    }
    return set;
}
