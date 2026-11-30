/*
 * Copyright 2026-present Elle Solomina, a.rainman on gmail point com
 */

#ifndef EQUASION_NORMALIZATON_HPP
#define EQUASION_NORMALIZATON_HPP

#ifdef CALC_GUI_SUPPORT_UNICODE_INPUT

namespace GUI {

/**
 * @class Normalizer
 * @brief Transforms Unicode mathematical notation into an ASCII-compatible
 *        representation.
 *
 * This class handles normalization for preprocessing mathematical
 * expressions, converting selected Unicode mathematical notation to the
 * ASCII syntax expected by the calculator. It supports:
 *
 *   - Mathematical constants and symbols: π → "pi", τ → "(2*pi)", φ/ϕ → "phi",
 *     ∞ → "inf", ℯ → "e", ⅇ → "e_atomic"
 *   - Mathematical functions: √/⎷ → "sqrt", ∛ → "cbrt", ∜ → "qdrt",
 *     ㏑ → "ln", ㏒ → "log"
 *   - Vulgar fractions: ¼, ½, ¾ and the supported Unicode fraction forms
 *   - Selected Greek letters: α, β, γ/Γ, ε, ζ, μ/µ and σ
 *   - Superscripts: consecutive supported superscript characters are grouped
 *     as "^(...)" after ordinary input. An explicitly supplied superscript
 *     left parenthesis (⁽) replaces the automatically inserted opening
 *     parenthesis. A leading superscript sequence is emitted without the
 *     generated wrapper.
 *   - Decimal exponent notation: ⏨ is normalized to "*10^" after an existing
 *     expression. Its exponent is handled as an implicit argument, unless an
 *     explicit opening parenthesis is already present.
 *   - Subscripts: ₀₋₉ and the supported Unicode subscript letters
 *   - Operators and punctuation: common Unicode variants normalized to ASCII,
 *     including invisible times (⁢) → "*", invisible plus (⁤) → "+",
 *     and bullet operator (∙) → "*"
 *   - Degree notation: ° → "*pi/180" (conversion to radians)
 *   - Fullwidth forms: U+FF01-U+FF5E mapped directly to U+0021-U+007E
 *   - Whitespace/separators: supported Unicode separator characters mapped
 *     to ASCII space
 *   - Astronomical identifiers: Earth, Sun, Moon and the supported planets
 *   - Astronomical units: ㍳ → "*au", ㍶ → "*pc"
 *   - Physical constants/symbols: ℏ → "hbar", ℎ → "h", Ɛ/ℇ → "E"
 *
 * Normalization is a single-pass runtime operation used through
 * std::string::resize_and_overwrite().
 *
 * @note Non-copyable and non-default-constructible utility class.
 *
 * Usage:
 * ```cpp
#include <cstddef>
#include <string>
#include <string_view>

const std::u16string_view view = u"½∜(7π÷2)";

std::string equation;
equation.reserve(view.size() * 4);

GUI::Normalizer<char16_t, std::size_t> normalizer(
    view.data(), view.size(), equation);

if (normalizer.failed()) {
    // Handle unsupported input or an incomplete expression.
}

// equation contains the normalized ASCII expression.
 * ```
 *
 * @see std::string::resize_and_overwrite()
 */
template <typename U, typename Length> class Normalizer {
  static_assert(sizeof(U) == sizeof(char16_t), "U must be 16-bit");
  static_assert(std::is_integral_v<U>, "U must be integral");
  static_assert(std::is_unsigned_v<U>, "U must be unsigned");
  static_assert(std::is_integral_v<Length>, "Length must be integral");
  static_assert(std::is_unsigned_v<Length>, "Length must be unsigned");

public:
  Normalizer() = delete;
  Normalizer(Normalizer const &) = delete;
  Normalizer &operator=(Normalizer const &) = delete;
  Normalizer(Normalizer &&) = delete;

  /**
   * @brief Constructs a Normalizer and performs the normalization.
   *
   * Initiates the normalization process by calling the Operation functor
   * with the equation buffer. The normalization is performed immediately
   * within the constructor.
   *
   * @param text Pointer to the UTF-16 text that needs to be normalized.
   *
   * @param length Number of UTF-16 units in text.
   *
   * @param equasion Reference to a std::string buffer that will contain the
   *                 normalized output.
   *
   * @pre equasion.capacity() must be large enough for the complete expanded
   *      ASCII result.
   *
   * @post equasion contains the normalized ASCII representation up to the
   *       failed character or end of input if successful.
   *
   * @note The constructor performs the actual normalization work through
   *       resize_and_overwrite.
   *
   * @warning Behavior is undefined if the output buffer is too small.
   *
   * @see normalizer_tests, std::string::resize_and_overwrite()
   */
  constexpr explicit inline Normalizer(const U *const text, const Length length,
                                       std::string &equasion)
      : _length(length) {
    equasion.resize_and_overwrite(equasion.capacity(),
                                  Operation{_normalized, text, text + _length});
  }

  constexpr inline ~Normalizer() noexcept = default;

  /**
   * @brief Checks if normalization encountered an unsupported character.
   *
   * Returns true if the normalization process stopped before processing all
   * input units, indicating an unsupported or invalid unit was encountered.
   *
   * @return true if normalization failed (incomplete), false if all input
   *         was normalized.
   *
   * @see normalized()
   */
  [[nodiscard]] constexpr inline auto failed() const noexcept {
    return _normalized != _length;
  }

  /**
   * @brief Returns the number of successfully normalized units.
   *
   * @return Number of units consumed before the first unsupported unit,
   *         or the complete input length if normalization succeeded.
   */
  [[nodiscard]] constexpr inline auto normalized() const noexcept {
    return _normalized;
  }

private:
  /// Count of the UTF-16 input text units
  [[no_unique_address]] const Length _length;
  /// Count of succesfully normalized UTF-16 input units
  [[no_unique_address]] Length _normalized;

  /**
   * @struct Operation
   * @brief Functor that performs the actual Unicode and ANSI normalization.
   *
   * This struct is the core normalization engine, implementing a state
   * machine that processes UTF-16 input character-by-character and writes
   * normalized ASCII output. It handles multiple parsing states:
   *
   *   - **Superscript mode**: Tracks when superscript characters are
   *     encountered and wraps them in "^(...)" notation
   *   - **Function mode**: Automatically inserts parentheses for function
   *     symbols like sqrt, cbrt, etc., tracking nesting depth
   *
   * The normalization logic uses a combination of:
   *   - Printable ASCII pass-through
   *   - Lookup tables for subscript/superscript mappings
   *   - Comprehensive switch statement for many Unicode and ANSI mappings
   *   - Inline helper functions for character classification
   *
   * @note Uses [[nodiscard]] on all classification methods to prevent
   *       accidental misuse
   *
   * @note The operator() is designed for single-pass processing with no
   *       backtracking
   */
  struct Operation {
    using ParenthesisDepth = Length;

    /// Reference to counter of succesfully normalized input units
    Length &_normalized;

    /// UTF-16 input string pointer
    const U *const _begin;

    /// UTF-16 input end string pointer
    const U *const _end;

    /// UTF-16 input current string pointer
    const U *_input [[indeterminate]];

    /// Output buffer pointer
    char *_output [[indeterminate]];

    /// Tracks nesting depth of a superscript sequence
    ParenthesisDepth _in_superscript = 0;

    /// Tracks nesting depth of implicit argument parentheses
    ParenthesisDepth _in_implicit_argument = 0;

    /**
     * @brief Copies a string literal to the output buffer and returns new
     *        position.
     *
     * The array bound gives the exact literal size to copy. Uses memcpy for
     * efficiency and skips the null terminator.
     *
     * @tparam N Deduced string literal size including null terminator.
     *
     * @param out Output buffer position.
     *
     * @param str String literal to append.
     *
     * @return Pointer to the position after copied content.
     *
     * Example: append(out, "pi") copies 2 bytes and returns out+2.
     */
    template <uint8_t N>
    [[nodiscard]] inline static constexpr char *
    append(char *__restrict out, const char (&str)[N]) noexcept {
      std::memcpy(out, str, N - 1);
      return out + N - 1;
    }

    /**
     * @brief Classifies supported superscript units.
     *
     * Recognized units are explicitly listed in the implementation.
     * Unassigned and conditionally unsupported code points are excluded.
     *
     * @return true if current input unit is a supported superscript character.
     */
    [[nodiscard]] inline constexpr bool is_superscript() const noexcept {
      auto c = _input[0];
      return (c == 0xB2 ||   // ² SUPERSCRIPT TWO
              c == 0xB3 ||   // ³ SUPERSCRIPT THREE
              c == 0xB9 ||   // ¹ SUPERSCRIPT ONE
              c == 0x2070 || // ⁰ SUPERSCRIPT ZERO
#ifdef CALC_TEST_EQUATION_SOLVER
              c == 0x2071 || // ⁱ SUPERSCRIPT LATIN SMALL LETTER I
#endif
              // case 0x2072: // not assigned.
              // case 0x2073: // not assigned.
              c >= 0x2074 && c <= 0x207B || // ⁴-⁹⁺⁻
#ifdef CALC_USED_EQUALS_OPERATORS
              c == 0x207C || // ⁼ SUPERSCRIPT EQUALS SIGN
#endif
              c == 0x207D || // ⁽ SUPERSCRIPT LEFT PARENTHESIS
              c == 0x207E    // ⁾ SUPERSCRIPT RIGHT PARENTHESIS
#ifdef CALC_TEST_EQUATION_SOLVER
              || c == 0x207F // ⁿ SUPERSCRIPT LATIN SMALL LETTER N
#endif
      );
    }

    /**
     * @brief Classifies whitespace and separator units.
     *
     * Includes:
     *   - ASCII control: tab, newline, etc
     *   - ASCII space
     *   - ANSI non-breaking space
     *   - Unicode: general punctuation and fullwidth space
     *
     * @return true if current input unit is a separator/whitespace unit.
     */
    [[nodiscard]] inline constexpr bool is_separator() const noexcept {
      auto c = _input[0];
      return (c >= U('\t') && c <= U('\r') || // ASCII control characters
              c == U(' ') ||                  // ASCII space
              c == 0xA0 ||                    // ANSI NO-BREAK SPACE
              c >= 0x2000 && c <= 0x200A ||   // EN QUAD through HAIR SPACE
              c == 0x2028 ||                  // LINE SEPARATOR
              c == 0x2029 ||                  // PARAGRAPH SEPARATOR
              c == 0x202F ||                  // NARROW NO-BREAK SPACE
              c == 0x205F ||                  // MEDIUM MATHEMATICAL SPACE
              c == 0x3000                     // IDEOGRAPHIC SPACE
      );
    }

    /**
     * @brief Classifies units that start an implicit argument.
     *
     * Recognizes Unicode root symbols (√, ⎷, ∛, ∜) and CJK compatibility
     * logarithm symbols (㏑, ㏒).
     *
     * When CALC_USED_EQUALS_OPERATORS is enabled, also recognizes ± and ∓.
     *
     * @return true if current input unit start an implicit argument.
     */
    [[nodiscard]] inline constexpr bool is_implicit_function() const noexcept {
      auto c = _input[0];
      return (c == 0x221A || // √
              c == 0x23B7 || // ⎷
              c == 0x221B || // ∛
              c == 0x221C || // ∜
              c == 0x33D1 || // ㏑
              c == 0x33D2    // ㏒
#ifdef CALC_USED_EQUALS_OPERATORS
              || c == 0x00B1 || // ±
              c == 0x2213       // ∓
#endif
      );
    }

    /**
     * @brief Classifies unary minus sign units.
     *
     * Includes ASCII, Unicode (subscript, small and fullwidth) variants.
     *
     * @return true if current input unit is an unary minus sign.
     */
    [[nodiscard]] inline constexpr bool is_unary_minus_sign() const noexcept {
      auto c = _input[0];
      return (c == U('-') || // ASCII
              c == 0x208B || // SUBSCRIPT MINUS
              c == 0x2212 || // MINUS SIGN
              c == 0xFE63 || // SMALL HYPHEN-MINUS
              c == 0xFF0D    // FULLWIDTH HYPHEN-MINUS
      );
    }

    /**
     * @brief Classifies operator units.
     *
     * Includes ASCII, ANSI and Unicode variants of common mathematical
     * operators.
     *
     * @return true if current input unit is an operator.
     */
    [[nodiscard]] inline constexpr bool is_operator() const noexcept {
      auto c = _input[0];
      return (c == U('+') || c == U('*') ||          // ASCII
              c == U('/') || c == U(',') ||          // ASCII
              c == 0xB7 /* MIDDLE DOT */ ||          // ANSI
              c == 0xD7 /* MULTIPLICATION SIGN */ || // ANSI
              c == 0xF7 /* DIVISION SIGN */ ||       // ANSI
              c == 0x2062 ||                         // INVISIBLE TIMES
              c == 0x2064 ||                         // INVISIBLE PLUS
              c == 0x208A ||                         // SUBSCRIPT PLUS
              (c >= 0x2200 && c <= 0x2219 &&         // Unicode before roots
               c != 0x2212) ||                       // MINUS SIGN
              (c >= 0x221F && c <= 0x22FF) ||        // Unicode after roots
              c == 0xFE62 ||                         // SMALL PLUS
              c == 0xFF0B ||                         // FULLWIDTH PLUS
              is_unary_minus_sign());
    }

    /**
     * @brief Classifies left parenthesis units.
     *
     * Includes ASCII, Unicode (subscript, small, fullwidth).
     *
     * @return true if current input unit is a left parenthesis.
     */
    [[nodiscard]] inline constexpr bool is_left_parenthesis() const noexcept {
      auto c = _input[0];
      return (c == U('(') || // ASCII
              c == 0x208D || // U+208D ₍ SUBSCRIPT LEFT PARENTHESIS
              c == 0xFE59 || // U+FE59 ﹙ SMALL LEFT PARENTHESIS
              c == 0xFF08    // U+FF08 （ FULLWIDTH LEFT PARENTHESIS
      );
    }

    /**
     * @brief Classifies right parenthesis units.
     *
     * Includes ASCII, Unicode subscript, Unicode small and Unicode fullwidth.
     *
     * @return true if current input unit is a right parenthesis.
     */
    [[nodiscard]] inline constexpr bool is_right_parenthesis() const noexcept {
      auto c = _input[0];
      return (c == U(')') || // ASCII
              c == 0x208E || // U+208E ₎ SUBSCRIPT RIGHT PARENTHESIS
              c == 0xFE5A || // U+FE5A ﹚ SMALL RIGHT PARENTHESIS
              c == 0xFF09    // U+FF09 ） FULLWIDTH RIGHT PARENTHESIS
      );
    }

    /**
     * @brief Classifies any parenthesis units (left or right).
     *
     * @return true if current input unit is a parenthesis.
     */
    [[nodiscard]] inline constexpr bool is_parenthesis() const noexcept {
      return is_left_parenthesis() || is_right_parenthesis();
    }

    /**
     * @brief Classifies printable ASCII units.
     *
     * ASCII range 0x20-0x7E (' ' through '~') that can pass through unchanged.
     *
     * @return true if current input unit is in the printable ASCII range.
     */
    [[nodiscard]] inline constexpr bool is_printable_ascii() noexcept {
      auto c = _input[0];

      const auto is_printable = c >= 0x20 && c <= 0x7E;

      // Pass through printable ASCII characters unchanged.
      if (is_printable) [[likely]] {
        *_output++ = static_cast<char>(c);
      }

      return is_printable;
    }

    /**
     * @brief Inserts an opening parenthesis for an implicit argument and
     *        optonally process nexts two input units.
     *
     * @return false if the input has reached the end.
     */
    [[nodiscard]] inline constexpr bool start_implicit_argument() noexcept {
      if (_input + 1 == _end) [[unlikely]] {
        return false;
      }

      ++_input;
      if (is_left_parenthesis()) {
        if (_input + 1 == _end) [[unlikely]] {
          return false;
        }
      } else {
        --_input;
        ++_in_implicit_argument;
      }
      *_output++ = '(';

      ++_input;
      if (is_unary_minus_sign()) {
        if (_input + 1 == _end) [[unlikely]] {
          return false;
        }
        *_output++ = '-';
      } else {
        --_input;
      }

      ++_input;
      if (is_implicit_function()) {
        return false;
      } else {
        --_input;
      }

      return true;
    }

    /**
     * @brief Checks if the current input unit marks the end of an implicit
     *        argument.
     *
     * @return true if the current input unit is a separator, operator,
     *         or left parenthesis.
     */
    [[nodiscard]] inline constexpr bool is_implicit_argument_end() noexcept {
      return is_separator() || is_operator() || is_left_parenthesis();
    }

    inline constexpr void finalize_implicit_argument() noexcept {
      do {
        --_in_implicit_argument;
        *_output++ = ')';
      } while (_in_implicit_argument);
    }

    inline constexpr void process_implicit_argument() noexcept {
      if (_in_implicit_argument) [[unlikely]] {
        if (is_implicit_argument_end()) {
          finalize_implicit_argument();
        }
      }
    }

    /**
     * @brief Inserts an opening parenthesis for a superscript if needed.
     */
    [[nodiscard]] inline constexpr void start_superscript() noexcept {
      if (!_in_superscript) [[unlikely]] {
        ++_in_superscript;

        _output = append(_output, "^(");
      }
    }

    [[nodiscard]] inline constexpr bool is_superscript_end() noexcept {
      return !is_superscript();
    }

    [[nodiscard]] inline constexpr bool process_superscript() noexcept {
      if (_in_superscript) [[unlikely]] {
        if (is_superscript_end()) {
          if (--_in_superscript) [[unlikely]] {
            return false;
          }

          *_output++ = ')';
        }
      }
      return true;
    }

    /**
     * @brief Processes implicit argument for ⏨ DECIMAL EXPONENT SYMBOL and
     *        inserts an opening parenthesis if needed.
     *
     * @return false if the _begin starts from ⏨ DECIMAL EXPONENT SYMBOL or
     *         the input has reached the end.
     */
    [[nodiscard]] inline constexpr bool
    start_decimal_exponent_implicit_argument() noexcept {
      if (++_input == _end) [[unlikely]] {
        --_input;
        return false;
      }

      _output = append(_output, "*10");

      if (is_superscript()) {
        --_input;
      } else {
        --_input;

        *_output++ = '^';

        return start_implicit_argument();
      }

      return true;
    }

    /**
     * @brief Normalization functor - the main processing engine.
     *
     * Processes the entire input string character-by-character, performing
     * Unicode-to-ASCII conversions and state machine management. This is
     * the primary normalization algorithm.
     *
     * **Algorithm Overview:**
     * 1. Try fast path for printable ASCII as fast as possible.
     * 2. Initialize superscript and implicit-argument state.
     * 3. Iterate through each UTF-16 code unit:
     *    a. Close active state when the current character marks a boundary.
     *    b. Pass through printable ASCII unchanged.
     *    c. Normalize separators, fullwidth forms, and subscripts.
     *    d. Dispatch special symbols through the switch statement.
     *    e. Fail stop at the first unsupported code unit.
     * 4 (optional). Closing any still-active superscript/argument state.
     *
     * **State Machines:**
     * - **Initial-superscript mode (bool only_superscript):**
     *   Keeps a leading superscript-only input unwrapped. It is cleared as soon
     *   as a non-superscript code unit is encountered.
     *
     * - **Superscript mode (bool in_superscript):**
     *   Activated by superscripts after ordinary input, generating a "^(...)"
     *   wrapper. Closed when a non-superscript character is encountered.
     *
     * - **Superscript parenthesis tracking (bool close_superscript):**
     *   Tracks ownership of an automatically generated opening parenthesis.
     *   Explicit superscript parentheses do not require an additional wrapper.
     *
     * - **Implicit argument mode (Length in_implicit_argument):**
     *   Tracks automatically inserted parentheses for implicit functions
     *   and decimal-exponent arguments.
     *
     * **Performance Characteristics:**
     * - Single-pass algorithm: O(n) where n is input length.
     * - No rescanning or arbitrary backtracking.
     * - Bounded local lookahead/lookbehind for parentheses, unary signs,
     *   and decimal-exponent context.
     * - Direct character-by-character output.
     * - Uses lookup tables and memcpy for multi-character replacements.
     *
     * @param buffer Output buffer for normalized ASCII string
     * @return Length of normalized output in bytes
     *
     * @note This function signature matches
     *       std::string::resize_and_overwrite's operation callback
     * @note The 'normalized' is set to the final count after input processing
     * @note Returns the count chars in the output buffer
     *
     * @note Processing stops at the first unsupported UTF-16 code unit and
     *       returns the successfully normalized prefix.
     */
    [[nodiscard]] inline auto operator()(char *__restrict buffer, size_t) {
      _input = _begin;
      _output = buffer;

      // Precheck input: if it not exist nor valid begin: return immediately.
      if (_begin == _end ||   // Empty input.
          is_superscript() || // First unit is superscript.
          _input[0] == 0x23E8 // First unit is ⏨ DECIMAL EXPONENT SYMBOL
      ) {
        [[unlikely]] goto fast_processing_end;
      }

      // Fast path for printable ASCII.
      do {
        if (!is_printable_ascii()) [[unlikely]] {
          goto full_processing;
        }
      } while (++_input != _end);

      // It is.
      [[likely]] goto fast_processing_end;

    full_processing:

      // Main processing loop - processes all input one by one unit.
      for (; _input != _end; ++_input) {

        // Exit superscript mode when encountering a non-superscript unit.
        if (!process_superscript()) {
          [[unlikely]] goto fast_processing_end;
        }

        process_implicit_argument();

        // Pass through printable ASCII characters unchanged
        if (is_printable_ascii()) [[likely]] {
          continue;
        }

        // Replace all separators with ASCII space
        if (is_separator()) {
          *_output++ = ' ';
          continue;
        }

        // Map subscript digits (₀-₉) directly to ASCII digits (0-9)
        if (_input[0] >= 0x2080 && _input[0] <= 0x2089) {
          *_output++ = static_cast<char>(_input[0] - 0x2050);
          continue;
        }

        // Map subscript letters (ₐₑₒₓₔₕₖₗₘₙₚₛₜ) via lookup table
        if (_input[0] >= 0x2090 && _input[0] <= 0x209C &&
            _input[0] != 0x2094 /* ₔ LATIN SUBSCRIPT SMALL LETTER SCHWA */) {
          *_output++ = "aeox?hklmnpst"[_input[0] - 0x2090];
          continue;
        }

        // Map fullwidth forms directly to ASCII
        if (_input[0] >= 0xFF01 && _input[0] <= 0xFF5E) {
          *_output++ = static_cast<char>(_input[0] - 0xFEE0);
          continue;
        }

        // Dispatch to appropriate handler for other characters
        switch (_input[0]) {
        // Operators - ANSI and Unicode (Small and Subscripts)

        // Plus sign variants
        case 0x2064: // ⁤ INVISIBLE PLUS
        case 0x208A: // ₊ SUBSCRIPT PLUS SIGN
        case 0xFE62: // ﹢ SMALL PLUS SIGN
          *_output++ = '+';
          break;

        // Minus sign variants
        case 0x208B: // ₋ SUBSCRIPT MINUS SIGN
        case 0x2212: // − MINUS SIGN
        case 0xFE63: // ﹣ SMALL HYPHEN-MINUS
          *_output++ = '-';
          break;

        // Division sign variants
        case 0xF7:   // ÷ ANSI DIVISION SIGN
        case 0x2044: // ⁄ FRACTION SLASH
        case 0x2215: // ∕ DIVISION SLASH
          *_output++ = '/';
          break;

        // Multiplication sign variants
        case 0xB7:   // · ANSI MIDDLE DOT
        case 0xD7:   // × ANSI MULTIPLICATION SIGN
        case 0x204E: // ⁎ LOW ASTERISK
        case 0x2062: // ⁢ INVISIBLE TIMES
        case 0x2217: // ∗ ASTERISK OPERATOR
        case 0x2219: // ∙ BULLET OPERATOR
        case 0x22C5: // ⋅ DOT OPERATOR
        case 0xFE61: // ﹡ SMALL ASTERISK
          *_output++ = '*';
          break;
#ifdef CALC_USED_EQUALS_OPERATORS
        // TODO
        // https://www.fileformat.info/info/unicode/category/Sm/list.htm
        // Relational Operators
        case 0x2260: // ≠ NOT EQUAL TO
          _output = append(_output, "!=");
          break;

        case 0x2261: // ≡ IDENTICAL TO
          _output = append(_output, "==");
          break;

        case 0x2264: // ≤ LESS-THAN OR EQUAL TO
          _output = append(_output, "<=");
          break;

        case 0x2265: // ≥ GREATER-THAN OR EQUAL TO
          _output = append(_output, ">=");
          break;

        case 0x2243: // ≃ ASYMPTOTICALLY EQUAL TO
        case 0x2245: // ≅ APPROXIMATELY EQUAL TO
        case 0x2248: // ≈ ALMOST EQUAL TO
          _output = append(_output, "~=");
          break;
#endif
        case 0xB0: // ° DEGREE SIGN
          _output = append(_output, "*pi/180");
          break;

        // Fractions - ANSI
        case 0xBC: // ¼ VULGAR FRACTION ONE QUARTER
          _output = append(_output, "1/4");
          break;

        case 0xBD: // ½ VULGAR FRACTION ONE HALF
          _output = append(_output, "1/2");
          break;

        case 0xBE: // ¾ VULGAR FRACTION THREE QUARTERS
          _output = append(_output, "3/4");
          break;

        // Fractions - Unicode
        case 0x2150: // ⅐ VULGAR FRACTION ONE SEVENTH
          _output = append(_output, "1/7");
          break;

        case 0x2151: // ⅑ VULGAR FRACTION ONE NINTH
          _output = append(_output, "1/9");
          break;

        case 0x2152: // ⅒ VULGAR FRACTION ONE TENTH
          _output = append(_output, "1/10");
          break;

        case 0x2153: // ⅓ VULGAR FRACTION ONE THIRD
          _output = append(_output, "1/3");
          break;

        case 0x2154: // ⅔ VULGAR FRACTION TWO THIRDS
          _output = append(_output, "2/3");
          break;

        case 0x2155: // ⅕ VULGAR FRACTION ONE FIFTH
          _output = append(_output, "1/5");
          break;

        case 0x2156: // ⅖ VULGAR FRACTION TWO FIFTHS
          _output = append(_output, "2/5");
          break;

        case 0x2157: // ⅗ VULGAR FRACTION THREE FIFTHS
          _output = append(_output, "3/5");
          break;

        case 0x2158: // ⅘ VULGAR FRACTION FOUR FIFTHS
          _output = append(_output, "4/5");
          break;

        case 0x2159: // ⅙ VULGAR FRACTION ONE SIXTH
          _output = append(_output, "1/6");
          break;

        case 0x215A: // ⅚ VULGAR FRACTION FIVE SIXTHS
          _output = append(_output, "5/6");
          break;

        case 0x215B: // ⅛ VULGAR FRACTION ONE EIGHTH
          _output = append(_output, "1/8");
          break;

        case 0x215C: // ⅜ VULGAR FRACTION THREE EIGHTHS
          _output = append(_output, "3/8");
          break;

        case 0x215D: // ⅝ VULGAR FRACTION FIVE EIGHTHS
          _output = append(_output, "5/8");
          break;

        case 0x215E: // ⅞ VULGAR FRACTION SEVEN EIGHTHS
          _output = append(_output, "7/8");
          break;

        case 0x215F: // ⅟ FRACTION NUMERATOR ONE
          _output = append(_output, "1/");
          break;

        case 0x2189: // ↉ VULGAR FRACTION ZERO THIRDS
          _output = append(_output, "0/3");
          break;

        // Parentheses - Unicode subscript and small forms
        case 0x208D: // ₍ SUBSCRIPT LEFT PARENTHESIS
        case 0xFE59: // ﹙ SMALL LEFT PARENTHESIS
          *_output++ = '(';
          break;

        case 0x208E: // ₎ SUBSCRIPT RIGHT PARENTHESIS
        case 0xFE5A: // ﹚ SMALL RIGHT PARENTHESIS
          *_output++ = ')';
          break;

        // Comma variants
        case 0xFE50: // ﹐ SMALL COMMA
          *_output++ = ',';
          break;

        // Full stop variants
        case 0xFE52: // ﹒ SMALL FULL STOP
          *_output++ = '.';
          break;

        // Mathematical constants - Greek letters and special forms
        case 0x03C0: // π GREEK SMALL LETTER PI
          _output = append(_output, "pi");
          break;

        case 0x03C4: // τ GREEK SMALL LETTER TAU
          _output = append(_output, "(2*pi)");
          break;

        case 0x03C6: // φ GREEK SMALL LETTER PHI
        case 0x03D5: // ϕ GREEK PHI SYMBOL
          _output = append(_output, "phi");
          break;

        case 0x2147: // ⅇ Double-struck italic e (charge)
          _output = append(_output, "e_atomic");
          break;

        case 0x0393: // Γ GREEK CAPITAL LETTER GAMMA
        case 0x03B3: // γ GREEK SMALL LETTER GAMMA
          _output = append(_output, "gamma");
          break;

        case 0x03B1: // α GREEK SMALL LETTER ALPHA
          _output = append(_output, "alpha");
          break;

        case 0x03B6: // ζ GREEK SMALL LETTER ZETA
          _output = append(_output, "riemann_zeta");
          break;

        case 0xB5:   // µ ANSI MICRO SIGN
        case 0x03BC: // μ GREEK SMALL LETTER MU
          _output = append(_output, "mu");
          break;

        case 0x03C3: // σ GREEK SMALL LETTER SIGMA
          _output = append(_output, "sigma");
          break;

        case 0x03D0: // ϐ GREEK BETA SYMBOL
        case 0x03B2: // β GREEK SMALL LETTER BETA
        case 0xA7B5: // β LATIN SMALL LETTER BETA
          _output = append(_output, "beta");
          break;

        case 0x221E: // ∞ INFINITY
          _output = append(_output, "inf");
          break;

        case 0x212F: // ℯ SCRIPT SMALL E
          *_output++ = 'e';
          break;

        // Physical constants
        case 0x0190: // Ɛ LATIN CAPITAL LETTER OPEN E
        case 0x2107: // ℇ EULER CONSTANT
          _output = append(_output, "E");
          break;

        case 0x210E: // ℎ PLANCK CONSTANT
          *_output++ = 'h';
          break;

        case 0x210F: // ℏ PLANCK CONSTANT OVER TWO PI (H-BAR)
          _output = append(_output, "hbar");
          break;

        case 0x03B5: // ε GREEK SMALL LETTER EPSILON
          _output = append(_output, "epsilon");
          break;

#define START_IMPLICIT_ARGUMENT                                                \
  if (!start_implicit_argument()) {                                            \
    [[unlikely]] goto fast_processing_end;                                     \
  }

        // Special case: it's not superscript nor function, but it start an
        // implicit argument for the decimal exponent
        case 0x23E8: // ⏨ DECIMAL EXPONENT SYMBOL
          if (!start_decimal_exponent_implicit_argument()) {
            [[unlikely]] goto fast_processing_end;
          }
          break;
#ifdef CALC_USED_EQUALS_OPERATORS
          // TODO: do we need function to handle this?
        case 0xB1:   // ± PLUS-MINUS SIGN
        case 0x2213: // ∓ MINUS-OR-PLUS SIGN
          append("PM");
          START_IMPLICIT_ARGUMENT
          break;
#endif
        // Unicode mathematical function symbols
        case 0x221A: // √ SQUARE ROOT
        case 0x23B7: // ⎷ RADICAL SYMBOL BOTTOM
          _output = append(_output, "sqrt");
          START_IMPLICIT_ARGUMENT
          break;

        case 0x221B: // ∛ CUBE ROOT
          _output = append(_output, "cbrt");
          START_IMPLICIT_ARGUMENT
          break;

        case 0x221C: // ∜ FOURTH ROOT
          _output = append(_output, "qdrt");
          START_IMPLICIT_ARGUMENT
          break;

        // CJK compatibility functions - Square symbol notations
        case 0x33D1: // ㏑ SQUARE LN
          _output = append(_output, "ln");
          START_IMPLICIT_ARGUMENT
          break;

        case 0x33D2: // ㏒ SQUARE LOG
          _output = append(_output, "log");
          START_IMPLICIT_ARGUMENT
          break;

#undef START_IMPLICIT_ARGUMENT

        // Astronomical symbols - Planets and celestial bodies
        case 0x2609: // ☉ SUN
          _output = append(_output, "_sun");
          break;

        case 0x263D: // ☽ FIRST QUARTER MOON
        case 0x263E: // ☾ LAST QUARTER MOON
          _output = append(_output, "_moon");
          break;

        case 0x263F: // ☿ MERCURY
          _output = append(_output, "_mercury");
          break;

        case 0x2640: // ♀ FEMALE SIGN
          _output = append(_output, "_venus");
          break;

        case 0x2641: // ♁ EARTH
          _output = append(_output, "_earth");
          break;

        case 0x2642: // ♂ MALE SIGN
          _output = append(_output, "_mars");
          break;

        case 0x2643: // ♃ JUPITER
          _output = append(_output, "_jupiter");
          break;

        case 0x2644: // ♄ SATURN
          _output = append(_output, "_saturn");
          break;

        case 0x2645: // ♅ URANUS
        case 0x26E2: // ⛢ ASTRONOMICAL SYMBOL FOR URANUS
          _output = append(_output, "_uranus");
          break;

        case 0x2646: // ♆ NEPTUNE
          _output = append(_output, "_neptune");
          break;

        case 0x2647: // ♇ PLUTO
          _output = append(_output, "_pluto");
          break;

        // CJK compatibility astronomical units
        case 0x3373: // ㍳ SQUARE AU (Astronomical Unit)
          _output = append(_output, "*au");
          break;

        case 0x3376: // ㍶ SQUARE PC (Parsec)
          _output = append(_output, "*pc");
          break;

        // Superscript ANSI digits
        case 0xB2: // ² SUPERSCRIPT TWO
          start_superscript();
          *_output++ = '2';
          break;

        case 0xB3: // ³ SUPERSCRIPT THREE
          start_superscript();
          *_output++ = '3';
          break;

        case 0xB9: // ¹ SUPERSCRIPT ONE
          start_superscript();
          *_output++ = '1';
          break;
#ifdef CALC_TEST_EQUATION_SOLVER
        // Superscript Unicode letter
        case 0x2071: // ⁱ SUPERSCRIPT LATIN SMALL LETTER I
          start_superscript();
          *_output++ = 'i';
          break;
#endif
        // case 0x2072: // not assigened.
        // case 0x2073: // not assigened.

        // Superscript Unicode digits
        case 0x2070: // ⁰ SUPERSCRIPT ZERO
        case 0x2074: // ⁴ SUPERSCRIPT FOUR
        case 0x2075: // ⁵ SUPERSCRIPT FIVE
        case 0x2076: // ⁶ SUPERSCRIPT SIX
        case 0x2077: // ⁷ SUPERSCRIPT SEVEN
        case 0x2078: // ⁸ SUPERSCRIPT EIGHT
        case 0x2079: // ⁹ SUPERSCRIPT NINE
          start_superscript();
          *_output++ = '0' + static_cast<char>(_input[0] - 0x2070);
          break;

        // Superscript Unicode arithmetic operators
        case 0x207A: // ⁺ SUPERSCRIPT PLUS SIGN
          start_superscript();
          *_output++ = '+';
          break;

        case 0x207B: // ⁻ SUPERSCRIPT MINUS SIGN
          start_superscript();
          *_output++ = '-';
          break;
#ifdef CALC_USED_EQUALS_OPERATORS
        case 0x207C: // ⁼ SUPERSCRIPT EQUALS SIGN
          start_superscript();
          *_output++ = '=';
          break;
#endif
          // Superscript Unicode parentheses.
          // Should be in pairs and first should be always left

        case 0x207D: // ⁽ SUPERSCRIPT LEFT PARENTHESIS
          start_superscript();
          ++_in_superscript;
          *_output++ = '(';
          break;

        case 0x207E: // ⁾ SUPERSCRIPT RIGHT PARENTHESIS
          start_superscript();
          --_in_superscript;
          *_output++ = ')';
          break;
#ifdef CALC_TEST_EQUATION_SOLVER
        // Superscript Unicode letter
        case 0x207F: // ⁿ SUPERSCRIPT LATIN SMALL LETTER N
          start_superscript();
          *_output++ = 'n';
          break;
#endif

#undef START_SUPERSCRIPT

        // Unknown character - abort processing
        default:
          [[unlikely]] goto fast_processing_end;
        }
      }

      // Finalize state machines for superscript and implicit argument
      if (!process_superscript()) {
        [[unlikely]] goto fast_processing_end;
      }
      if (_in_implicit_argument) [[unlikely]] {
        finalize_implicit_argument();
      }

    fast_processing_end:
      _normalized = static_cast<Length>(_input - _begin);

      return static_cast<size_t>(_output - buffer);
    } // namespace GUI
  };
};

} // namespace GUI

#endif

#endif
