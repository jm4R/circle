#include "private/markdown_document.hpp"

#include <catch2/catch.hpp>

#include <string>
#include <vector>

using namespace circle::detail;
using type = markdown_block_type;
using style = markdown_style;

namespace {

markdown_inlines inlines(const std::string& source)
{
    const auto blocks = parse_markdown(source);
    REQUIRE(blocks.size() == 1);
    REQUIRE(blocks[0].type == type::paragraph);
    return blocks[0].content;
}

std::string repeat(const std::string& value, int count)
{
    std::string result;
    for (int i = 0; i < count; ++i)
    {
        result += value;
    }
    return result;
}

} // namespace

TEST_CASE("Markdown emphasis gives styled spans", "[markdown]")
{
    CHECK(inlines("a **b** *c* ~~d~~ `e`") ==
          markdown_inlines{{"a "},
                           {"b", style::bold},
                           {" "},
                           {"c", style::italic},
                           {" "},
                           {"d", style::strikeout},
                           {" "},
                           {"e", style::code}});
    CHECK(inlines("***both*** **a *b* c**") ==
          markdown_inlines{{"both", style::bold | style::italic},
                           {" "},
                           {"a ", style::bold},
                           {"b", style::bold | style::italic},
                           {" c", style::bold}});
    CHECK(inlines("snake_case_name and 2 * 3 * 4") ==
          markdown_inlines{{"snake_case_name and 2 * 3 * 4"}});
    CHECK(inlines("\\*plain\\* `**code**` ``a`b``") ==
          markdown_inlines{{"*plain* "},
                           {"**code**", style::code},
                           {" "},
                           {"a`b", style::code}});
    CHECK(inlines("**not closed") == markdown_inlines{{"**not closed"}});
}

TEST_CASE("Markdown links keep their target", "[markdown]")
{
    CHECK(inlines("see [the **docs**](a.md#b \"title\").") ==
          markdown_inlines{{"see "},
                           {"the ", style::none, "a.md#b"},
                           {"docs", style::bold, "a.md#b"},
                           {"."}});
    CHECK(inlines("[a][Ref], [ref] and [none]\n\n[ref]: <x y>") ==
          markdown_inlines{{"a", style::none, "x y"},
                           {", "},
                           {"ref", style::none, "x y"},
                           {" and [none]"}});
    CHECK(inlines("<https://a.b> (https://c.d/e_(f)).") ==
          markdown_inlines{
              {"https://a.b", style::none, "https://a.b"},
              {" ("},
              {"https://c.d/e_(f)", style::none, "https://c.d/e_(f)"},
              {")."}});
    CHECK(inlines("[![badge](i.svg)](page)") ==
          markdown_inlines{{"badge", style::none, "page"}});
}

TEST_CASE("Markdown line breaks, entities and tags", "[markdown]")
{
    CHECK(inlines("a\nb  \nc\\\nd<br>e") == markdown_inlines{{"a b\nc\nd\ne"}});
    CHECK(inlines("&lt;a&gt; &amp; &#x41; &unknown; a<b") ==
          markdown_inlines{{"<a> & A &unknown; a<b"}});
    CHECK(inlines("<p align=\"center\">text <!-- note --><b>bold</b></p>") ==
          markdown_inlines{{"text bold"}});
    CHECK(parse_markdown("<!-- a\n\nb -->\n").empty());
}

TEST_CASE("Markdown headings, rules and code blocks", "[markdown]")
{
    const auto blocks = parse_markdown("# One #\nTwo\n---\n***\n"
                                       "```cpp extra\n  a\n\n\tb\n```\n"
                                       "\n    indented\n    code\n");
    REQUIRE(blocks.size() == 5);
    CHECK(blocks[0].type == type::heading);
    CHECK(blocks[0].level == 1);
    CHECK(plain_text(blocks[0].content) == "One");
    CHECK(blocks[1].type == type::heading);
    CHECK(blocks[1].level == 2);
    CHECK(blocks[2].type == type::rule);
    CHECK(blocks[3].type == type::code);
    CHECK(blocks[3].language == "cpp");
    CHECK(blocks[3].code == "  a\n\n\tb");
    CHECK(blocks[4].code == "indented\ncode");
    CHECK(parse_markdown("\ta\n\t\tb")[0].code == "a\n\tb");
    CHECK(parse_markdown("> ```\n> \ta\n> ```")[0].children[0].code == "\ta");
    CHECK(
        parse_markdown("- ```\n  \ta\n  ```")[0].children[0].children[0].code ==
        "\ta");
    CHECK(parse_markdown("#not a heading")[0].type == type::paragraph);
    CHECK(parse_markdown("```\nnot closed")[0].code == "not closed");
}

TEST_CASE("Markdown lists nest and know their spacing", "[markdown]")
{
    const auto blocks = parse_markdown("- a\n  lazy\ncontinued\n"
                                       "  3. x\n  4. y\n"
                                       "- [x] b\n- [ ] c\n");
    REQUIRE(blocks.size() == 1);
    const auto& list = blocks[0];
    CHECK(list.type == type::list);
    CHECK_FALSE(list.ordered);
    CHECK(list.tight);
    REQUIRE(list.children.size() == 3);
    REQUIRE(list.children[0].children.size() == 1);

    const auto nested = parse_markdown("- a\n\n  3. x\n  4. y\n\n  end\n");
    REQUIRE(nested[0].children[0].children.size() == 3);
    CHECK_FALSE(nested[0].tight);
    CHECK(nested[0].children[0].children[1].ordered);
    CHECK(nested[0].children[0].children[1].start == 3);
    CHECK(nested[0].children[0].children[1].tight);

    CHECK_FALSE(list.children[0].task);
    CHECK(list.children[1].task);
    CHECK(list.children[1].checked);
    CHECK_FALSE(list.children[2].checked);
    CHECK(plain_text(list.children[2].children[0].content) == "c");

    CHECK_FALSE(parse_markdown("- a\n\n- b\n")[0].tight);
    // The space before the paragraph belongs to the outer list.
    CHECK_FALSE(parse_markdown("* a\n  * b\n\n  c\n")[0].tight);
    // A different marker starts another list.
    CHECK(parse_markdown("- a\n+ b\n").size() == 2);
    // A number in running text starts none.
    CHECK(parse_markdown("born in\n1984. End").size() == 1);
}

TEST_CASE("Markdown quotes contain blocks", "[markdown]")
{
    const auto blocks = parse_markdown("> # a\n> b\nlazy\n>\n> - c\n\nafter\n");
    REQUIRE(blocks.size() == 2);
    REQUIRE(blocks[0].type == type::quote);
    REQUIRE(blocks[0].children.size() == 3);
    CHECK(blocks[0].children[0].type == type::heading);
    CHECK(plain_text(blocks[0].children[1].content) == "b lazy");
    CHECK(blocks[0].children[2].type == type::list);
    // Code does not continue without the marker.
    CHECK(parse_markdown("> ```\n> a\nb\n").size() == 2);
}

TEST_CASE("Markdown tables", "[markdown]")
{
    const auto blocks = parse_markdown("text\n| a | b |c\n|:--|:-:|--:\n"
                                       "| `x \\| y` | 2 |\n"
                                       "1 | 2 | 3 | 4\n\nafter");
    REQUIRE(blocks.size() == 3);
    const auto& table = blocks[1];
    REQUIRE(table.type == type::table);
    CHECK(table.alignments == std::vector{markdown_alignment::left,
                                          markdown_alignment::center,
                                          markdown_alignment::right});
    REQUIRE(table.rows.size() == 3);
    CHECK(table.rows[1][0] == markdown_inlines{{"x | y", style::code}});
    CHECK(table.rows[1].size() == 3);
    CHECK(table.rows[1][2].empty());
    CHECK(table.rows[2].size() == 3);
}

TEST_CASE("Markdown line endings are equal", "[markdown]")
{
    for (const std::string end : {"\n", "\r\n", "\r"})
    {
        const auto blocks = parse_markdown("# a" + end + end + "b" + end + "c");
        REQUIRE(blocks.size() == 2);
        CHECK(plain_text(blocks[1].content) == "b c");
    }
    CHECK(parse_markdown("").empty());
}

TEST_CASE("Markdown anchors are those of GitHub", "[markdown]")
{
    CHECK(markdown_anchor("Read-only `state`, and more!") ==
          "read-only-state-and-more");
    CHECK(markdown_anchor("snake_case ŻÓŁĆ") == "snake_case-żółć");
}

TEST_CASE("Malformed Markdown does not take quadratic time or recursion",
          "[markdown]")
{
    for (const std::string part :
         {">", "- ", "[", "[a](", "[a](<b", "*a_ ", "`` ` ", "<a ", "![[]("})
    {
        CAPTURE(part);
        CHECK_FALSE(parse_markdown(repeat(part, 20000) + "x").empty());
    }
}
