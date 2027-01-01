#include <catch2/catch.hpp>

#include <circle/diagnostics.hpp>
#include <circle/file_dialog.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <chrono>
#include <optional>
#include <string>
#include <thread>
#include <vector>

using namespace circle;
using namespace std::chrono_literals;

namespace {

// Stands for a window, which would show a real dialog.
struct host_scene : scene
{
    host_scene(runtime& owner, unit width, unit height)
        : scene{owner, width, height}
    {
        circle::platform_services services;
        services.show_file_dialog = [this](file_dialog_request value) {
            request = std::move(value);
        };
        set_platform_services(std::move(services));
    }

    void answer(std::vector<std::string> paths)
    {
        std::thread{[finish = request->finish, paths] {
            finish(paths);
        }}.join();
    }

    std::optional<file_dialog_request> request;
};

struct fixture
{
    runtime host_runtime;
    host_scene view{host_runtime, 100, 100};
};

using strings = std::vector<std::string>;
using kind = file_dialog_request::kind_t;

} // namespace

TEST_CASE("file_dialog describes itself to the host")
{
    fixture test;
    auto dialog = test.view.content_item()->add<file_dialog>();
    dialog->title = "Pick";
    dialog->accept_label = "Take";
    dialog->current_folder = "/home/me";
    dialog->name_filters =
        strings{"Images (*.png *.jpg)", "All files (*)", "*.txt", "Any (*.*)"};
    dialog->open();
    REQUIRE(*dialog->visible);
    const auto& request = *test.view.request;
    REQUIRE(request.kind == kind::open_file);
    REQUIRE(request.title == "Pick");
    REQUIRE(request.accept_label == "Take");
    REQUIRE(request.location == "/home/me/");
    REQUIRE(request.filters.size() == 4);
    REQUIRE(request.filters[0].name == "Images");
    REQUIRE(request.filters[0].extensions == strings{"png", "jpg"});
    REQUIRE(request.filters[1].name == "All files");
    REQUIRE(request.filters[1].extensions.empty());
    REQUIRE(request.filters[2].name == "*.txt");
    REQUIRE(request.filters[2].extensions == strings{"txt"});
    REQUIRE(request.filters[3].extensions.empty());

    file_dialog save{test.view};
    save.file_mode = file_dialog::save_file;
    save.current_folder = "/tmp/";
    save.selected_file = "report.txt";
    save.open();
    REQUIRE(test.view.request->kind == kind::save_file);
    REQUIRE(test.view.request->location == "/tmp/report.txt");
}

TEST_CASE("file_dialog reports the choice on the owner thread")
{
    fixture test;
    file_dialog dialog{test.view};
    dialog.file_mode = file_dialog::open_files;
    std::string events;
    dialog.accepted += [&] { events += "a"; };
    dialog.rejected += [&] { events += "r"; };
    dialog.open();
    test.view.answer({"/a", "/b"});
    REQUIRE(events.empty());
    REQUIRE(*dialog.visible);
    test.host_runtime.advance(0ms);
    REQUIRE(events == "a");
    REQUIRE_FALSE(*dialog.visible);
    REQUIRE(*dialog.selected_file == "/a");
    REQUIRE(*dialog.selected_files == strings{"/a", "/b"});

    dialog.open();
    test.view.answer({});
    test.host_runtime.advance(0ms);
    REQUIRE(events == "ar");
    REQUIRE(*dialog.selected_file == "/a");

    folder_dialog folder{test.view};
    folder.selected_folder = "/x";
    folder.open();
    REQUIRE(test.view.request->kind == kind::open_folder);
    REQUIRE(test.view.request->location == "/x/");
    test.view.answer({"/y"});
    test.host_runtime.advance(0ms);
    REQUIRE(*folder.selected_folder == "/y");
}

TEST_CASE("a file dialog may outlive its object and its runtime")
{
    std::function<void(std::vector<std::string>)> late;
    {
        fixture test;
        {
            file_dialog dialog{test.view};
            dialog.open();
        }
        test.view.answer({"/a"});
        test.host_runtime.advance(0ms);
        late = test.view.request->finish;
    }
    late({"/b"});
}

TEST_CASE("a scene without file dialogs rejects them")
{
    std::string message;
    auto previous = set_diagnostic_handler(
        [&](const diagnostic& value) { message = value.message; });
    runtime host_runtime;
    scene view{host_runtime, 100, 100};
    file_dialog dialog{view};
    int rejections{};
    dialog.rejected += [&] { ++rejections; };
    dialog.open();
    set_diagnostic_handler(std::move(previous));
    REQUIRE(rejections == 1);
    REQUIRE_FALSE(*dialog.visible);
    REQUIRE(message.find("no file dialogs") != std::string::npos);
}
