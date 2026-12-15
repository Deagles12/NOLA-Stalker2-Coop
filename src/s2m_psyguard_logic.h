#pragma once
// psyguard (#64) rules with no game calls, shared by s2m_damage.cpp and the offline test tests/damage/test_psyguard.cpp.
//
// Stock psy: a psy source (PsyVolumeComponent, PSYAnomaly sphere) puts a permanent DegenPsyPoints/PsyPoints effect on the
// player at begin overlap and takes it off at end overlap (PsyVolumeComponent::OnEndOverlap -> FUN_1468420f6(this, actor, 0)).
// PsyMechanics keeps the psy screen (PsySepia/PsyBlur, RemoveOnTransition=false), PsyNoSleep and the phantom spawner
// (ConditionalSpawnPSYPhantoms at >= 85) until the PsyPoints bar falls back to 0 (StopMechanicsValue 0.0).
// In co-op the end overlap can be missed (downed player moved/teleported, revived away from the field, volume streamed out:
// PsyVolumeComponent::vf_121 only drops its pending entries), so the field effect stays forever: the bar never falls, the
// screen and phantoms stay, psy blockers only slow it, and only a reload (reconnect) clears it.
// psyguard: outside every psy source for `hold` seconds while the bar does not fall -> the field effect is stale: take the
// field effects off (XRemoveEffectFromPlayer). A revive starts the bar from 0.
#include <cstddef>

namespace s2m::psyg
{
    // Field effects a psy volume/anomaly puts on the player (EffectPrototypes.cfg, Type DegenPsyPoints/PsyPoints, permanent,
    // applied while overlapping). Controller/Faust/quest one-shot effects are not listed: they end on their own.
    inline constexpr const wchar_t* kFieldFx[] = {
        L"PsyAnomalyIncreaseRegen",
        L"PsyFieldIncreaseRegenStrong",
        L"PsyFieldIncreaseRegenVeryStrong",
        L"AzimutRepeaterPsyIncreaseRegen",
        L"PsyBeaconPsyIncreaseRegen",
        L"PsyBeaconPsyIncreaseRegen_02",
        L"CommpactPsyEmmiterPsyIncreaseRegen",
        L"VolumePsyPointsAddPermanent_Player",
        L"VolumePsyPointsAddPermanentRedForest_Player",
        L"VolumePsyPointsAddPermanentLow_Player",
        L"VolumePsyPointsAddPermanentHigh_Player",
        L"VolumePsyPointsAddPermanentE05_MQ03_Player",
        L"CarNearKnyhyShopPsyPointsAddPermanent",
    };
    inline constexpr std::size_t kFieldFxN = sizeof(kFieldFx) / sizeof(kFieldFx[0]);

    struct Guard
    {
        double outAt = -1;   // when the player was last seen leaving every psy source (-1 = inside or no bar yet)
        double psyOut = 0;   // bar at that moment
        double clearAt = -1e9;
        int clears = 0;
        int streak = 0;      // Stale verdicts in a row with no fall in between: 2+ = the bar itself is stuck, reset it to 0
    };

    enum class Verdict
    {
        Inside,    // a psy source holds the player: stock
        Calm,      // outside and the bar falls or is empty: stock
        Waiting,   // outside, bar not falling yet for `hold` s
        Stale,     // outside for `hold` s and the bar did not fall: field effect left behind -> clear it
    };

    // One sample per second. `psy` < 0 = bar unreadable.
    inline Verdict step(Guard& g, double now, bool inside, double psy, double hold, double gap = 30.0)
    {
        if (inside || psy < 0)
        {
            g.outAt = -1;
            g.streak = 0;
            return Verdict::Inside;
        }
        if (psy <= 0.5)
        {
            g.outAt = -1;
            g.streak = 0;
            return Verdict::Calm;
        }
        if (g.outAt < 0 || psy < g.psyOut - 0.25)
        {
            // first sample outside, or the bar fell since: stock regeneration works, restart the window from here
            bool fell = g.outAt >= 0;
            g.outAt = now;
            g.psyOut = psy;
            if (fell) g.streak = 0;
            return fell ? Verdict::Calm : Verdict::Waiting;
        }
        if (now - g.outAt < hold) return Verdict::Waiting;
        if (now - g.clearAt < gap) return Verdict::Waiting;
        g.clearAt = now;
        g.clears++;
        g.streak++;
        g.outAt = now;
        g.psyOut = psy;
        return Verdict::Stale;
    }

    // Revive: the bar starts again from 0, so PsyMechanics stops (screen, no-sleep, phantoms) like after a reload.
    inline double revive_bar(double psy) { return psy > 0 ? 0.0 : psy; }
}
