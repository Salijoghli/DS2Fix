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

TEST_CASE("junk: marks are kept by what the item is") {
    std::string a = Key("weapons/scythe", "Vile Fang", "12", 1500.7, false), b = Key("weapons/scythe", "Vile Fang", "13", 1500.7, false);
    CHECK(a != b);
    CHECK(Key("weapons/x", "Chaos Fang", "29", 100, true) == Key("weapons/x", "Chaos Fang", "30", 120, true));
    CHECK(Key("a|b", "c\nd", "1", 1, false) == "a b|c d|1|1");
    Marks m;
    CHECK(m.Toggle(a));
    CHECK(m.Toggle(b));
    CHECK(m.Has(a));
    Marks n;
    n.Load(m.Text() + "rubbish without a bar\n\r\n");
    CHECK(n.Size() == 2);
    CHECK(n.Has(b));
    CHECK_FALSE(n.Toggle(b));
    CHECK_FALSE(n.Has(b));
    n.Remove(a);
    CHECK(n.Size() == 0);
}

TEST_CASE("junk: texts") {
    CHECK(Thousands(0) == "0");
    CHECK(Thousands(999) == "999");
    CHECK(Thousands(1234567) == "1,234,567");
    CHECK(Items(1) == "1 item");
    CHECK(Items(12) == "12 items");
}

TEST_CASE("junk: the question names the first few") {
    using V = std::vector<std::string>;
    CHECK(Question(V{"Axe"}, 1200) == "Sell 1 item for 1,200 gilt?\nAxe");
    CHECK(Question(V{"A", "B", "C", "D"}, 5) == "Sell 4 items for 5 gilt?\nA, B, C, D");
    CHECK(Question(V{"A", "B", "C", "D", "E", "F"}, 5) == "Sell 6 items for 5 gilt?\nA, B, C, D and 2 more");
}
