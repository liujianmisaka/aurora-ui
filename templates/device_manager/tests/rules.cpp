module manager.domain;
import std;

namespace manager {
void checkRules() {
    auto invalid = [](auto change) {
        Catalog c = demo();
        try {
            change(c);
            c.validate();
        } catch (const std::runtime_error&) {
            return;
        }
        throw std::runtime_error("Catalog accepted invalid input");
    };
    invalid([](Catalog& c) { (void)c.withThresholds({}, 1); });
    invalid([](Catalog& c) { (void)c.withThresholds({"1","1"}, 1); });
    invalid([](Catalog& c) { (void)c.withThresholds({"1","missing"}, 1); });
    invalid([](Catalog& c) { (void)c.withThresholds({"1","2"}, 0); });
    invalid([](Catalog& c) { (void)c.withThresholds({"1","2"}, 101); });
    auto defaults = demo();
    auto batch = defaults.withThresholds({"1","2"}, 100);
    require(!defaults.device("1")->threshold && batch.device("1")->alarmLimit(75) == 100 &&
            batch.device("2")->alarmLimit(42) == 100 && batch.device("3")->alarmLimit(42) == 42,
            "Incorrect override scope");
    auto reset = batch.withThresholds({"2"}, {});
    require(reset.device("2")->alarmLimit(1) == 1 && reset.device("1")->threshold == 100,
            "Incorrect default restoration");
    invalid([](Catalog& c) { c.groups[0].parent = "c"; });
    invalid([](Catalog& c) { c.eraseGroup("a"); });
    invalid([](Catalog& c) { c.devices[0].group = "missing"; });
    invalid([](Catalog& c) { c.devices[0].port = "65536"; });
    invalid([](Catalog& c) { c.devices[0].id = "2"; });
    invalid([](Catalog& c) { c.devices[0].protocol = "unknown"; });
    invalid([](Catalog& c) { c.groups.push_back({"d", "Assembly", ""}); });
    invalid([](Catalog& c) {
        c.devices[1].address = c.devices[0].address;
        c.devices[1].port = "0502";
    });
    auto c = demo();
    c.devices[1].name = c.devices[0].name;
    c.update(Group{"c", "Line 1", "b"});
    c.validate();
    require(c.within(c.device("1")->group, "b") && !c.within(c.device("1")->group, "a"),
            "Moving a group lost its descendants");
    c.eraseDevice("1");
    c.eraseGroup("c");
    c.validate();
}
} // namespace manager
