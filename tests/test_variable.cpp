#include "test.h"

#include "gem/variable.h"

using namespace secs;
using namespace secs::gem;

TEST_CASE(variable_add_and_find) {
    VariableTable table;

    CHECK(table.add({1, "A", "pcs", VarKind::Status, VarAccess::ReadOnly,
                     Item::make_u4({7})}));
    // Duplicate id must be rejected.
    CHECK(!table.add({1, "dup", "", VarKind::Status, VarAccess::ReadOnly,
                      Item::make_u4({0})}));

    const Variable* variable = table.find(1);
    CHECK(variable != nullptr);
    CHECK(variable->name == "A");
    CHECK(variable->units == "pcs");
    CHECK(variable->value.to_u4()[0] == 7);

    CHECK(table.find(2) == nullptr);
    CHECK(table.size() == 1);
}

TEST_CASE(variable_assign_respects_access) {
    VariableTable table;
    table.add({1, "RO", "", VarKind::Status, VarAccess::ReadOnly, Item::make_u4({1})});
    table.add({2, "RW", "", VarKind::EquipmentConstant, VarAccess::ReadWrite,
               Item::make_u4({1})});

    CHECK(!table.assign(1, Item::make_u4({9})));
    CHECK(table.find(1)->value.to_u4()[0] == 1);

    CHECK(table.assign(2, Item::make_u4({9})));
    CHECK(table.find(2)->value.to_u4()[0] == 9);

    CHECK(!table.assign(99, Item::make_u4({0})));
}

TEST_CASE(variable_all_filters_by_kind_in_id_order) {
    VariableTable table;
    table.add({3, "C", "", VarKind::Data, VarAccess::ReadOnly, Item::make_u4({0})});
    table.add({1, "A", "", VarKind::Status, VarAccess::ReadOnly, Item::make_u4({0})});
    table.add({2, "B", "", VarKind::Status, VarAccess::ReadOnly, Item::make_u4({0})});

    const auto status = table.all(VarKind::Status);
    CHECK(status.size() == 2);
    if (status.size() == 2) {
        CHECK(status[0]->id == 1);
        CHECK(status[1]->id == 2);
    }

    CHECK(table.all(VarKind::EquipmentConstant).empty());
}

TEST_CASE(variable_assign_can_change_type) {
    VariableTable table;
    table.add({1, "X", "", VarKind::Status, VarAccess::ReadWrite, Item::make_u4({0})});

    CHECK(table.assign(1, Item::make_ascii("hello")));
    CHECK(table.find(1)->value.format() == Format::Ascii);
    CHECK(table.find(1)->value.ascii() == "hello");
}
