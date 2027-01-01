#pragma once
// Values of typed messages, as JSON text for hosts and as the frames that actors take and answer.
//
// Names, types and replies come from the tenant. So everything here is bounded by the length of its input, except
// the JSON that a reply turns into, which may be up to kMaxJsonBytes long.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace oreslang::runtime::vm {

// A text that is no actors.json, a value that is not of its type, or a reply that is no frame. what() says which part.
struct ValueRefused : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The types of a guest's messages, from the actors.json that lower-guest writes next to the library.
//
// An int and an ActorRef are a number, a String, a bool and void are a string, true or false, and null. An array is
// an array, and a class an object with all its fields. An enum is "Case" or {"Case": {its fields}}, a Result {"Ok": value} or
// {"Err": value}, and an Option null or the value. If that value could be null too, it is {"Some": value}.
// The arguments of `init` are an array.
class ActorTypes {
public:
    static constexpr std::size_t kMaxJsonBytes = std::size_t{16} << 20;

    // `library_sha256` is the library's own digest. A file from another build is refused.
    ActorTypes(const std::string& actors_json, const std::string& library_sha256);
    ~ActorTypes();
    ActorTypes(const ActorTypes&) = delete;
    ActorTypes& operator=(const ActorTypes&) = delete;

    // `type` is the name of the message's class or enum, or the type as in actors.json, or "init". If it is empty, the
    // value has to fit exactly one of the types that the actor receives.
    std::vector<std::uint8_t> to_frame(std::uint32_t kind, const std::string& type, const std::string& json) const;
    // A reply of that actor, or of main, whose kind comes after the actors.
    std::string from_frame(std::uint32_t kind, const std::uint8_t* frame, std::size_t length) const;

private:
    struct Data;
    std::unique_ptr<Data> data_;
};
} // namespace oreslang::runtime::vm
