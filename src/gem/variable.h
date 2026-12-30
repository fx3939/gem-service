#pragma once
// SV / DV / EC variable model (SEMI E30).

#include "codec/item.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace secs::gem {

using Vid = std::uint32_t;

enum class VarKind {
    Status,           // SV: read-only status
    Data,             // DV: equipment data
    EquipmentConstant // EC: host-settable parameter
};

enum class VarAccess {
    ReadOnly,
    ReadWrite,
};

struct Variable {
    Vid id = 0;
    std::string name;
    std::string units;
    VarKind kind = VarKind::Status;
    VarAccess access = VarAccess::ReadOnly;
    Item value;
};

class VariableTable {
public:
    /// Returns false when `id` is already registered.
    bool add(Variable variable);

    const Variable* find(Vid id) const;
    Variable* find(Vid id);

    /// Writes a new value. Returns false for unknown ids or read-only variables.
    bool assign(Vid id, Item value);

    /// Every variable of one kind, ascending by id.
    std::vector<const Variable*> all(VarKind kind) const;

    std::size_t size() const { return variables_.size(); }

private:
    std::map<Vid, Variable> variables_;
};

} // namespace secs::gem
