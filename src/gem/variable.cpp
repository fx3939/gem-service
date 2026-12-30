#include "gem/variable.h"

namespace secs::gem {

bool VariableTable::add(Variable variable) {
    const auto id = variable.id;
    return variables_.emplace(id, std::move(variable)).second;
}

const Variable* VariableTable::find(Vid id) const {
    const auto it = variables_.find(id);
    return it == variables_.end() ? nullptr : &it->second;
}

Variable* VariableTable::find(Vid id) {
    const auto it = variables_.find(id);
    return it == variables_.end() ? nullptr : &it->second;
}

bool VariableTable::assign(Vid id, Item value) {
    auto* variable = find(id);
    if (variable == nullptr) return false;
    if (variable->access == VarAccess::ReadOnly) return false;

    variable->value = std::move(value);
    return true;
}

std::vector<const Variable*> VariableTable::all(VarKind kind) const {
    std::vector<const Variable*> result;
    for (const auto& [id, variable] : variables_) {
        if (variable.kind == kind) result.push_back(&variable);
    }
    return result; // std::map keeps ascending id order
}

} // namespace secs::gem
