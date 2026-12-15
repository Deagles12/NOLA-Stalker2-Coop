// dlgsub (#39): the host's conversation subtitles go to the joiners. Pure rules from src/s2m_dlgsub_logic.h.
#include <cstdio>
#include <string>
#include "s2m_dlgsub_logic.h"

static int g_ok = 0, g_fail = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static void t_hex()
{
    std::string s = "Sidorovich: \xd0\x9f\xd1\x80\xd0\xb8\xd0\xb2\xd0\xb5\xd1\x82, a,b #X:1 \x01";
    auto h = dlgsub::hex(s);
    CHECK(h.find_first_not_of("0123456789abcdef") == std::string::npos, "hex has only hex digits (no ',' '#' ':' to break the tag)");
    auto b = dlgsub::unhex(h);
    CHECK(b && *b == s, "round trip keeps UTF-8 and punctuation");
    CHECK(!dlgsub::unhex("abc"), "odd length refused");
    CHECK(!dlgsub::unhex("zz"), "non-hex refused");
    CHECK(dlgsub::unhex("") && dlgsub::unhex("")->empty(), "empty is empty");
}

static void t_clip()
{
    std::string cyr = "\xd0\x9f\xd0\x9f\xd0\x9f";  // 3 letters, 6 bytes
    CHECK(dlgsub::clip(cyr, 5) == "\xd0\x9f\xd0\x9f", "never cuts a UTF-8 letter in half");
    CHECK(dlgsub::clip("abc", 10) == "abc", "short text untouched");
    CHECK(dlgsub::cps(cyr) == 3, "code points counted, not bytes");
}

static void t_dur()
{
    CHECK(dlgsub::dur_for(0) == dlgsub::kMinDur, "short line: minimum time");
    CHECK(dlgsub::dur_for(10000) == dlgsub::kMaxDur, "long line: capped");
    double mid = dlgsub::dur_for(100);
    CHECK(mid > dlgsub::kMinDur && mid < dlgsub::kMaxDur, "a 100 letter line reads for %.1f s", mid);
}

static void t_tag()
{
    dlgsub::Line l;
    l.seq = 7;
    l.dur10 = 45;
    l.speaker = "Sidorovich";
    l.text = "Go to the Lesser Zone, stalker.";
    std::string full = dlgsub::out(l, 0.2);
    auto p = dlgsub::parse(full);
    CHECK(p && p->full && p->seq == 7 && p->dur10 == 45 && p->speaker == l.speaker && p->text == l.text, "fresh line carries speaker and text: %s", full.c_str());
    std::string sh = dlgsub::out(l, 2.0);
    CHECK(sh == "7,45", "after the first second only seq,dur rides (snapshot stays small): %s", sh.c_str());
    auto ps = dlgsub::parse(sh);
    CHECK(ps && !ps->full && ps->seq == 7, "short form parses, no text");
    CHECK(dlgsub::out(l, 4.6).empty(), "line over: no tag");
    dlgsub::Line none;
    CHECK(dlgsub::out(none, 0).empty(), "nothing said yet: no tag");
    CHECK(!dlgsub::parse("") && !dlgsub::parse("x,1") && !dlgsub::parse("1,") && !dlgsub::parse("0,10") && !dlgsub::parse("1,10,zz,00") && !dlgsub::parse("1,10,00"),
          "broken tags refused");
}

static void t_host_gate()
{
    CHECK(dlgsub::host_send(true, true, true, false), "host in a dialog window: send");
    CHECK(dlgsub::host_send(true, true, false, true), "host in a cutscene: send");
    CHECK(!dlgsub::host_send(true, true, false, false), "ambient bark near the host: stays local");
    CHECK(!dlgsub::host_send(true, false, true, false), "a joiner never sends");
    CHECK(!dlgsub::host_send(false, true, true, false), "dlgsub=0: nothing");
}

static void t_conv()
{
    const uint64_t khors = 0x1000, peregrino = 0x2000;
    dlgsub::Conv c;
    CHECK(!dlgsub::conv_track(c, 0, false, khors), "host only aims at an NPC with a talk prompt: no conversation (emission barks stay local)");
    CHECK(dlgsub::conv_track(c, 1, true, khors), "dialog window on screen: conversation");
    CHECK(c.npc == khors, "the conversation partner is the interacted NPC when the window shows");
    CHECK(dlgsub::conv_track(c, 5, false, khors), "window hidden while the NPC answers, same NPC interacted: still a conversation");
    CHECK(!dlgsub::conv_track(c, 5 + dlgsub::kConvGap, false, khors), "no window for kConvGap s (dialog left, host still aiming at the NPC): over");
    CHECK(c.npc == 0, "the partner is forgotten once over");
    CHECK(!dlgsub::conv_track(c, 30, false, khors), "aiming again after it ended: no conversation");
    dlgsub::Conv d;
    dlgsub::conv_track(d, 0, true, khors);
    CHECK(!dlgsub::conv_track(d, 1, false, peregrino), "another NPC under the crosshair: not the conversation");
    CHECK(!dlgsub::conv_track(d, 2, false, khors), "and it stays over when the crosshair comes back");
    dlgsub::Conv e;
    CHECK(dlgsub::conv_track(e, 0, true, 0), "window on screen with no interacted actor (cutscene dialog): conversation");
    CHECK(!dlgsub::conv_track(e, 1, false, 0), "window gone, nobody interacted: over");
}

static void t_client()
{
    dlgsub::Line l;
    l.seq = 3;
    l.dur10 = 30;
    l.full = true;
    l.text = "Hey";
    double r = dlgsub::kDefRange;
    using S = dlgsub::Show;
    CHECK(dlgsub::client_show(true, l, 2, 100.0 * 100.0, r, false, false) == S::yes, "new line 1 m from the host: shown");
    CHECK(dlgsub::client_show(true, l, 3, 0, r, false, false) == S::old, "same seq again (every snapshot): shown once");
    CHECK(dlgsub::client_show(true, l, 2, (r + 1) * (r + 1), r, false, false) == S::distant, "beyond the bark range: not shown");
    CHECK(dlgsub::client_show(true, l, 2, 1e12, 0, false, false) == S::yes, "range 0 = everywhere");
    CHECK(dlgsub::client_show(true, l, 2, 0, r, true, false) == S::own_dialog, "joiner in a dialog of his own: not over it");
    CHECK(dlgsub::client_show(true, l, 2, 0, r, false, true) == S::own_cine, "joiner in a cutscene of his own (#115/#116 scene copy): not over it");
    CHECK(dlgsub::client_show(false, l, 2, 0, r, false, false) == S::off, "dlgsub=0: nothing");
    CHECK(dlgsub::client_show(true, l, 2, 0, r, false, false, true) == S::own_menu,
          "joiner in an upgrade/trade menu: the subtitle start would close it back to the dialog (#62 live): not shown");
    CHECK(dlgsub::client_show(true, l, 2, 0, r, false, false, false) == S::yes, "no menu open: shown");
    CHECK(std::string(dlgsub::show_name(S::own_menu)).find("menu") != std::string::npos, "own_menu has a log name");
    dlgsub::Line sh = l;
    sh.full = false;
    sh.text.clear();
    CHECK(dlgsub::client_show(true, sh, 2, 0, r, false, false) == S::empty, "joined mid-line (short form): nothing to show");
}

int main()
{
    t_hex();
    t_clip();
    t_dur();
    t_tag();
    t_host_gate();
    t_conv();
    t_client();
    std::printf("test_dlgsub: %d ok, %d failed\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
