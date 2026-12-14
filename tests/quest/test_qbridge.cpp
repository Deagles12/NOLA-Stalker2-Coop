#include "s2m_qbridge_logic.h"
#include <cstdio>
#include <fstream>
#include <sstream>

static int g_fail = 0;
static void check(bool ok, const char* what)
{
    if (!ok)
    {
        ++g_fail;
        std::printf("FAIL %s\n", what);
    }
}

static std::string slurp(const char* p)
{
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static std::vector<std::string> cols(const std::string& ln)
{
    std::vector<std::string> f;
    size_t a = 0;
    while (true)
    {
        size_t t = ln.find('\t', a);
        f.push_back(ln.substr(a, t == std::string::npos ? std::string::npos : t - a));
        if (t == std::string::npos) break;
        a = t + 1;
    }
    return f;
}

static const char* kScar = "C_E10_MQ03_ScarOrbita_SetDialog_C_E10_MQ03_OrbitaScar";
static const char* kSpark = "C_E10_MQ03_ScarOrbita_Spark_Way";

int main(int argc, char** argv)
{
    using namespace s2m_qbridge;
    Table t;
    check(t.row({"B", kScar, kSpark, "x"}), "B row adds the scene's bridge node");
    check(!t.row({"B", kScar, "c_e10_mq03_scarorbita_spark_way"}), "same node in other case is not added twice");
    check(!t.row({"S", kScar, "y"}) && !t.row({"B", kScar}) && !t.row({"B", kScar, "a|b"}) && !t.row({"B", kScar, "a,b"}), "other kinds, short rows and names with separators are not rows");
    check(t.is_node("c_e10_mq03_scarorbita_spark_way") && !t.is_node("C_E10_MQ03_ScarOrbita_Varta_Way"), "node lookup is case-insensitive and only table nodes");

    std::unordered_set<std::string> none, done{"c_e10_mq03_scarorbita_spark_way", "c_e10_mq03_scarorbita_varta_way"};
    check(field(t, kScar, none).empty(), "host that never ran the bridge node publishes nothing");
    check(field(t, "c_e10_mq03_scarorbita_setdialog_c_e10_mq03_orbitascar", done) == kSpark, "host publishes only the scene's own bridge nodes it ran, exact case");
    check(field(t, "Other_SetDialog", done).empty(), "scene without bridge rows publishes nothing");

    std::string tg = tag(12792, 3, kScar, 0, 1, field(t, kScar, done));
    check(tg == std::string("12792,3,") + kScar + ",0,1," + kSpark, "QS tag carries the bridge list as a 6th field");
    check(tag(12792, 3, kScar, 0, 1, "") == std::string("12792,3,") + kScar + ",0,1", "QS tag without bridges keeps the old 5-field form");
    long long ep = 0;
    int seq = 0, open = -1, alive = -1;
    std::string nd, br;
    check(parse(tg, ep, seq, nd, open, alive, br) == 6 && ep == 12792 && seq == 3 && nd == kScar && open == 0 && alive == 1 && br == kSpark, "client parses the 6-field tag");
    check(parse(std::string("12792,3,") + kScar + ",1,1", ep, seq, nd, open, alive, br) == 5 && br.empty() && open == 1, "client parses an old 5-field tag from an older host");

    auto acc = accept(t, kScar, br.empty() ? std::string(kSpark) : br);
    check(acc.size() == 1 && acc[0] == kSpark, "client accepts the host's bridge node for this scene");
    acc = accept(t, kScar, std::string(kSpark) + "|C_E10_MQ03_ScarOrbita_Varta_Way|E01_MQ01_Anything|" + kSpark);
    check(acc.size() == 1 && acc[0] == kSpark, "client runs only table nodes of this scene, once");
    check(accept(t, "Other_SetDialog", kSpark).empty() && accept(t, kScar, "").empty(), "no table row or empty field: nothing runs");

    Allow al;
    const std::wstring spark = L"c_e10_mq03_scarorbita_spark_way";
    al.arm({spark});
    check(al.pass(spark), "live 2026-12-13: the bridge node start the game runs a tick after XStartQuestNodeBySID (quest start first) still passes the mute");
    check(!al.pass(spark), "the bridge node passes once: a later start of the same node is muted again");
    check(!al.pass(L"c_e10_mq03_scarorbita_varta_way") && !al.pass(L"c_e10_mq03_scarorbita_start"), "nodes not armed for this scene stay muted");
    al.arm({spark});
    al.clear();
    check(!al.pass(spark), "a scene that ends before the node starts lets nothing through");

    if (argc >= 2)
    {
        std::string text = slurp(argv[1]);
        Table real;
        bool sceneRow = false;
        int rows = 0;
        size_t p = 0;
        while (p < text.size())
        {
            size_t e = text.find('\n', p);
            if (e == std::string::npos) e = text.size();
            std::string ln = text.substr(p, e - p);
            p = e + 1;
            while (!ln.empty() && (ln.back() == '\r')) ln.pop_back();
            auto f = cols(ln);
            if (f[0] == "S" && f.size() >= 2 && f[1] == kScar) sceneRow = true;
            if (real.row(f)) ++rows;
        }
        check(sceneRow, "real table: the Scar wake-up dialog is a followed scene");
        const auto* v = real.of(kScar);
        bool spark = false;
        for (auto& x : v ? *v : std::vector<std::string>{}) spark = spark || x == kSpark;
        check(spark, "real table: the Scar wake-up dialog lists the host-only Spark_Way node its Bridge condition reads");
        check(rows >= 100, "real table: Bridge rows cover the whole game, not one scene");
        std::printf("real table: %d bridge rows over %d scenes\n", rows, (int)real.scenes.size());
    }
    if (g_fail)
    {
        std::printf("%d FAIL\n", g_fail);
        return 1;
    }
    std::printf("PASS qbridge\n");
    return 0;
}
