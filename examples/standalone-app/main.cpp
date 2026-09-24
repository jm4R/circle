#include <circle/application.hpp>
#include <circle/rectangle.hpp>
#include <circle/text.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

#include <string_view>

int main(int argc, char* argv[])
{
    using namespace circle;

    application app;
    window main_window{1920, 1080};

    auto background = main_window.content_item->add<rectangle>();
    background->anchors.fill(background->parent);
    background->color = color{0x18202a};

    auto card = background->add<rectangle>();
    card->width = 420;
    card->height = 160;
    card->anchors.center_in(card->parent);
    card->radius = 18;
    card->color = color{0x2b72d6};

    auto label = card->add<text>();
    label->anchors.center_in(label->parent);
    label->font.point_size = 24;
    label->color = color{0xffffff};
    label->value = "Samodzielna aplikacja Circle";

    timer smoke_test_timer;
    if (argc > 1 && std::string_view{argv[1]} == "--smoke-test")
    {
        smoke_test_timer.interval = 100;
        smoke_test_timer.triggered.connect([&app] { app.quit(); });
        smoke_test_timer.start();
    }

    main_window.show();
    return app.exec();
}
