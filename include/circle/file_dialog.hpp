#pragma once

#include <circle/export.hpp>

#include <circle/fwd.hpp>
#include <circle/item.hpp>
#include <circle/object.hpp>
#include <circle/reactive/property.hpp>
#include <circle/reactive/signal.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace circle {

// What a scene asks its host to show.
struct file_dialog_request
{
    enum class kind_t
    {
        open_file,
        open_files,
        save_file,
        open_folder,
    };
    struct filter
    {
        std::string name;
        // File extensions without a dot; empty for all files.
        std::vector<std::string> extensions;
    };

    kind_t kind{};
    std::string title;
    std::vector<filter> filters;
    // Folder, or file to suggest, or empty.
    std::string location;
    std::string accept_label;
    std::string reject_label;
    // Gets the chosen paths in UTF-8, none when canceled. Call it once, from
    // any thread and at any time later.
    std::function<void(std::vector<std::string>)> finish;
};

namespace detail {

class CIRCLE_API platform_dialog : public object
{
public: /*properties*/
    property<std::string> title;
    // Folder shown first; the platform decides while it is empty.
    property<std::string> current_folder;
    property<std::string> accept_label;
    property<std::string> reject_label;
    readonly_property<bool, platform_dialog> visible{false};

public: /*signals*/
    signal<> accepted;
    signal<> rejected;

public:
    ~platform_dialog() override;

    // Shows the dialog of the platform and returns at once; accepted or
    // rejected follows. Does nothing while it is visible.
    void open();

protected:
    explicit platform_dialog(item& parent);
    explicit platform_dialog(scene& owner);

    virtual void describe(file_dialog_request& request) const = 0;
    virtual void store(std::vector<std::string> paths) = 0;

private:
    void finish(std::vector<std::string> paths);

    item_ptr parent_;
};

} // namespace detail

// The file dialog of the operating system, like QML FileDialog.
class CIRCLE_API file_dialog : public detail::platform_dialog
{
public:
    enum file_mode_t
    {
        open_file,
        open_files,
        save_file,
    };

public: /*properties*/
    property<file_mode_t> file_mode{open_file};
    // For example "Images (*.png *.jpg)" or "All files (*)".
    property<std::vector<std::string>> name_filters;
    // The chosen file. Assign it before open() to suggest a name.
    property<std::string> selected_file;
    readonly_property<std::vector<std::string>, file_dialog> selected_files;

public:
    explicit file_dialog(item& parent);
    explicit file_dialog(scene& owner);
    ~file_dialog() override;

private:
    void describe(file_dialog_request& request) const override;
    void store(std::vector<std::string> paths) override;
};

// The folder dialog of the operating system, like QML FolderDialog.
class CIRCLE_API folder_dialog : public detail::platform_dialog
{
public: /*properties*/
    property<std::string> selected_folder;

public:
    explicit folder_dialog(item& parent);
    explicit folder_dialog(scene& owner);
    ~folder_dialog() override;

private:
    void describe(file_dialog_request& request) const override;
    void store(std::vector<std::string> paths) override;
};

} // namespace circle
