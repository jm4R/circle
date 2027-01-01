// Reads Markdown documents with the experimental markdown_view: a list of the
// headings beside the text, and links that lead to headings and other files.
//
// circle-markdown [file.md]

#include <circle/all.hpp>
#include <circle/experimental/markdown_view.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace circle;
using circle::experimental::markdown_view;

namespace {

constexpr const char* welcome = R"(# Markdown in Circle

This text is a `markdown_view`. Pass a file to read another document:

```sh
circle-markdown docs/user-guide.md
```

## What it shows

- **bold**, *italic*, ~~struck~~ and `code`
- [x] task lists
- [links](#tables) to headings, files and https://github.com/jm4R/circle
  1. and nested lists

> Quotes can hold all of this too.

## Tables

| Property | Type | Meaning |
| :--- | :---: | :--- |
| `text` | `std::string` | The document |
| `hovered_link` | `std::string` | Target of the link under the pointer |
)";

std::optional<std::string> read_file(const std::filesystem::path& path)
{
    std::ifstream file{path, std::ios::binary};
    if (!file)
    {
        return {};
    }
    return std::string{std::istreambuf_iterator<char>{file}, {}};
}

} // namespace

COMPONENT(item, contents_row)
{
    property<std::string> title;
    property<int> level{1};

    BODY(contents_row)
    {
        obj.implicit_height = 28;
        CHILD(label, caption)
        {
            anchors.fill(parent);
            obj.vertical_alignment = align_vcenter;
            anchors.left_margin =
                BIND((root->level, level), 10.0f + 14 * (level - 1));
            anchors.right_margin = 8;
            obj.elide = text::elide_right;
            obj.text = BIND_EQ(root->title);
        }
    }
};

COMPONENT(item, reader)
{
    property<bool> dark_theme{false};

private:
    DECLARE(label, status);
    DECLARE(list_view<markdown_view::heading>, contents);
    DECLARE(scroll_area, page);
    DECLARE(markdown_view, document);

    trackable<vector_model<markdown_view::heading>> headings;
    std::filesystem::path path;

    void show(const std::string& source)
    {
        document->text = source;
        page->content_y = 0;
        headings->reset(document->headings());
        contents->current_index = -1;
    }

    void go_to(const std::string& anchor)
    {
        if (const auto y = document->anchor_position(anchor))
        {
            const float end = *page->content_height - *page->height;
            page->content_y =
                std::clamp(*y + *document->y - 8, 0.0f, std::max(0.0f, end));
        }
    }

    void follow(const std::string& link)
    {
        const auto hash = std::min(link.find('#'), link.size());
        const auto file = link.substr(0, hash);
        if (link.find("://") != std::string::npos)
        {
            scene()->set_clipboard_text(link);
            status->text = "Copied " + link;
            return;
        }
        if (!file.empty() && !open((path.parent_path() / file).string()))
        {
            return;
        }
        if (hash < link.size())
        {
            go_to(link.substr(hash + 1));
        }
    }

public:
    bool open(const std::string& file)
    {
        const auto wanted = std::filesystem::path{file}.lexically_normal();
        const auto source = wanted.extension() == ".md"
                                ? read_file(wanted)
                                : std::optional<std::string>{};
        status->text = (source ? "" : "Cannot show ") + wanted.string();
        if (source)
        {
            path = wanted;
            show(*source);
        }
        return source.has_value();
    }

    BODY(reader)
    {
        CHILD(column_layout, shell)
        {
            anchors.fill(parent);
            anchors.margins = 12;
            obj.spacing = 10;

            CHILD(row_layout, toolbar)
            {
                obj.layout().fill_width = true;
                obj.layout().fill_height = false;
                CHILD(label, status)
                {
                    obj.layout().fill_width = true;
                    obj.layout().alignment = align_vcenter;
                    obj.elide = text::elide_middle;
                }
                CHILD(switch_control, theme_switch)
                {
                    obj.text = "Dark";
                    obj.toggled += [root, self = &obj]() mutable {
                        root->dark_theme = *self->checked;
                    };
                }
            }

            CHILD(row_layout, columns)
            {
                obj.layout().fill_width = true;
                obj.layout().fill_height = true;
                obj.spacing = 12;

                CHILD(list_view<markdown_view::heading>, contents)
                {
                    obj.layout().preferred_width = 240;
                    obj.layout().fill_width = false;
                    obj.layout().fill_height = true;
                    obj.clip = true;
                    obj.cell_size = 28;
                    obj.highlight_move_duration = 0;
                    obj.set_highlight<highlight>();
                    obj.template set_delegate<contents_row>(
                        [root](contents_row& row, property<int>& index,
                               property<markdown_view::heading>& data) {
                            row.title = BIND((data, it), it.text);
                            row.level = BIND((data, it), it.level);
                            row.add<tap_handler>()->tapped +=
                                [root, &index, &data]() mutable {
                                    root->contents->current_index = *index;
                                    root->go_to(data->anchor);
                                };
                        });
                    obj.set_model(root->headings);
                }

                CHILD(scroll_area, page)
                {
                    obj.layout().fill_width = true;
                    obj.layout().fill_height = true;
                    CHILD(markdown_view, document)
                    {
                        obj.x = 8;
                        obj.y = 8;
                        // Leaves room for the scroll bar.
                        obj.width = BIND((root->page->width, width),
                                         std::max(0.0f, width - 32));
                        obj.link_activated +=
                            [root](const std::string& link) mutable {
                                root->follow(link);
                            };
                    }
                    obj.content_width = BIND_EQ(obj.width);
                    obj.content_height =
                        BIND((document->implicit_height, height), height + 16);
                }
            }
        }
        root->show(welcome);
    }

private:
    struct highlight : rectangle
    {
    protected:
        void on_theme_changed() override { color = resolved_theme().selection; }
    };
};

int main(int argc, char* argv[])
{
    application app;
    circle::window main_window{1000, 720};
    main_window.title = "Markdown";
    auto view = main_window.content_item()->add<reader>();
    view->anchors.fill(view->parent());
    view->dark_theme.value_changed() += [&](bool dark) {
        main_window.theme = dark ? dark_theme() : light_theme();
    };
    if (argc > 1)
    {
        view->open(argv[1]);
    }
    main_window.show();
    return app.exec();
}
