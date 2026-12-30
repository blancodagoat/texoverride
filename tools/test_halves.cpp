// findHalves: which mods are only half installed. Build with tools\run_tests.bat.
#include "streaming/halves.h"
#include <cassert>
#include <cstdio>
#include <set>
#include <string>

typedef std::vector<std::string> Keys;

static std::vector<Half> run(const Keys& keys, const std::set<std::string>& game = {})
{
    return findHalves(keys, [&](const std::string& k) { return game.count(k) != 0; });
}

int main()
{
    // 1. a model with its texture beside it, any letter or ending
    assert(run({ "mp_f_freemode_01/uppr_013_r.ydd", "mp_f_freemode_01/uppr_diff_013_a_whi.ytd" }).empty());
    assert(run({ "caninesd/head_000_r.ydd", "caninesd/head_diff_000_c_odd.ytd" }).empty());
    assert(run({ "mp_m_freemode_01/p_head_012.ydd", "mp_m_freemode_01/p_head_diff_012_a.ytd" }).empty());
    // 2. the texture comes from the game or the server
    assert(run({ "mp_m_freemode_01/jbib_000_u.ydd" }, { "mp_m_freemode_01/jbib_diff_000_a_uni.ytd" }).empty());
    assert(run({ "mp_m_freemode_01/p_eyes_001.ydd" }, { "mp_m_freemode_01/p_eyes_diff_001_a.ytd" }).empty());
    // 3. no texture anywhere: another number, collection or component does not count
    auto h = run({ "mp_m_freemode_01/jbib_003_u.ydd", "mp_m_freemode_01/jbib_diff_004_a_uni.ytd",
                   "mp_f_freemode_01/jbib_diff_003_a_uni.ytd", "mp_m_freemode_01/uppr_diff_003_a_uni.ytd" });
    assert(h.size() == 1 && h[0].kind == Half::NoTexture);
    assert(h[0].have == "mp_m_freemode_01/jbib_003_u.ydd" && h[0].want == "mp_m_freemode_01/jbib_diff_003_a_uni.ytd");
    // 4. alternates of one model share a texture set, so it is reported once
    assert(run({ "mp_m_freemode_01/jbib_003_u.ydd", "mp_m_freemode_01/jbib_003_u_1.ydd" }).size() == 1);
    // 5. textures alone are a normal retexture
    assert(run({ "mp_m_freemode_01/jbib_diff_003_a_uni.ytd", "mp_fm_tat.ytd" }).empty());
    // 6. close-up models: only when the game has the partner and we do not
    h = run({ "sultan.yft", "sultan.ytd" }, { "sultan_hi.yft" });
    assert(h.size() == 1 && h[0].kind == Half::StockHi && h[0].want == "sultan_hi.yft");
    h = run({ "w_pi_pistol_hi.ydr" }, { "w_pi_pistol.ydr" });
    assert(h.size() == 1 && h[0].kind == Half::StockBase && h[0].want == "w_pi_pistol.ydr");
    assert(run({ "sultan.yft", "sultan_hi.yft" }, { "sultan.yft", "sultan_hi.yft" }).empty());
    assert(run({ "prop_beer_bottle.ydr" }).empty());
    // 7. animations, root animal models and odd names are left alone
    assert(run({ "a@b.ycd", "a_c_pug.ydd", "mp_m_freemode_01/custom.ydd", "_hi.yft" }).empty());
    // 8. the game could not be asked: no warning at all
    assert(findHalves({ "mp_f_freemode_01/uppr_013_r.ydd", "sultan.yft", "w_pi_pistol_hi.ydr" }, [](const std::string&) { return -1; }).empty());
    puts("halves: 8 groups passed");
    return 0;
}
