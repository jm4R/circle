#pragma once

#include <circle/export.hpp>

#include <circle/object.hpp>
#include <circle/read_only_property.hpp>

#include <limits>
#include <memory>
#include <string>

namespace circle {

// QML validators for text_input. Positions are UTF-16 units like QML. The
// numeric validators use the C locale: '.' decimal point, no group
// separators.
class CIRCLE_API validator : public object
{
public:
    enum state_t
    {
        invalid,
        intermediate,
        acceptable
    };

    // Emitted when a property changing the validation result changes.
    signal<> changed;

    virtual state_t validate(std::string& input, int& position) const = 0;
    // Attempts to turn intermediate input into acceptable input.
    virtual void fixup(std::string& input) const;
};

class CIRCLE_API int_validator : public validator
{
public: /*properties*/
    property<int> bottom{std::numeric_limits<int>::min()};
    property<int> top{std::numeric_limits<int>::max()};

public:
    int_validator();
    state_t validate(std::string& input, int& position) const override;
};

class CIRCLE_API double_validator : public validator
{
public:
    enum notation_t
    {
        standard_notation,
        scientific_notation
    };

public: /*properties*/
    property<double> bottom{-std::numeric_limits<double>::infinity()};
    property<double> top{std::numeric_limits<double>::infinity()};
    property<int> decimals{1000};
    property<notation_t> notation{scientific_notation};

public:
    double_validator();
    state_t validate(std::string& input, int& position) const override;
};

// Matches the whole input; a prefix of a possible match is intermediate.
// Supports the common ECMAScript/PCRE subset: literals, '.', classes, \d \w
// \s and their negations, groups, alternation and greedy quantifiers. An
// unsupported or malformed pattern makes every non-empty input invalid and is
// reported through report_diagnostic().
class CIRCLE_API regular_expression_validator : public validator
{
public: /*properties*/
    property<std::string> regular_expression;

public:
    regular_expression_validator();
    ~regular_expression_validator() override;
    state_t validate(std::string& input, int& position) const override;

private:
    struct compiled;
    std::unique_ptr<compiled> compiled_;
};

} // namespace circle
