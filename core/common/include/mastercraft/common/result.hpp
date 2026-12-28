#pragma once

#include <string>
#include <utility>
#include <variant>

namespace mastercraft::common {

struct Error {
    std::string code;
    std::string message;
};

template <typename T>
class Result {
public:
    static Result<T> ok(T value) {
        return Result<T>(std::move(value));
    }

    static Result<T> err(std::string code, std::string message) {
        return Result<T>(Error{std::move(code), std::move(message)});
    }

    [[nodiscard]] bool is_ok() const noexcept {
        return std::holds_alternative<T>(data_);
    }

    [[nodiscard]] bool is_err() const noexcept {
        return std::holds_alternative<Error>(data_);
    }

    [[nodiscard]] const T& value() const& { return std::get<T>(data_); }
    [[nodiscard]] T& value() & { return std::get<T>(data_); }
    [[nodiscard]] T&& value() && { return std::get<T>(std::move(data_)); }

    [[nodiscard]] const Error& error() const& { return std::get<Error>(data_); }

private:
    explicit Result(T value) : data_(std::move(value)) {}
    explicit Result(Error error) : data_(std::move(error)) {}

    std::variant<T, Error> data_;
};

}  // namespace mastercraft::common
