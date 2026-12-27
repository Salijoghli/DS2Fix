#include <doctest/doctest.h>

#include "junklogic.h"

using namespace junk;

TEST_CASE("junk: 40 % of what a merchant pays, never more than he does, never nothing for something") {
    CHECK(MerchantPrice(1000) == 200);
    CHECK(JunkPrice(1000, 40) == 80);
    CHECK(JunkPrice(1000, 100) == 200);
    CHECK(JunkPrice(1000, 900) == 200);
    CHECK(JunkPrice(6, 40) == 1);
    CHECK(JunkPrice(0, 40) == 0);
    CHECK(JunkPrice(-5, 40) == 0);
    CHECK(JunkPrice(std::nan(""), 40) == 0);
}

TEST_CASE("junk: a mark is for what the item is, stats included") {
    auto K = [](const char* level, double value, const char* stats, bool scales = false) {
        return Key("weapons/scythe", "Vile Fang", level, value, scales, stats);
    };
    const std::string a = K("12", 1500.7, "Damage=20;Crit=5");
    CHECK(a == K("12", 1500.2, "Damage=20;Crit=5"));
    CHECK(a != K("13", 1500.7, "Damage=20;Crit=5"));
    CHECK(a != K("12", 1500.7, "Damage=20;Crit=6"));  // looks alike in the list, another item
    CHECK(K("29", 100, "Damage", true) == K("30", 120, "Damage", true));
    CHECK(K("29", 100, "Damage", true) != K("29", 100, "Damage;Crit", true));
    CHECK(Key("a|b", "c\nd", "1", 1, false, "").starts_with("a b|c d|1|1|"));
}

TEST_CASE("junk: one mark is one item") {
    int x[6];
    const Entry a{"k", &x[0]}, b{"k", &x[1]}, c{"k", &x[2]}, other{"o", &x[3]};
    const std::vector<Entry> held{a, b, other, c};
    using V = std::vector<bool>;
    Marks m;
    CHECK(m.Of(held) == V{false, false, false, false});
    CHECK(m.Toggle(held, 1));  // the second of three copies
    CHECK(m.Of(held) == V{false, true, false, false});
    CHECK(m.Size() == 1);
    CHECK(m.Toggle(held, 3));
    CHECK(m.Of(held) == V{false, true, false, true});
    CHECK_FALSE(m.Toggle(held, 1));  // taken back: the other one stays
    CHECK(m.Of(held) == V{false, false, false, true});
    CHECK_FALSE(m.Toggle(held, 9));

    // After a restart the items have other addresses: as many are junk as were marked, never more.
    Marks n;
    n.Load(m.Text());
    CHECK(n.Size() == 1);
    int y[4];
    const std::vector<Entry> later{{"k", &y[0]}, {"k", &y[1]}, {"o", &y[2]}, {"k", &y[3]}};
    CHECK(n.Of(later) == V{true, false, false, false});
    CHECK(n.Toggle(later, 3));
    CHECK(n.Of(later) == V{true, false, false, true});
    CHECK_FALSE(n.Toggle(later, 0));
    CHECK(n.Of(later) == V{false, false, false, true});
    n.Remove(later[3]);
    CHECK(n.Size() == 0);
}

TEST_CASE("junk: an item that leaves takes its mark along") {
    int x[4];
    const Entry a{"k", &x[0]}, b{"o", &x[1]}, copy{"k", &x[2]};
    Marks m;
    m.Toggle({a, b}, 0);
    CHECK_FALSE(m.Left({a, b}, {a, b}));
    CHECK_FALSE(m.Left({a, b}, {a, b, copy}));  // something found
    CHECK_FALSE(m.Left({}, {a, b}));            // the first look
    CHECK_FALSE(m.Left({a, b}, {{"k", &x[3]}}));  // another save: none of the same items
    CHECK_FALSE(m.Left({a, b}, {a}));           // an item that wasn't junk
    CHECK(m.Size() == 1);
    CHECK(m.Left({a, b}, {b}));  // dropped or sold by hand
    CHECK(m.Size() == 0);
    CHECK(m.Of({b, copy}) == std::vector<bool>{false, false});  // the next one like it isn't junk
}

TEST_CASE("junk: the marks' file") {
    int x[2];
    Marks m;
    m.Toggle({{"a|b|1|2|00", &x[0]}, {"a|b|1|2|00", &x[1]}}, 0);
    m.Toggle({{"a|b|1|2|00", &x[0]}, {"a|b|1|2|00", &x[1]}}, 1);
    CHECK(m.Text() == "=2|a|b|1|2|00\n");
    Marks n;
    n.Load("weapons/scythe|Vile Fang|12|1500\r\n" + m.Text() + "=0|x\n=-3|y\n=z|w\n=1|\n=9999|huge\nrubbish\n\r\n");  // the first: v1.1.0
    CHECK(n.Size() == 2);
    CHECK(n.Count("a|b|1|2|00") == 2);
    CHECK(n.Text() == m.Text());
}

TEST_CASE("junk: texts") {
    CHECK(Thousands(0) == "0");
    CHECK(Thousands(999) == "999");
    CHECK(Thousands(1234567) == "1,234,567");
    CHECK(Items(1) == "1 item");
    CHECK(Items(12) == "12 items");
}

TEST_CASE("junk: the question") {
    CHECK(Question(1, 1200) == "Sell 1 item for 1,200 gilt?");
    CHECK(Question(4, 25980) == "Sell 4 items for 25,980 gilt?");
}
