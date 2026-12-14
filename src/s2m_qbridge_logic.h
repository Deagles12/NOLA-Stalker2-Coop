#pragma once
#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace s2m_qbridge
{
    inline std::string lower(std::string s)
    {
        for (auto& c : s)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        return s;
    }

    struct Table
    {
        std::unordered_map<std::string, std::vector<std::string>> scenes;
        std::unordered_set<std::string> nodes;

        bool add(const std::string& scene, const std::string& node)
        {
            if (scene.empty() || node.empty() || node.find('|') != std::string::npos || node.find(',') != std::string::npos) return false;
            auto& v = scenes[lower(scene)];
            for (auto& x : v)
                if (lower(x) == lower(node)) return false;
            v.push_back(node);
            nodes.insert(lower(node));
            return true;
        }

        bool row(const std::vector<std::string>& f)
        {
            return f.size() >= 3 && f[0] == "B" && add(f[1], f[2]);
        }

        bool is_node(const std::string& sid) const { return nodes.count(lower(sid)) != 0; }

        const std::vector<std::string>* of(const std::string& scene) const
        {
            auto it = scenes.find(lower(scene));
            return it == scenes.end() ? nullptr : &it->second;
        }
    };

    inline std::string field(const Table& t, const std::string& scene, const std::unordered_set<std::string>& doneLower)
    {
        std::string out;
        const auto* v = t.of(scene);
        if (!v) return out;
        for (auto& n : *v)
        {
            if (!doneLower.count(lower(n))) continue;
            if (!out.empty()) out += '|';
            out += n;
        }
        return out;
    }

    inline std::vector<std::string> accept(const Table& t, const std::string& scene, const std::string& fld)
    {
        std::vector<std::string> out;
        const auto* v = t.of(scene);
        if (!v || fld.empty()) return out;
        size_t p = 0;
        while (p <= fld.size())
        {
            size_t e = fld.find('|', p);
            if (e == std::string::npos) e = fld.size();
            std::string n = lower(fld.substr(p, e - p));
            p = e + 1;
            for (auto& x : *v)
                if (lower(x) == n)
                {
                    bool dup = false;
                    for (auto& y : out) dup = dup || y == x;
                    if (!dup) out.push_back(x);
                }
        }
        return out;
    }

    inline std::string tag(long long ep, int seq, const std::string& node, int open, int alive, const std::string& br)
    {
        char b[1400];
        int n = std::snprintf(b, sizeof b, "%lld,%d,%s,%d,%d", ep, seq, node.c_str(), open, alive);
        if (n <= 0) return {};
        std::string out(b, static_cast<size_t>(n) < sizeof b ? static_cast<size_t>(n) : sizeof b - 1);
        if (!br.empty() && br.find(',') == std::string::npos) out += "," + br;
        return out;
    }

    struct Allow
    {
        std::unordered_set<std::wstring> wait;

        void arm(const std::vector<std::wstring>& lowerNodes)
        {
            wait.clear();
            for (auto& n : lowerNodes) wait.insert(n);
        }
        bool pass(const std::wstring& lowerSid) { return wait.erase(lowerSid) != 0; }
        void clear() { wait.clear(); }
    };

    inline int parse(const std::string& t, long long& ep, int& seq, std::string& node, int& open, int& alive, std::string& br)
    {
        char nd[160] = {};
        char bb[1024] = {};
        int n = std::sscanf(t.c_str(), "%lld,%d,%159[^,],%d,%d,%1023[^,]", &ep, &seq, nd, &open, &alive, bb);
        node = nd;
        br = n >= 6 ? bb : "";
        return n;
    }
}
