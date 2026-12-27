/********************************************\
**     ____  _____ __
**    / __ \/ ___// /
**   / /_/ /\__ \/ /
**  / ____/___/ / /___
** /_/    /____/_____/
**
** Open-Source Programming Language
** License: MIT
** Maintained by Baseplate2000
**
** Description: Setups the PSL environment
**
\********************************************/

#include "psl/environment.hpp"
#include "psl/diagnostics.hpp"

namespace psl {

    void Environment::define(const std::string& name, Value value, bool constant) {
        if (values.contains(name)) throw PslError("Binding '" + name + "' is already defined in this scope");
        values.emplace(name, Binding{std::move(value), constant});
    }

    Value Environment::get(const std::string& name) const {
        const auto it = values.find(name);
        if (it != values.end()) return it->second.value;
        if (parent) return parent->get(name);

        throw PslError("Undefined variable '" + name + "'.");
    }

    void Environment::assign(const std::string& name, Value value) {
        auto it = values.find(name);
        if (it != values.end()) {
            if (it->second.constant) throw PslError("Cannot assign to constant '" + name + "', correct to a normal type.");

            it->second.value = std::move(value);
            return;
        }

        if (parent) {
            parent->assign(name, std::move(value));
            return;
        }

        throw PslError("Undefined variable '" + name + "'.");
    }

} // namespace psl
