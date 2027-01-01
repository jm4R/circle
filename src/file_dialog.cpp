#include <circle/file_dialog.hpp>

#include <circle/diagnostics.hpp>
#include <circle/runtime.hpp>
#include <circle/scene.hpp>

#include <memory>
#include <sstream>
#include <utility>

namespace circle {

namespace {

file_dialog_request::filter parse_filter(const std::string& value)
{
    file_dialog_request::filter result;
    const auto open = value.rfind('(');
    const auto close = value.rfind(')');
    const bool named =
        open != std::string::npos && close != std::string::npos && open < close;
    result.name = value.substr(0, named ? open : std::string::npos);
    result.name.erase(result.name.find_last_not_of(' ') + 1);
    if (result.name.empty())
    {
        result.name = value;
    }
    std::istringstream patterns{named ? value.substr(open + 1, close - open - 1)
                                      : value};
    for (std::string pattern; patterns >> pattern;)
    {
        if (pattern == "*" || pattern == "*.*")
        {
            result.extensions.clear();
            return result;
        }
        if (pattern.starts_with("*."))
        {
            result.extensions.push_back(pattern.substr(2));
        }
    }
    return result;
}

std::string join_path(std::string folder, const std::string& name)
{
    if (!folder.empty() && !folder.ends_with('/') && !folder.ends_with('\\'))
    {
        folder += '/';
    }
    return folder + name;
}

bool has_folder(const std::string& path)
{
    return path.find_first_of("/\\") != std::string::npos;
}

} // namespace

namespace detail {

platform_dialog::platform_dialog(item& parent)
    : parent_{item::tracking_from(&parent)}
{
}

platform_dialog::platform_dialog(scene& owner)
    : platform_dialog{*owner.content_item()}
{
}

platform_dialog::~platform_dialog() = default;

void platform_dialog::open()
{
    auto* owner = parent_ ? parent_->scene() : nullptr;
    if (visible || !owner)
    {
        return;
    }
    file_dialog_request request;
    request.title = *title;
    request.accept_label = *accept_label;
    request.reject_label = *reject_label;
    request.location = join_path(*current_folder, {});
    describe(request);
    // The answer can come from another thread, after this dialog or even the
    // runtime is gone. Only the owner thread may touch the tracking pointer.
    auto self = std::make_shared<tracking_ptr<platform_dialog>>(
        tracking_from_this<platform_dialog>());
    request.finish = [post = owner->runtime_service().poster(),
                      self = std::move(self)](std::vector<std::string> paths) {
        post([self, paths = std::move(paths)]() mutable {
            // The other thread may hold the last reference to an empty one.
            if (const auto target = std::exchange(*self, {}))
            {
                target->finish(std::move(paths));
            }
        });
    };
    visible.set(true);
    if (!owner->show_file_dialog(std::move(request)))
    {
        report_diagnostic({diagnostic_category::other,
                           "The host of this scene has no file dialogs."});
        finish({});
    }
}

void platform_dialog::finish(std::vector<std::string> paths)
{
    auto self = tracking_from_this<platform_dialog>();
    visible.set(false);
    if (!self)
    {
        return;
    }
    if (paths.empty())
    {
        rejected();
        return;
    }
    store(std::move(paths));
    if (self)
    {
        accepted();
    }
}

} // namespace detail

file_dialog::file_dialog(item& parent) : platform_dialog{parent} {}

file_dialog::file_dialog(scene& owner) : platform_dialog{owner} {}

file_dialog::~file_dialog() = default;

void file_dialog::describe(file_dialog_request& request) const
{
    using kind = file_dialog_request::kind_t;
    request.kind = file_mode == save_file    ? kind::save_file
                   : file_mode == open_files ? kind::open_files
                                             : kind::open_file;
    for (const auto& filter : *name_filters)
    {
        request.filters.push_back(parse_filter(filter));
    }
    if (!selected_file->empty())
    {
        request.location = has_folder(*selected_file)
                               ? *selected_file
                               : join_path(*current_folder, *selected_file);
    }
}

void file_dialog::store(std::vector<std::string> paths)
{
    auto self = tracking_from_this<file_dialog>();
    selected_files.set(paths);
    if (self)
    {
        selected_file.set_current_value(paths.front());
    }
}

folder_dialog::folder_dialog(item& parent) : platform_dialog{parent} {}

folder_dialog::folder_dialog(scene& owner) : platform_dialog{owner} {}

folder_dialog::~folder_dialog() = default;

void folder_dialog::describe(file_dialog_request& request) const
{
    request.kind = file_dialog_request::kind_t::open_folder;
    if (!selected_folder->empty())
    {
        request.location = join_path(*selected_folder, {});
    }
}

void folder_dialog::store(std::vector<std::string> paths)
{
    selected_folder.set_current_value(paths.front());
}

} // namespace circle
