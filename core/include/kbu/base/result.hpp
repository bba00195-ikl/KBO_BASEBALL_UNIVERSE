#pragma once

#include "kbu/base/assert.hpp"

#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace kbu {

enum class ErrorCode
{
    InvalidArgument,
    NotFound,
    IoError,
    ParseError,
    ValidationError,
    RuleViolation,
    Internal,
};

struct Error
{
    ErrorCode code = ErrorCode::Internal;
    std::string message;
};

inline Error MakeError(ErrorCode code, std::string message)
{
    return Error{code, std::move(message)};
}

// 예외 대신 사용하는 반환 타입 (13 문서 R1).
template <typename T>
class [[nodiscard]] Result
{
public:
    Result(T value) : data(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : data(std::in_place_index<1>, std::move(error)) {}

    bool Ok() const { return data.index() == 0; }
    explicit operator bool() const { return Ok(); }

    T& Value() &
    {
        KBU_ASSERT(Ok());
        return *std::get_if<0>(&data);
    }
    const T& Value() const&
    {
        KBU_ASSERT(Ok());
        return *std::get_if<0>(&data);
    }
    T&& Value() &&
    {
        KBU_ASSERT(Ok());
        return std::move(*std::get_if<0>(&data));
    }
    const Error& GetError() const
    {
        KBU_ASSERT(!Ok());
        return *std::get_if<1>(&data);
    }

private:
    std::variant<T, Error> data;
};

// 값이 없는 성공/실패.
class [[nodiscard]] Status
{
public:
    Status() = default;
    Status(Error error) : error(std::move(error)) {}

    static Status Success() { return Status(); }

    bool Ok() const { return !error.has_value(); }
    explicit operator bool() const { return Ok(); }
    const Error& GetError() const
    {
        KBU_ASSERT(!Ok());
        return *error;
    }

private:
    std::optional<Error> error;
};

} // namespace kbu
