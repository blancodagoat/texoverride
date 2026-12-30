#include "streaming/halves.h"
#include "streaming/gate.h"
#include "core/utils.h"
#include <cctype>
#include <set>

// "coll/uppr_013_r.ydd" -> "coll/uppr_diff_013_", "coll/p_head_012.ydd" -> "coll/p_head_diff_012_".
// Empty for anything that is not a numbered clothing model.
static std::string texturePrefix(const std::string& key)
{
    size_t slash = key.find('/');
    if (slash == std::string::npos || !hasExt(key, ".ydd")) return "";
    std::string file = key.substr(slash + 1);
    if (!isPedComponentFile(file) || file.find("_diff_") != std::string::npos) return "";
    size_t at = 0;
    while (at < file.size() && !isdigit((unsigned char)file[at])) ++at;
    return key.substr(0, slash + 1) + file.substr(0, at) + "diff_" + file.substr(at, 3) + "_";
}

// Checked against every ped collection in the game: all 9,236 texture sets include letter a, and
// only 4 of 7,637 freemode models have no texture set beside them. The first eight endings are all
// the game uses; the rest are ones packs are known to use.
static bool gameHasTexture(const std::string& prefix, const std::function<int(const std::string&)>& gameHas)
{
    static const char* kEnds[] = { "_uni", "_whi", "", "_bla", "_lat", "_chi", "_ara", "_pak",
                                   "_bal", "_jam", "_kor", "_ita" };
    for (const char* e : kEnds)
        if (gameHas(prefix + "a" + e + ".ytd")) return true;
    return false;
}

std::vector<Half> findHalves(const std::vector<std::string>& keys,
                             const std::function<int(const std::string&)>& gameHas)
{
    std::vector<Half> out;
    const std::set<std::string> mine(keys.begin(), keys.end());
    std::set<std::string> asked;   // uppr_000_u and uppr_000_u_1 share one texture set
    for (const std::string& key : mine) {
        std::string prefix = texturePrefix(key);
        if (!prefix.empty()) {
            if (!asked.insert(prefix).second) continue;
            auto it = mine.lower_bound(prefix);
            if (it != mine.end() && it->compare(0, prefix.size(), prefix) == 0) continue;
            if (!gameHasTexture(prefix, gameHas)) out.push_back({ Half::NoTexture, key, prefix + "a_uni.ytd" });
            continue;
        }
        // Vehicles, weapons and props: name.yft is drawn from a distance, name_hi.yft up close.
        // Only a problem when the game has the partner and we do not; most props have no _hi.
        if (key.find('/') != std::string::npos || (!hasExt(key, ".yft") && !hasExt(key, ".ydr"))) continue;
        const std::string stem = key.substr(0, key.size() - 4), ext = key.substr(key.size() - 4);
        const bool hi = stem.size() > 3 && stem.compare(stem.size() - 3, 3, "_hi") == 0;
        const std::string partner = hi ? stem.substr(0, stem.size() - 3) + ext : stem + "_hi" + ext;
        if (!mine.count(partner) && gameHas(partner) == 1)
            out.push_back({ hi ? Half::StockBase : Half::StockHi, key, partner });
    }
    return out;
}
