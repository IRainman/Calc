/*
 * Copyright 2023-present Elle Solomina, a.rainman on gmail point com
 */

#include "pch.hpp"

#include "formatter.hpp"

namespace Calc {
#ifdef CALC_SUPPORT_FRACTIONAL_OUTPUT
/// Function to convert decimal to fraction
constexpr static std::pair<Integer, Integer> decimalToFraction(Value number) {
  if (std::isnan(number) || std::isinf(number))
    return {0, 1};

  // Fetch integral value of the decimal
  Value intVal = std::floor(number);

  // Fetch fractional part of the decimal
  Value fVal = number - intVal;

  // Consider precision value to convert fractional part to integral equivalent
  constexpr Integer value = 1000000000000000;
  constexpr Integer limit = 100000000000000;

  // Calculate GCD of integral equivalent of fractional part and precision value
  Integer gcdVal =
      std::gcd(static_cast<Integer>(std::round(fVal * value)), value);

  // Calculate num and deno
  Integer num = static_cast<Integer>(std::round(fVal * value)) / gcdVal;
  Integer deno = value / gcdVal;

  if (std::abs(num) > limit || deno == 1 || deno > limit)
    return {0, 1};

  // Return the fraction
  return std::make_pair((static_cast<Integer>(intVal) * deno) + num, deno);
}
#endif

/**
 * Format Value.
 * @return the end of the formated Result.
 */
char *format(const Value value, Result &ret) noexcept {
  // https://www.exploringbinary.com/decimal-precision-of-binary-floating-point-numbers/
  if (std::isnormal(value)) {
    return fmt::zmij::detail::write_general(
        ret.data(), value, std::numeric_limits<Value>::digits10);
  } else {
    return fmt::zmij::detail::write(ret.data(), value);
  }
}

/**
 * Format Token.
 * @return the end of the formated Result.
 */
char *format(const Token &token, Result &ret) {
  if (token.type == Token::Type::ISSUE) [[unlikely]] {
    return fmt::format_to(ret.data(), FMT_COMPILE("{}: {}"), token.position,
                          issue_text[static_cast<uint8_t>(token.index)]);
  } else {
    return format(token.number, ret);
  }
}

} // namespace Calc
