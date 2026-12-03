#pragma once
// The name each of a player's downloadable-content packages is listed to the
// title under (content.cpp, docs/dlc.md).
//
// The title lists packages as XCONTENT_DATA records, whose file name is 42
// bytes with its end, and mounts one by giving that name back. A console names
// each package by a hash of 40 to 42 letters and digits, so on a console the
// name says everything. A package the player copied may carry any name: the
// copy a download site hands out is "<site's title>-4156091D-00000002-<hash>",
// and its hash is at its end, past what 41 characters keep. Cut at 41, two
// packs of one site began the same, were one name, and the second was dropped
// from the list without a word: the app's Add DLC listed both and found both
// Compatibility Packs, the log had one `content: mounted dlc1:` and no `dlc2:`,
// and the title said that required content was added to its downloads (C0240).
//
// So the name is the file's, cut to what the record holds, and where that is
// another's already the end of it is a number instead. Only a file of the same
// name, which is the same package found again (the dlc folder is looked in
// from the game folder and from the disc's), is not listed twice. No guest and
// no file is touched here (tests/content_names_test.cpp).
#include <cstddef>
#include <string>
#include <vector>

namespace kernel::content
{
    // What an XCONTENT_DATA file name holds before its end.
    constexpr size_t kNameMax = 41;

    // The name goes on the host filesystem when the title gives it back, so
    // it may only be a name.
    inline std::string SafeName(const std::string& in)
    {
        std::string out;
        for (const char c : in)
        {
            const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                            c == '_' || c == '-' || c == '.';
            out += ok ? c : '_';
        }
        while (!out.empty() && out.front() == '.') out.erase(out.begin());
        return out;
    }

    class Names
    {
    public:
        // The name to list the package in the file `host` under: SafeName's,
        // cut to kNameMax and, where another package has that, numbered
        // ("-2" and so on, from the end). "" when a file of that name is
        // listed already. `renamed` says it was numbered, for the log.
        std::string Take(const std::string& host, bool* renamed = nullptr)
        {
            if (renamed) *renamed = false;
            for (const std::string& seen : hosts_)
                if (seen == host) return {};
            hosts_.push_back(host);

            std::string base = SafeName(host);
            if (base.empty()) base = "package";
            const std::string cut = base.substr(0, kNameMax);
            std::string name = cut;
            for (size_t number = 2; Listed(name); number++)
            {
                const std::string suffix = "-" + std::to_string(number);
                name = base.substr(0, kNameMax - suffix.size()) + suffix;
            }
            if (renamed) *renamed = name != cut;
            names_.push_back(name);
            return name;
        }

    private:
        bool Listed(const std::string& name) const
        {
            for (const std::string& other : names_)
                if (other == name) return true;
            return false;
        }

        std::vector<std::string> hosts_, names_;
    };
}
