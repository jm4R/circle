#include <circle/application.hpp>
#include <circle/item.hpp>
#include <circle/controls/progress_bar.hpp>
#include <circle/timer.hpp>
#include <circle/window.hpp>

#include <cstdio>
#include <cstdlib>

namespace {

void require(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

} // namespace

int main()
{
    using namespace circle;

    application application;
    window window{240, 80};

    auto bar = make_ptr<progress_bar>();
    bar->width = 200;
    bar->height = 20;
    bar->indeterminate = true;
    window.content_item->add(item::tracking_from(bar.get()));

    const auto initial_revision = bar->visual_revision();
    bool animation_advanced{};

    timer deadline;
    deadline.interval = 80;
    deadline.repeat = false;
    deadline.triggered.connect([&] {
        animation_advanced =
            bar->visual_revision() > initial_revision;
        bar->indeterminate = false;
        application.quit();
    });
    deadline.start();
    application.exec();

    require(animation_advanced,
            "Indeterminate ProgressBar animation did not advance");
    require(!*bar->indeterminate,
            "Indeterminate ProgressBar did not accept a false assignment");

    std::puts("Progress bar animation checks passed");
}
