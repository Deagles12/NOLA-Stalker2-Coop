// Offline test of the psyguard rules (#64): src/s2m_psyguard_logic.h
#include "s2m_psyguard_logic.h"
#include <cstdio>
#include <cwchar>

static int g_fail = 0;
#define CHECK(c)                                                         \
    do                                                                   \
    {                                                                    \
        if (!(c)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } \
    } while (0)

using s2m::psyg::Guard;
using s2m::psyg::Verdict;
using s2m::psyg::step;

static Verdict run(Guard& g, double t0, double t1, bool inside, double psy0, double dpsy, double hold, Verdict* first_stale_at = nullptr, double* when = nullptr)
{
    Verdict last = Verdict::Calm;
    double psy = psy0;
    for (double t = t0; t <= t1 + 1e-9; t += 1.0)
    {
        last = step(g, t, inside, psy, hold);
        if (last == Verdict::Stale && when && *when < 0) *when = t;
        psy += dpsy;
        if (psy < 0) psy = 0;
    }
    (void)first_stale_at;
    return last;
}

int main()
{
    // inside a psy field: never touched, whatever the bar does
    {
        Guard g;
        double when = -1;
        run(g, 0, 60, true, 10, 2.22, 8, nullptr, &when);
        CHECK(when < 0);
        CHECK(g.clears == 0);
    }
    // stock: left the field, the bar falls (DegenPsyPoints 1.0/s): calm, never stale
    {
        Guard g;
        double when = -1;
        run(g, 0, 60, false, 90, -1.0, 8, nullptr, &when);
        CHECK(when < 0);
        CHECK(g.clears == 0);
    }
    // #64: outside every source but the bar keeps rising (field effect left on the player): stale after `hold` s
    {
        Guard g;
        double when = -1;
        run(g, 100, 140, false, 70, 1.2, 8, nullptr, &when);
        CHECK(when >= 108 && when <= 109);
        CHECK(g.clears == 2);  // 108 and 138: once per 30 s gap
        CHECK(g.streak == 2);  // never fell in between: the caller resets the bar on the second one
    }
    // bar stuck flat (psy blocker cancels the left-behind add): still stale
    {
        Guard g;
        double when = -1;
        run(g, 0, 20, false, 88, 0, 8, nullptr, &when);
        CHECK(when >= 8 && when <= 9);
        CHECK(g.streak == 1);
    }
    // cleared once, then the bar falls: streak goes back to 0 (no bar reset)
    {
        Guard g;
        double when = -1;
        run(g, 0, 10, false, 88, 0, 8, nullptr, &when);
        CHECK(g.streak == 1);
        run(g, 11, 40, false, 88, -1.0, 8);
        CHECK(g.streak == 0);
        CHECK(g.clears == 1);
    }
    // empty bar or unreadable bar: nothing to do
    {
        Guard g;
        double when = -1;
        run(g, 0, 30, false, 0, 0, 8, nullptr, &when);
        CHECK(when < 0);
        Guard h;
        when = -1;
        run(h, 0, 30, false, -1, 0, 8, nullptr, &when);
        CHECK(when < 0);
    }
    // walking back into the field restarts the window
    {
        Guard g;
        for (double t = 0; t < 6; t += 1) step(g, t, false, 50, 8);
        CHECK(step(g, 6, true, 50, 8) == Verdict::Inside);
        CHECK(step(g, 7, false, 52, 8) == Verdict::Waiting);
        CHECK(step(g, 14, false, 53, 8) == Verdict::Waiting);
        CHECK(step(g, 15, false, 53, 8) == Verdict::Stale);
    }
    // revive starts the bar from 0
    CHECK(s2m::psyg::revive_bar(85.1) == 0.0);
    CHECK(s2m::psyg::revive_bar(0) == 0.0);
    CHECK(s2m::psyg::revive_bar(-1) == -1);
    // the removal list holds only field (volume/anomaly/emitter) effects, never the controller or quest one-shots
    {
        bool aura = false, anomaly = false, volume = false;
        for (const wchar_t* s : s2m::psyg::kFieldFx)
        {
            if (std::wcsstr(s, L"Controller") || std::wcsstr(s, L"Faust")) aura = true;
            if (!std::wcscmp(s, L"PsyAnomalyIncreaseRegen")) anomaly = true;
            if (!std::wcscmp(s, L"VolumePsyPointsAddPermanent_Player")) volume = true;
        }
        CHECK(!aura);
        CHECK(anomaly);
        CHECK(volume);
    }
    std::printf("%s test_psyguard (%d failures)\n", g_fail ? "FAIL" : "OK", g_fail);
    return g_fail ? 1 : 0;
}
