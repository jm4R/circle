// The controls of Circle, each with its properties to change and the code for
// what is shown. Runs on the desktop and in a browser, where the address of the
// page ends with the control: gallery.html#slider.
//
// circle-gallery [control]

#include "pages.hpp"

#include <circle/all.hpp>

#include <algorithm>
#include <cctype>
#include <memory>
#include <string>

#ifdef __EMSCRIPTEN__
#    include <cstdlib>
#    include <emscripten/em_js.h>
#    include <emscripten/em_macros.h>
#endif

using namespace circle;

namespace {

constexpr unit wide_enough = 760;

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](char letter) {
        return static_cast<char>(
            std::tolower(static_cast<unsigned char>(letter)));
    });
    return text;
}

bool matches(const gallery_page& page, const std::string& wanted)
{
    return lower(page.name + " " + page.category + " " + page.keywords + " " +
                 page.summary)
               .find(lower(wanted)) != std::string::npos;
}

} // namespace

// What belongs to the control that is shown.
COMPONENT(column_layout, page_view)
{
    property<bool> wide{true};

    DECLARE(frame, stage);
    DECLARE(grid_layout, options);

    void show(const gallery_page& page)
    {
        bench = std::make_unique<workbench>(*stage->content_item(), *options);
        page.build(*bench);
        code->text = BIND_EQ(bench->code);
        events->text = BIND((bench->last_event, event),
                            event.empty() ? std::string{} : "Signal: " + event);
    }

private:
    DECLARE(label, events);
    DECLARE(text_area, code);
    std::unique_ptr<workbench> bench;

public:
    // The items that the workbench refers to are children.
    ~page_view() override { bench.reset(); }

    BODY(page_view)
    {
        obj.spacing = 12;
        CHILD(frame, stage)
        {
            obj.layout().fill_width = true;
            obj.layout().preferred_height = 260;
            obj.clip = true;
        }
        CHILD(label, events)
        {
            obj.layout().fill_width = true;
            obj.layout().preferred_height = 20;
            obj.elide = text::elide_right;
        }
        CHILD(grid_layout, details)
        {
            obj.layout().fill_width = true;
            obj.columns = BIND((root->wide, wide), wide ? 2 : 1);
            obj.column_spacing = obj.row_spacing = 12;
            CHILD(group_box, properties)
            {
                obj.title = "Properties";
                obj.layout().fill_width = true;
                obj.layout().preferred_width = 300;
                obj.layout().alignment = align_top;
                CHILD(grid_layout, options)
                {
                    obj.width = BIND_EQ(parent->width);
                    obj.columns = 2;
                    obj.column_spacing = 12;
                    obj.row_spacing = 6;
                }
            }
            CHILD(group_box, source)
            {
                obj.title = "Code";
                obj.layout().fill_width = true;
                obj.layout().preferred_width = 300;
                obj.layout().alignment = align_top;
                CHILD(column_layout, lines)
                {
                    obj.width = BIND_EQ(parent->width);
                    obj.spacing = 8;
                    CHILD(scroll_area, code_view)
                    {
                        obj.layout().fill_width = true;
                        CHILD(text_area, code)
                        {
                            obj.read_only = true;
                        }
                        // Room for the horizontal scroll bar.
                        obj.layout().preferred_height =
                            BIND((root->code->implicit_height, height),
                                 std::min(height + 10, unit{320}));
                    }
                    CHILD(button, copy)
                    {
                        obj.text = "Copy";
                        obj.layout().fill_width = false;
                        obj.clicked += SLOT
                        {
                            root->scene()->set_clipboard_text(
                                *root->code->text);
                        };
                    }
                }
            }
        }
    }
};

COMPONENT(item, gallery)
{
    property<bool> dark_theme{false};
    property<bool> wide{true};
    // Name of the control that is shown.
    property<std::string> shown;

private:
    DECLARE(pane, navigation);
    DECLARE(text_field, search);
    DECLARE(list_view<const gallery_page*>, names);
    DECLARE(label, title);
    DECLARE(label, summary);
    DECLARE(scroll_area, content);

    // The list takes the place of the page when there is no room for both.
    property<bool> choosing{false};
    trackable<vector_model<const gallery_page*>> found;
    ptr<page_view> page;

    void find()
    {
        std::vector<const gallery_page*> pages;
        for (const auto& candidate : gallery_pages())
        {
            if (matches(candidate, *search->text))
            {
                pages.push_back(&candidate);
            }
        }
        found->reset(std::move(pages));
        mark_shown();
    }

    void mark_shown()
    {
        const auto& pages = found->data();
        const auto place =
            std::ranges::find(pages, *shown, &gallery_page::name);
        names->current_index =
            place == pages.end() ? -1 : static_cast<int>(place - pages.begin());
    }

    void open(const std::string& name)
    {
        const auto& pages = gallery_pages();
        const auto place = std::ranges::find(pages, name, &gallery_page::name);
        if (place == pages.end())
        {
            return;
        }
        title->text = place->name;
        summary->text = place->summary;
        page.reset();
        page = make_ptr<page_view>();
        content->add(page);
        // Beside the scroll bar.
        page->width =
            BIND((content->flickable_item()->width, width), width - 14);
        page->wide = BIND_EQ(wide);
        page->show(*place);
        content->content_y = 0;
        mark_shown();
    }

public:
    BODY(gallery)
    {
        obj.wide = BIND((root->width, width), width >= wide_enough);

        CHILD(pane, navigation)
        {
            anchors.set_left(parent, anchors::left);
            anchors.set_top(parent, anchors::top);
            anchors.set_bottom(parent, anchors::bottom);
            obj.width = BIND((root->wide, wide), (root->width, width),
                             wide ? 230 : width);
            obj.visible = BIND((root->wide, wide), (root->choosing, choosing),
                               wide || choosing);
            CHILD(column_layout, entries)
            {
                anchors.fill(parent);
                obj.spacing = 10;
                CHILD(text_field, search)
                {
                    obj.layout().fill_width = true;
                    obj.placeholder_text = "Search";
                    obj.text_edited += SLOT
                    {
                        root->find();
                    };
                    obj.accepted += SLOT
                    {
                        if (root->found->size() > 0)
                        {
                            root->shown = root->found->at(0)->name;
                            root->choosing = false;
                        }
                    };
                }
                CHILD(list_view<const gallery_page*>, names)
                {
                    obj.layout().fill_width = true;
                    obj.layout().fill_height = true;
                    obj.clip = true;
                    obj.active_focus_on_tab = true;
                    obj.highlight_move_duration = 0;
                    obj.template set_highlight<highlight>();
                    obj.template set_section<label>(
                        [](const gallery_page* page) { return page->category; },
                        [](label& it, property<std::string>& category) {
                            it.text = BIND_EQ(category);
                            it.font.weight = font_weight::bold;
                        });
                    obj.template set_delegate<item>(
                        [root](item& row, property<int>&,
                               property<const gallery_page*>& page) mutable {
                            row.implicit_height = 30;
                            auto caption = row.add<label>();
                            caption->x = 12;
                            caption->y = 6;
                            caption->text =
                                BIND((page, it), it ? it->name : std::string{});
                            row.add<tap_handler>()->tapped +=
                                [root, &page]() mutable {
                                    root->choosing = false;
                                    root->shown = (*page)->name;
                                };
                        });
                    obj.set_model(root->found);
                    // Arrow keys open the pages, too.
                    obj.key_pressed += [root](key_event& ev) mutable {
                        if (ev.key == key_code::return_key)
                        {
                            root->choosing = false;
                            ev.accepted = true;
                        }
                    };
                    obj.current_index.value_changed() +=
                        [root](int index) mutable {
                            if (index >= 0 && root->names->active_focus)
                            {
                                root->shown = root->found->at(index)->name;
                            }
                        };
                    CHILD(scroll_indicator, position)
                    {
                    }
                    obj.template attached<scroll_indicator_attached>()
                        .vertical = position;
                }
            }
        }

        CHILD(column_layout, main)
        {
            anchors.fill(parent);
            anchors.margins = 16;
            anchors.left_margin =
                BIND((root->wide, wide), wide ? unit{230 + 16} : unit{16});
            obj.visible = BIND((root->wide, wide), (root->choosing, choosing),
                               wide || !choosing);
            obj.spacing = 10;
            CHILD(row_layout, heading)
            {
                obj.layout().fill_width = true;
                obj.layout().fill_height = false;
                obj.spacing = 10;
                CHILD(button, choose)
                {
                    obj.text = "Controls";
                    obj.visible = BIND((root->wide, wide), !wide);
                    obj.clicked += SLOT
                    {
                        root->choosing = true;
                    };
                }
                CHILD(label, title)
                {
                    obj.layout().fill_width = true;
                    obj.layout().alignment = align_vcenter;
                    obj.elide = text::elide_right;
                    obj.font.pixel_size = 24;
                    obj.font.weight = font_weight::bold;
                }
                CHILD(switch_control, dark)
                {
                    obj.text = "Dark";
                    obj.layout().alignment = align_vcenter;
                    obj.checked = BIND_EQ(root->dark_theme);
                    obj.toggled += [root, self = &obj]() mutable {
                        root->dark_theme = *self->checked;
                    };
                }
            }
            CHILD(label, summary)
            {
                obj.layout().fill_width = true;
                obj.wrap_mode = text::word_wrap;
            }
            CHILD(scroll_area, content)
            {
                obj.layout().fill_width = true;
                obj.layout().fill_height = true;
            }
        }

        root->find();
        obj.shown.value_changed() +=
            [root](const std::string& name) mutable { root->open(name); };
    }

private:
    struct highlight : rectangle
    {
    protected:
        void on_theme_changed() override
        {
            radius = resolved_theme().corner_radius;
            color = resolved_theme().selection;
        }
    };
};

#ifdef __EMSCRIPTEN__
namespace {

tracking_ptr<gallery> browser_view;

// The control named in the address, or an empty text.
EM_JS(char*, address_control, (), { return stringToNewUTF8(decodeURIComponent(location.hash.slice(1)));
});

EM_JS(void, set_address_control, (const char* name), {
    var address = "#" + UTF8ToString(name);
    if (location.hash != address)
    {
        history.pushState(null, "", address);
    }
});

EM_JS(bool, browser_prefers_dark, (), { return matchMedia("(prefers-color-scheme: dark)").matches;
});

EM_JS(void, watch_address, (), {
    addEventListener("popstate", function() { _gallery_address_changed(); });
});

void open_address()
{
    char* name = address_control();
    if (browser_view && *name)
    {
        browser_view->shown = name;
    }
    std::free(name);
}

} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void gallery_address_changed()
{
    open_address();
}
#endif

int main(int argc, char* argv[])
{
    application app;
    circle::window main_window{1060, 740};
    main_window.title = "Circle gallery";
    auto view = main_window.content_item()->add<gallery>();
    view->anchors.fill(view->parent());
    view->dark_theme.value_changed() += [&](bool dark) {
        main_window.theme = dark ? dark_theme() : light_theme();
    };
    view->shown = "button";
    if (argc > 1)
    {
        view->shown = argv[1];
    }
#ifdef __EMSCRIPTEN__
    view->dark_theme = browser_prefers_dark();
    browser_view = view;
    open_address();
    view->shown.value_changed() +=
        [](const std::string& name) { set_address_control(name.c_str()); };
    watch_address();
#endif
    main_window.show();
    return app.exec();
}
