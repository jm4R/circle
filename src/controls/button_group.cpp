#include <circle/controls/button_group.hpp>

#include <circle/diagnostics.hpp>

#include <algorithm>

namespace circle {

button_group::button_group()
{
    checked_button.value_changed() +=
        [this](const tracking_ptr<abstract_button>& assigned) {
            if (updating_)
            {
                return;
            }
            auto value = assigned;
            if (value && value->group_ == this)
            {
                value->checked.set_current_value(true);
                return;
            }
            if (!value && exclusive)
            {
                for (auto& entry : members_)
                {
                    if (entry.button && entry.button->checked)
                    {
                        entry.button->checked.set_current_value(false);
                    }
                }
            }
        };
}

button_group::~button_group()
{
    for (auto& entry : members_)
    {
        if (entry.button)
        {
            entry.button->group_ = {};
        }
    }
}

void button_group::add_button(abstract_button& button)
{
    if (button.group_ == this)
    {
        return;
    }
    if (button.group_)
    {
        button.group_->remove_button(button);
    }
    button.group_ = tracking_from(this);
    auto tracked = item::tracking_from(&button);
    member entry;
    entry.button = static_pointer_cast<abstract_button>(tracked);
    entry.clicked =
        button.clicked.connect([this, &button] { clicked(button); });
    entry.destroyed = tracked.before_destroyed().connect(
        [this, tracked] { erase_member(tracked); });
    members_.push_back(std::move(entry));
    if (button.checked)
    {
        update_checked(button, true);
    }
    update_check_state();
    buttons_changed();
}

void button_group::remove_button(abstract_button& button)
{
    if (button.group_ != this)
    {
        return;
    }
    // Like QQuickButtonGroup, removing the checked button clears the
    // selection by unchecking it.
    if (checked_button->get() == &button)
    {
        checked_button.set_current_value(tracking_ptr<abstract_button>{});
    }
    button.group_ = {};
    erase_member(item::tracking_from(&button));
}

void button_group::erase_member(const tracking_ptr<abstract_button>& button)
{
    const auto found = std::find_if(members_.begin(), members_.end(),
                                    [&button](const auto& entry) {
                                        return entry.button.owner_equal(button);
                                    });
    if (found == members_.end())
    {
        return;
    }
    members_.erase(found);
    if (checked_button->owner_equal(button))
    {
        updating_ = true;
        checked_button.set_current_value(tracking_ptr<abstract_button>{});
        updating_ = false;
    }
    update_check_state();
    buttons_changed();
}

std::vector<tracking_ptr<abstract_button>> button_group::buttons() const
{
    std::vector<tracking_ptr<abstract_button>> result;
    result.reserve(members_.size());
    for (auto& entry : members_)
    {
        if (entry.button)
        {
            result.push_back(entry.button);
        }
    }
    return result;
}

void button_group::update_checked(abstract_button& button, bool checked)
{
    if (updating_ || !exclusive)
    {
        update_check_state();
        return;
    }
    updating_ = true;
    if (checked)
    {
        if (exclusive)
        {
            for (auto& entry : members_)
            {
                if (entry.button && entry.button.get() != &button &&
                    entry.button->checked)
                {
                    entry.button->checked.set_current_value(false);
                }
            }
        }
        checked_button.set_current_value(
            static_pointer_cast<abstract_button>(item::tracking_from(&button)));
    }
    else if (checked_button->get() == &button)
    {
        checked_button.set_current_value(tracking_ptr<abstract_button>{});
    }
    updating_ = false;
    update_check_state();
}

void button_group::update_check_state()
{
    std::size_t checked_count = 0;
    std::size_t total = 0;
    for (auto& entry : members_)
    {
        if (entry.button)
        {
            ++total;
            checked_count += entry.button->checked ? 1 : 0;
        }
    }
    if (checked_count == 0)
    {
        set_check_state(circle::check_state::unchecked);
    }
    else if (checked_count == total)
    {
        set_check_state(circle::check_state::checked);
    }
    else
    {
        set_check_state(circle::check_state::partially_checked);
    }
}

button_group_attached::button_group_attached(item& owner) : owner_{owner}
{
    group.value_changing() += [this] {
        if (auto* button = dynamic_cast<abstract_button*>(&owner_))
        {
            button->leave_button_group();
        }
    };
    group.value_changed() +=
        [this](const tracking_ptr<button_group>& assigned) {
            auto value = assigned;
            auto* button = dynamic_cast<abstract_button*>(&owner_);
            if (!button)
            {
                report_diagnostic(
                    {diagnostic_category::other,
                     "ButtonGroup.group requires an AbstractButton."});
                return;
            }
            if (value)
            {
                value->add_button(*button);
            }
        };
}

} // namespace circle
