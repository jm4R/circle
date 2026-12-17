#include <catch2/catch.hpp>
#include <circle/animation_driver.hpp>
#include <circle/application.hpp>
#include <circle/controls/check_box.hpp>
#include <circle/controls/radio_button.hpp>
#include <circle/controls/switch_control.hpp>
#include <circle/controls/tab_bar.hpp>
#include <circle/window.hpp>

#include <cmath>
#include <memory>

using namespace circle;

namespace {

class manual_driver : public animation_driver
{
public:
    using animation_driver::advance;

protected:
    void started() override {}
    void stopped() override {}
};

template <typename T>
class inspectable_selection : public T
{
public:
    unit indicator_progress() const { return *this->indicator_progress_; }
};

class inspectable_tab_bar : public tab_bar
{
public:
    unit indicator_x() const { return *indicator_x_; }
};

void require(bool condition, const char* message)
{
    INFO(message);
    REQUIRE(condition);
}

void require_between(unit value, unit low, unit high, const char* message)
{
    require(value > low && value < high, message);
}

} // namespace

TEST_CASE("Control selection and TabBar indicator animation checks")
{
    application application;
    auto driver = std::make_unique<manual_driver>();
    auto* clock = driver.get();
    application.install_animation_driver(std::move(driver));
    window window{320, 180};

    auto toggle =
        window.content_item()->add<inspectable_selection<switch_control>>();
    auto check = window.content_item()->add<inspectable_selection<check_box>>();
    auto radio =
        window.content_item()->add<inspectable_selection<radio_button>>();
    auto tabs = window.content_item()->add<inspectable_tab_bar>();
    auto first_tab = tabs->add_tab("One");
    auto second_tab = tabs->add_tab("A much longer tab");
    const unit first_indicator_x = tabs->indicator_x();
    const unit second_indicator_x =
        *second_tab->x + light_theme().horizontal_padding;

    toggle->checked = true;
    check->checked = true;
    radio->checked = true;
    tabs->current_index = 1;

    require(*toggle->checked && *check->checked && *radio->checked,
            "logical selection state did not change immediately");
    require(toggle->indicator_progress() == 0 &&
                check->indicator_progress() == 0 &&
                radio->indicator_progress() == 0,
            "visual state skipped the configured animation");
    require(*tabs->current_index == 1 && second_tab->checked &&
                !first_tab->checked,
            "logical tab state did not change immediately");
    require(tabs->indicator_x() == first_indicator_x,
            "TabBar indicator skipped the configured animation");

    clock->advance(50);
    require_between(check->indicator_progress(), 0, 1,
                    "CheckBox indicator did not animate");
    require_between(radio->indicator_progress(), 0, 1,
                    "RadioButton indicator did not animate");
    require_between(toggle->indicator_progress(), 0, 1,
                    "Switch indicator did not animate");
    require_between(tabs->indicator_x(), first_indicator_x,
                    second_indicator_x,
                    "TabBar indicator did not animate");

    clock->advance(130);
    require(std::abs(toggle->indicator_progress() - 1) < 0.0001f &&
                std::abs(check->indicator_progress() - 1) < 0.0001f &&
                std::abs(radio->indicator_progress() - 1) < 0.0001f,
            "selection animation did not reach its target");
    require(std::abs(tabs->indicator_x() - second_indicator_x) < 0.0001f,
            "TabBar animation did not reach its target");

    auto reduced_motion = light_theme();
    reduced_motion.animations_enabled = false;
    window.theme = reduced_motion;
    toggle->checked = false;
    check->checked = false;
    radio->checked = false;
    tabs->current_index = 0;
    require(toggle->indicator_progress() == 0 &&
                check->indicator_progress() == 0 &&
                radio->indicator_progress() == 0,
            "reduced-motion theme did not settle visual state immediately");
    require(tabs->indicator_x() == first_indicator_x,
            "reduced-motion theme did not settle TabBar immediately");
}
