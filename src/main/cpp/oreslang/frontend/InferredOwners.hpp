#pragma once
// Local classes without a written type.
//
//   let mut text = new_string();   // new_string returns AttoString
//   const point = new Point(1, 2);
//
// The parser marks every local without a written type as an inferred scalar.
// This pass runs once all functions are known. A local whose value is
// `new C(...)`, or a call of a function that returns C, becomes the same
// binding as `let mut C text = new_string();`. Locals with any other value stay
// inferred scalars. `let` and `const` only read the object; `let mut` and `val`
// may change it.
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>

#include "oreslang/frontend/ArraySignatures.hpp"
#include "oreslang/frontend/Parser.hpp"

namespace oreslang::inferred_owners {

class Lowering {
public:
    explicit Lowering(Program& program) : program_(program) {
        for (const auto& fn : program.functions) {
            const auto [known, first] = returns_.emplace(key(fn.name, fn.parameters.size()), fn.return_class);
            // Overloads with different results: the caller must write the type.
            if (!first && known->second != fn.return_class) known->second.clear();
        }
    }

    void run() {
        for (auto& fn : program_.functions) function(fn);
        for (auto& actor : program_.actors) {
            function(actor.on_message);
            if (actor.on_start) function(*actor.on_start);
        }
    }

private:
    using K = Expression::Kind;
    Program& program_;
    std::unordered_map<std::string, std::string> returns_; // name/arity -> class, or empty

    static std::string key(const std::string& name, std::size_t arity) {
        return name + "/" + std::to_string(arity);
    }
    std::string class_of(const Expression& value) const {
        if (value.kind == K::RecordConstruct) return value.name;
        if (value.kind != K::Call) return {};
        if (value.name.rfind(array_signatures::kLiteral, 0) == 0) return array_signatures::kClass;
        const auto found = returns_.find(key(value.name, value.arguments.size()));
        return found == returns_.end() ? std::string{} : found->second;
    }
    bool own(LocalBinding& binding) const {
        if (!binding.inferred_scalar || !binding.initializer) return false;
        auto type = class_of(*binding.initializer);
        if (type.empty()) return false;
        binding.class_name = std::move(type);
        binding.inferred_scalar = false;
        // `let` alone lets a scalar be assigned, but not an object be changed.
        if (binding.assignable) binding.owner_mutable = binding.declared_mut;
        binding.assignable = false;
        return true;
    }
    void function(Function& fn) const {
        for (auto& binding : fn.locals) {
            if (!own(binding)) continue;
            if (binding.initializer->kind == K::RecordConstruct) {
                binding.constructor_arguments = std::move(binding.initializer->arguments);
                binding.initializer.reset();
                binding.new_class = true;
            } else {
                binding.record_view = true;
            }
        }
        for (auto& item : fn.statements) statement(item);
        for (auto& item : fn.caught_throw_defers) statement(item);
    }
    void statement(Statement& item) const {
        if (item.kind == Statement::Kind::ScopedLocal && item.branch_local && own(*item.branch_local))
            item.branch_local->record_view = true;
        for (auto& child : item.then_statements) statement(child);
        for (auto& child : item.else_statements) statement(child);
    }
};

inline void lower(Program& program) { Lowering(program).run(); }

}  // namespace oreslang::inferred_owners
