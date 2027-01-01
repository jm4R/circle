// Uses only what an application gets from the installed package.
#include <circle/all.hpp>

#include <cstdio>
#include <string>

namespace {

struct track
{
    std::string name;
};

COMPONENT(circle::rectangle, playlist)
{
    DECLARE(circle::list_view<track>, view);

    BODY(playlist)
    {
        CHILD(circle::list_view<track>, view)
        {
            anchors.fill(parent);
        }
    }
};

} // namespace

int main()
{
    circle::application app;
    circle::window window{300, 200};
    circle::trackable<circle::vector_model<track>> tracks{
        std::vector<track>{{"one"}, {"two"}}};

    auto list = window.content_item()->add<playlist>();
    list->anchors.fill(window.content_item());
    list->view->set_delegate<circle::label>([](circle::label& row,
                                               circle::property<int>&,
                                               circle::property<track>& data) {
        row.text = BIND((data, value), value.name);
    });
    list->view->set_model(tracks);

    int painted{};
    auto chart = window.content_item()->add<circle::canvas>();
    chart->width = chart->height = 50;
    chart->paint += [&](circle::context_2d& ctx) {
        ++painted;
        ctx.fill_rect(0, 0, 10, 10);
    };

    window.show();
    circle::timer finish;
    finish.interval = 50;
    finish.triggered += [&] { window.close(); };
    finish.start();
    app.exec();

    const bool ok = *list->view->count == 2 && *list->view->current_item &&
                    *list->view->content_height > 0 && painted > 0;
    std::printf("rows %d, height %g, painted %d\n", *list->view->count,
                static_cast<double>(*list->view->content_height), painted);
    return ok ? 0 : 1;
}
