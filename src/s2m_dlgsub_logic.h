#pragma once
// dlgsub (#39): the subtitles of the host's conversations (dialog with an NPC, job / quest talk, cutscene lines) are
// shown on the joiners the way the game shows ambient NPC subtitles. Pure rules here; the hook and the calls are in
// s2m_dlgsub.cpp.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace dlgsub
{
    constexpr size_t kMaxText = 240;     // bytes of UTF-8 text kept per line (the tag rides in every snapshot)
    constexpr size_t kMaxSpeaker = 48;
    constexpr double kFullFor = 1.0;     // s the full line rides in the snapshots; then only "seq,dur" until it ends
    constexpr double kMinDur = 2.5, kMaxDur = 10.0, kPerChar = 0.06, kBaseDur = 1.0;
    constexpr double kDefRange = 3000;   // cm from the host where a joiner still gets the line (ambient bark range)

    inline std::string hex(std::string_view s)
    {
        static const char* d = "0123456789abcdef";
        std::string o;
        o.reserve(s.size() * 2);
        for (unsigned char c : s) { o += d[c >> 4]; o += d[c & 15]; }
        return o;
    }

    inline std::optional<std::string> unhex(std::string_view h)
    {
        if (h.size() % 2) return std::nullopt;
        auto v = [](char c) -> int { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        std::string o;
        o.reserve(h.size() / 2);
        for (size_t i = 0; i < h.size(); i += 2)
        {
            int a = v(h[i]), b = v(h[i + 1]);
            if (a < 0 || b < 0) return std::nullopt;
            o += (char)((a << 4) | b);
        }
        return o;
    }

    // cut at n bytes without splitting a UTF-8 sequence
    inline std::string clip(std::string s, size_t n)
    {
        if (s.size() <= n) return s;
        size_t k = n;
        while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) --k;
        s.resize(k);
        return s;
    }

    // how long a line stays on a joiner's screen: the host's line has no length in the call, so it comes from the text
    inline double dur_for(size_t chars)
    {
        double d = kBaseDur + kPerChar * (double)chars;
        return d < kMinDur ? kMinDur : d > kMaxDur ? kMaxDur : d;
    }

    // UTF-8 code points (for the duration: Cyrillic is 2 bytes a letter)
    inline size_t cps(std::string_view s)
    {
        size_t n = 0;
        for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
        return n;
    }

    // host: a subtitle the game shows here goes to the joiners only while the host is in a conversation (dialog window
    // on screen) or a cutscene; ambient barks stay local (each joiner's own copies bark by themselves)
    inline bool host_send(bool on, bool host, bool inDialog, bool inCine) { return on && host && (inDialog || inCine); }

    // host: GetInteractedActor is also the NPC under the crosshair with a talk prompt, not only a conversation partner
    // (live 2026-12-14: the host aiming at Khors sent Peregrino's emission barks to the joiner as conversation lines).
    // A conversation starts when the dialog window is on screen (its NPC is the interacted actor then) and goes on while
    // that same NPC stays the interacted actor, at most kConvGap s after the window was last seen (the window hides while
    // the NPC speaks its answer).
    constexpr double kConvGap = 20.0;
    struct Conv
    {
        uint64_t npc = 0;
        double seen = -1e9;
    };
    inline bool conv_track(Conv& c, double now, bool dlgOnScreen, uint64_t interacted)
    {
        if (dlgOnScreen)
        {
            if (interacted) c.npc = interacted;
            c.seen = now;
            return true;
        }
        if (c.npc && interacted == c.npc && now - c.seen < kConvGap) return true;
        c.npc = 0;
        return false;
    }

    struct Line
    {
        int64_t seq = 0;
        int dur10 = 0;  // tenths of a second
        bool full = false;
        std::string speaker, text;
    };

    // tag payload: "seq,dur10,hex(speaker),hex(text)" while the line is fresh, "seq,dur10" after kFullFor
    inline std::string out(const Line& l, double age)
    {
        if (l.seq <= 0) return "";
        double dur = l.dur10 / 10.0;
        if (age < 0 || age >= dur) return "";
        std::string s = std::to_string(l.seq) + "," + std::to_string(l.dur10);
        if (age < kFullFor) s += "," + hex(l.speaker) + "," + hex(l.text);
        return s;
    }

    inline std::optional<Line> parse(std::string_view v)
    {
        Line l;
        size_t a = v.find(',');
        if (a == std::string_view::npos || a == 0) return std::nullopt;
        int64_t seq = 0;
        for (size_t i = 0; i < a; ++i)
        {
            if (v[i] < '0' || v[i] > '9') return std::nullopt;
            seq = seq * 10 + (v[i] - '0');
            if (seq > (int64_t)1e15) return std::nullopt;
        }
        l.seq = seq;
        size_t b = v.find(',', a + 1);
        std::string_view ds = v.substr(a + 1, b == std::string_view::npos ? std::string_view::npos : b - a - 1);
        if (ds.empty() || ds.size() > 4) return std::nullopt;
        int d = 0;
        for (char c : ds)
        {
            if (c < '0' || c > '9') return std::nullopt;
            d = d * 10 + (c - '0');
        }
        l.dur10 = d;
        if (b == std::string_view::npos) return seq > 0 ? std::optional<Line>(l) : std::nullopt;
        size_t c = v.find(',', b + 1);
        if (c == std::string_view::npos) return std::nullopt;
        auto sp = unhex(v.substr(b + 1, c - b - 1));
        auto tx = unhex(v.substr(c + 1));
        if (!sp || !tx) return std::nullopt;
        l.speaker = std::move(*sp);
        l.text = std::move(*tx);
        l.full = true;
        return seq > 0 ? std::optional<Line>(l) : std::nullopt;
    }

    enum class Show { yes, off, old, empty, distant, own_dialog, own_cine, own_menu };

    // joiner: show a received line once (new seq with its text), near the host, never over this player's own dialog or
    // cutscene (a scene dialog the joiner follows as its own copy shows its own subtitles, #115/#116), and never while a
    // menu of this player is open (mouse cursor shown: upgrade, trade, PDA): the subtitle start closes an upgrade or
    // trade menu back to its dialog (live 2026-12-14, Khors' upgrade menu during an emission, #62)
    inline Show client_show(bool on, const Line& l, int64_t lastSeq, double d2, double range, bool ownDialog, bool ownCine, bool ownMenu = false)
    {
        if (!on) return Show::off;
        if (l.seq == lastSeq) return Show::old;
        if (!l.full || (l.text.empty() && l.speaker.empty())) return Show::empty;
        if (range > 0 && d2 > range * range) return Show::distant;
        if (ownDialog) return Show::own_dialog;
        if (ownCine) return Show::own_cine;
        if (ownMenu) return Show::own_menu;
        return Show::yes;
    }

    inline const char* show_name(Show s)
    {
        switch (s)
        {
        case Show::yes: return "mostrada";
        case Show::off: return "desligado";
        case Show::old: return "repetida";
        case Show::empty: return "sem texto";
        case Show::distant: return "longe do host";
        case Show::own_dialog: return "dialogo proprio na tela";
        case Show::own_cine: return "cutscene propria";
        case Show::own_menu: return "menu proprio aberto (melhoria/troca/PDA)";
        }
        return "?";
    }
}
