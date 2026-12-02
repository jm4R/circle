#include <circle/validator.hpp>

#include <circle/diagnostics.hpp>
#include <circle/utils/utf8.hpp>

#include "private/partial_regex.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <string>

namespace circle {

namespace {

bool is_digit(char value)
{
    return value >= '0' && value <= '9';
}

int digit_count(long long value)
{
    int count = 1;
    for (value = std::llabs(value); value >= 10; value /= 10)
    {
        ++count;
    }
    return count;
}

} // namespace

void validator::fixup(std::string& /*input*/) const {}

int_validator::int_validator()
{
    bottom.value_changed() += [this] { changed(); };
    top.value_changed() += [this] { changed(); };
}

validator::state_t int_validator::validate(std::string& input,
                                           int& /*position*/) const
{
    if (input.empty())
    {
        return intermediate;
    }
    const bool starts_with_minus = input.front() == '-';
    const bool starts_with_plus = input.front() == '+';
    if (*bottom >= 0 && starts_with_minus)
    {
        return invalid;
    }
    if (*top < 0 && starts_with_plus)
    {
        return invalid;
    }
    const std::size_t sign = starts_with_minus || starts_with_plus ? 1 : 0;
    if (input.size() == sign)
    {
        return intermediate;
    }
    for (std::size_t i = sign; i < input.size(); ++i)
    {
        if (!is_digit(input[i]))
        {
            return invalid;
        }
    }
    errno = 0;
    char* end = nullptr;
    const long long entered = std::strtoll(input.c_str(), &end, 10);
    if (errno == ERANGE)
    {
        return invalid;
    }
    if (entered >= *bottom && entered <= *top)
    {
        return acceptable;
    }
    // QIntValidator: an out-of-range value stays intermediate while it has
    // no more characters than the bound it overshoots, so it can still be
    // edited into range.
    const auto digits = [](long long bound) {
        return bound == 0 ? std::size_t{1}
                          : std::to_string(bound < 0 ? -bound : bound).size();
    };
    if (entered >= 0)
    {
        return entered > *top && -entered < *bottom &&
                       input.size() > digits(*top)
                   ? invalid
                   : intermediate;
    }
    return entered < *bottom && input.size() > digits(*bottom) ? invalid
                                                               : intermediate;
}

double_validator::double_validator()
{
    bottom.value_changed() += [this] { changed(); };
    top.value_changed() += [this] { changed(); };
    decimals.value_changed() += [this] { changed(); };
    notation.value_changed() += [this] { changed(); };
}

validator::state_t double_validator::validate(std::string& input,
                                              int& /*position*/) const
{
    if (input.empty())
    {
        return intermediate;
    }
    std::size_t index = 0;
    if (input[index] == '-' || input[index] == '+')
    {
        if (input[index] == '-' && *bottom >= 0)
        {
            return invalid;
        }
        if (input[index] == '+' && *top < 0)
        {
            return invalid;
        }
        ++index;
    }
    int integer_digits = 0;
    int fraction_digits = 0;
    bool has_point = false;
    bool has_exponent = false;
    bool exponent_complete = true;
    for (; index < input.size(); ++index)
    {
        const char value = input[index];
        if (is_digit(value))
        {
            if (has_exponent)
            {
                exponent_complete = true;
            }
            else if (has_point)
            {
                ++fraction_digits;
            }
            else
            {
                ++integer_digits;
            }
        }
        else if (value == '.' && !has_point && !has_exponent)
        {
            has_point = true;
        }
        else if ((value == 'e' || value == 'E') && !has_exponent &&
                 *notation == scientific_notation &&
                 integer_digits + fraction_digits > 0)
        {
            has_exponent = true;
            exponent_complete = false;
            if (index + 1 < input.size() &&
                (input[index + 1] == '-' || input[index + 1] == '+'))
            {
                ++index;
            }
        }
        else
        {
            return invalid;
        }
    }
    if (fraction_digits > *decimals)
    {
        return invalid;
    }
    if (integer_digits + fraction_digits == 0 || !exponent_complete)
    {
        return intermediate;
    }
    char* end = nullptr;
    const double entered = std::strtod(input.c_str(), &end);
    if (std::isnan(entered))
    {
        return invalid;
    }
    if (entered >= *bottom && entered <= *top)
    {
        return acceptable;
    }
    if (*notation == standard_notation)
    {
        const double limit = std::max(std::abs(*bottom), std::abs(*top));
        if (std::isfinite(limit) && limit < 1e18)
        {
            // QDoubleValidator: the largest intermediate value has as many
            // integer digits as the widest bound, e.g. 999.99 for 100 and
            // two decimals.
            const double magnitude =
                std::pow(10.0, digit_count(static_cast<long long>(limit))) -
                std::pow(10.0, -*decimals);
            if (std::abs(entered) > magnitude)
            {
                return invalid;
            }
        }
    }
    return intermediate;
}

struct regular_expression_validator::compiled
{
    std::optional<detail::partial_regex> expression;
};

regular_expression_validator::regular_expression_validator()
    : compiled_{std::make_unique<compiled>()}
{
    regular_expression.value_changed() += [this](const std::string& pattern) {
        compiled_->expression = detail::partial_regex::compile(pattern);
        if (!compiled_->expression)
        {
            report_diagnostic({diagnostic_category::other,
                               "RegularExpressionValidator: unsupported or "
                               "invalid pattern \"" +
                                   pattern + "\"."});
        }
        changed();
    };
}

regular_expression_validator::~regular_expression_validator() = default;

validator::state_t regular_expression_validator::validate(std::string& input,
                                                          int& position) const
{
    if (regular_expression->empty())
    {
        return acceptable;
    }
    if (!compiled_->expression)
    {
        return input.empty() ? intermediate : invalid;
    }
    switch (compiled_->expression->match(input))
    {
    case detail::partial_regex::result::full:
        return acceptable;
    case detail::partial_regex::result::partial:
        return intermediate;
    case detail::partial_regex::result::no_match:
        break;
    }
    if (input.empty())
    {
        return intermediate;
    }
    position = utf8::utf16_length(input);
    return invalid;
}

} // namespace circle
