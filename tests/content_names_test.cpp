// The names a player's downloadable-content packages are listed to the title
// under (runtime/kernel/content_names.h). Names only: the packages are named
// as the cases that showed the fault named them, and no game file is read.
#include "runtime/kernel/content_names.h"
#ifdef NDEBUG
#undef NDEBUG
#endif

#include <cassert>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using kernel::content::Names;
using kernel::content::SafeName;
using kernel::content::kNameMax;

namespace
{
    // The rule before the fix, as content.cpp had it: the file's name made
    // safe, cut to what the title's record holds, and a name already listed
    // is not listed again.
    std::vector<std::string> BeforeTheFix(const std::vector<std::string>& files)
    {
        std::vector<std::string> listed;
        for (const std::string& file : files)
        {
            const std::string name = SafeName(file).substr(0, kNameMax);
            bool seen = false;
            for (const std::string& other : listed) seen = seen || other == name;
            if (!seen && !name.empty()) listed.push_back(name);
        }
        return listed;
    }

    std::vector<std::string> Listed(const std::vector<std::string>& files, std::vector<bool>* renamed = nullptr)
    {
        Names names;
        std::vector<std::string> listed;
        for (const std::string& file : files)
        {
            bool numbered = false;
            const std::string name = names.Take(file, &numbered);
            if (name.empty()) continue;
            listed.push_back(name);
            if (renamed) renamed->push_back(numbered);
        }
        return listed;
    }
}

int main()
{
    // ---- a console's own names: unchanged ------------------------------------
    {
        // Compatibility Pack 2 and 1 of a console, 42 characters each (C0138).
        const std::vector<std::string> console = {
            "4FD64D1A99FF002F54CEE0FE922808E1D2D21A5341", "A92CACF8DF6D9DB1C32970035A6B8B63B09C2F1641" };
        std::vector<bool> renamed;
        const auto listed = Listed(console, &renamed);
        assert(listed.size() == 2 && listed == BeforeTheFix(console));
        assert(listed[0] == "4FD64D1A99FF002F54CEE0FE922808E1D2D21A534" && listed[1].size() == kNameMax);
        assert(!renamed[0] && !renamed[1]);
    }

    // ---- C0240: both packs under a long prefix --------------------------------
    {
        const std::string prefix = "Call of Duty - Black Ops 3 - apkvision.org-4156091D-00000002-";
        const std::vector<std::string> player = {
            prefix + "4FD64D1A99FF002F54CEE0FE922808E1D2D21A5341",   // Compatibility Pack 2
            prefix + "A92CACF8DF6D9DB1C32970035A6B8B63B09C2F1641",   // Compatibility Pack 1
            prefix + "2CCE693B22906AC3DC61772C3A0CABCCD1DA0C8F41",
        };
        // The fault: one name for all, so the title was given the first only.
        assert(BeforeTheFix(player).size() == 1);

        std::vector<bool> renamed;
        const auto listed = Listed(player, &renamed);
        assert(listed.size() == 3);
        assert(std::set<std::string>(listed.begin(), listed.end()).size() == 3);
        for (const std::string& name : listed) assert(name.size() <= kNameMax);
        // The first keeps its cut name; the others are numbered at their ends.
        assert(listed[0] == "Call_of_Duty_-_Black_Ops_3_-_apkvision.or" && !renamed[0]);
        assert(listed[1] == "Call_of_Duty_-_Black_Ops_3_-_apkvision.-2" && renamed[1]);
        assert(listed[2] == "Call_of_Duty_-_Black_Ops_3_-_apkvision.-3" && renamed[2]);
        // What the title gives back is found again as it is: it is made safe
        // once more (XamContentCreateEx) and must be the same.
        for (const std::string& name : listed) assert(SafeName(name) == name);
    }

    // ---- the same file found twice is one package ------------------------------
    {
        // The dlc folder beside the game and the one beside the disc are the
        // same folder on a phone.
        const std::string a = "Call of Duty - Black Ops 3 - apkvision.org-4156091D-00000002-AAAA";
        const std::string b = "Call of Duty - Black Ops 3 - apkvision.org-4156091D-00000002-BBBB";
        assert(Listed({ a, b, a, b }).size() == 2);
    }

    // ---- names that are one name once made safe, and ones that are nothing -----
    {
        const auto listed = Listed({ "pack one", "pack_one", "pack-one", "...", "." });
        assert(listed.size() == 5);
        assert(std::set<std::string>(listed.begin(), listed.end()).size() == 5);
        assert(listed[0] == "pack_one" && listed[1] == "pack_one-2" && listed[2] == "pack-one");
        assert(listed[3] == "package" && listed[4] == "package-2");
    }

    // ---- a short name numbered stays within the record ---------------------------
    {
        const std::string forty(kNameMax, 'x');
        const auto listed = Listed({ forty + "1", forty + "2" });
        assert(listed.size() == 2 && listed[0] == forty && listed[1] == forty.substr(0, kNameMax - 2) + "-2");
        // A number past nine still fits.
        std::vector<std::string> many;
        for (int i = 0; i < 12; i++) many.push_back(forty + std::to_string(i));
        const auto all = Listed(many);
        assert(all.size() == 12 && std::set<std::string>(all.begin(), all.end()).size() == 12);
        for (const std::string& name : all) assert(name.size() <= kNameMax);
    }

    std::printf("content_names_test: ok\n");
    return 0;
}
