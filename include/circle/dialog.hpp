#pragma once

#include <circle/button.hpp>
#include <circle/popup.hpp>

namespace circle {

class dialog : public popup
{
public:
    enum result_t
    {
        no_result,
        accepted_result,
        rejected_result
    };

public: /*properties*/
    property<std::string> title;
    property<std::string> accept_text{"OK"};
    property<std::string> reject_text{"Cancel"};
    property<bool> accept_button_visible{true};
    property<bool> reject_button_visible{true};
    property<result_t> result{no_result};
    ptr<item> content_item;

public: /*signals*/
    signal<> accepted;
    signal<> rejected;
    signal<result_t> finished;

public:
    dialog();

    void open();
    void open_centered();
    void accept();
    void reject();
    void done(result_t value);

    tracking_ptr<button> accept_button() const { return accept_button_; }
    tracking_ptr<button> reject_button() const { return reject_button_; }

protected:
    void draw(gfx::context ctx) override;
    void update_implicit_size() override;
    void on_theme_changed() override;

private:
    void relayout();

    ptr<button> accept_button_owner_;
    ptr<button> reject_button_owner_;
    tracking_ptr<button> accept_button_;
    tracking_ptr<button> reject_button_;
};

} // namespace circle
