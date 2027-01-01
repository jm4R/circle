#include <circle/anchors.hpp>

#include <circle/diagnostics.hpp>
#include <circle/item.hpp>

#include <cmath>
#include <optional>
#include <utility>

namespace circle {

namespace {
template <typename T>
bool isset(T& anchor)
{
    return !!anchor.item;
}
constexpr const char* horizontal_conflict =
    "Cannot specify left, right, and horizontalCenter anchors at the same "
    "time.";
constexpr const char* vertical_conflict =
    "Cannot specify top, bottom, and verticalCenter anchors at the same time.";
constexpr const char* baseline_conflict =
    "Baseline anchor cannot be used in conjunction with top, bottom, or "
    "verticalCenter anchors.";

constexpr int max_update_depth = 3;

struct depth_guard
{
    explicit depth_guard(int& depth) : depth_{depth} { ++depth_; }
    ~depth_guard() { --depth_; }
    int& depth_;
};

void report_anchor_error(const char* message)
{
    report_diagnostic({diagnostic_category::anchors, message});
}

unit center_offset(const item& target, unit extent)
{
    return *target.anchors.align_when_centered ? std::round(extent / 2)
                                               : extent / 2;
}

} // namespace

bool anchors::accepts_target(const item_ptr& source_item,
                             bool conflicting) const
{
    if (!source_item)
    {
        report_anchor_error("Cannot anchor to a null item.");
        return false;
    }
    if (source_item == item_)
    {
        report_anchor_error("Cannot anchor item to self.");
        return false;
    }
    if (conflicting)
    {
        return false;
    }
    if (classify_target(source_item) == target_relation::invalid)
    {
        report_anchor_error(
            "Cannot anchor to an item that isn't a parent or sibling.");
        return false;
    }
    return true;
}

void anchors::report_invalid_target(bool& reported) const
{
    if (!std::exchange(reported, true))
    {
        report_anchor_error(
            "Anchor target is no longer a parent or sibling; ignoring it.");
    }
}

anchors::anchors(item_ptr parent) : item_{std::move(parent)}
{
    // As in QQuickAnchors, margins only feeds the sides not set explicitly,
    // whatever the assignment order.
    margins.value_changed().connect([this](unit v) {
        propagating_margins_ = true;
        if (!explicit_left_margin_)
        {
            left_margin = v;
        }
        if (!explicit_right_margin_)
        {
            right_margin = v;
        }
        if (!explicit_top_margin_)
        {
            top_margin = v;
        }
        if (!explicit_bottom_margin_)
        {
            bottom_margin = v;
        }
        propagating_margins_ = false;
    });
    left_margin.value_changed().connect([this] {
        explicit_left_margin_ |= !propagating_margins_;
        recalculate_horizontal();
    });
    right_margin.value_changed().connect([this] {
        explicit_right_margin_ |= !propagating_margins_;
        recalculate_horizontal();
    });
    align_when_centered.value_changed().connect([this] {
        recalculate_horizontal();
        recalculate_vertical();
    });
    // A derived destructor can still change geometry after tracking ends.
    item_->x.value_changed().connect([this] {
        if (overrides_x())
        {
            recalculate_horizontal();
        }
        else if (item_)
        {
            horizontal_changed_();
        }
    });
    item_->width.value_changed().connect([this] {
        if (overrides_width())
        {
            recalculate_horizontal();
        }
        else if (item_)
        {
            if (const auto x = calc_x(); x && x_depends_on_width())
            {
                item_->x.assign(*x);
            }
            horizontal_changed_();
        }
    });

    horizontal_center_offset.value_changed().connect(
        [this] { recalculate_horizontal(); });
    vertical_center_offset.value_changed().connect(
        [this] { recalculate_vertical(); });
    baseline_offset.value_changed().connect([this] { recalculate_vertical(); });
    top_margin.value_changed().connect([this] {
        explicit_top_margin_ |= !propagating_margins_;
        recalculate_vertical();
    });
    bottom_margin.value_changed().connect([this] {
        explicit_bottom_margin_ |= !propagating_margins_;
        recalculate_vertical();
    });
    item_->y.value_changed().connect([this] {
        if (overrides_y())
        {
            recalculate_vertical();
        }
        else if (item_)
        {
            vertical_changed_();
        }
    });
    item_->height.value_changed().connect([this] {
        if (overrides_height())
        {
            recalculate_vertical();
        }
        else if (item_)
        {
            if (const auto y = calc_y(); y && y_depends_on_height())
            {
                item_->y.assign(*y);
            }
            vertical_changed_();
        }
    });
}

void anchors::set(horizontal_mode destination_anchor, item_ptr source_item,
                  horizontal_mode source_anchor)
{
    switch (destination_anchor)
    {
    case left:
        set_left(std::move(source_item), source_anchor);
        break;
    case horizontal_center:
        set_horizontal_center(std::move(source_item), source_anchor);
        break;
    case right:
        set_right(std::move(source_item), source_anchor);
        break;
    }
}

void anchors::set_left(item_ptr source_item, horizontal_mode source_anchor)
{
    const bool conflicting =
        !isset(left_) && isset(horizontal_center_) && isset(right_);
    if (conflicting)
    {
        report_anchor_error(horizontal_conflict);
    }
    if (!accepts_target(source_item, conflicting))
    {
        return;
    }
    left_.item = std::move(source_item);
    left_.mode = source_anchor;
    left_.conn = left_.item->anchors.horizontal_changed().connect(
        [this] { recalculate_horizontal(); });

    recalculate_horizontal();
}

void anchors::set_horizontal_center(item_ptr source_item,
                                    horizontal_mode source_anchor)
{
    const bool conflicting =
        !isset(horizontal_center_) && isset(left_) && isset(right_);
    if (conflicting)
    {
        report_anchor_error(horizontal_conflict);
    }
    if (!accepts_target(source_item, conflicting))
    {
        return;
    }
    horizontal_center_.item = std::move(source_item);
    horizontal_center_.mode = source_anchor;
    horizontal_center_.conn =
        horizontal_center_.item->anchors.horizontal_changed().connect(
            [this] { recalculate_horizontal(); });

    recalculate_horizontal();
}

void anchors::set_right(item_ptr source_item, horizontal_mode source_anchor)
{
    const bool conflicting =
        !isset(right_) && isset(left_) && isset(horizontal_center_);
    if (conflicting)
    {
        report_anchor_error(horizontal_conflict);
    }
    if (!accepts_target(source_item, conflicting))
    {
        return;
    }
    right_.item = std::move(source_item);
    right_.mode = source_anchor;
    right_.conn = right_.item->anchors.horizontal_changed().connect(
        [this] { recalculate_horizontal(); });

    recalculate_horizontal();
}

void anchors::set(vertical_mode destination_anchor, item_ptr source_item,
                  vertical_mode source_anchor)
{
    switch (destination_anchor)
    {
    case top:
        set_top(std::move(source_item), source_anchor);
        break;
    case vertical_center:
        set_vertical_center(std::move(source_item), source_anchor);
        break;
    case bottom:
        set_bottom(std::move(source_item), source_anchor);
        break;
    case baseline:
        set_baseline(std::move(source_item), source_anchor);
        break;
    }
}

void anchors::set_top(item_ptr source_item, vertical_mode source_anchor)
{
    bool conflicting =
        !isset(top_) && isset(bottom_) && isset(vertical_center_);
    if (conflicting)
    {
        report_anchor_error(vertical_conflict);
    }
    else if (isset(baseline_))
    {
        report_anchor_error(baseline_conflict);
        conflicting = true;
    }
    if (!accepts_target(source_item, conflicting))
    {
        return;
    }
    set_vertical_entry(top_, std::move(source_item), source_anchor);
}

void anchors::set_vertical_center(item_ptr source_item,
                                  vertical_mode source_anchor)
{
    bool conflicting =
        !isset(vertical_center_) && isset(top_) && isset(bottom_);
    if (conflicting)
    {
        report_anchor_error(vertical_conflict);
    }
    else if (isset(baseline_))
    {
        report_anchor_error(baseline_conflict);
        conflicting = true;
    }
    if (!accepts_target(source_item, conflicting))
    {
        return;
    }
    set_vertical_entry(vertical_center_, std::move(source_item), source_anchor);
}

void anchors::set_bottom(item_ptr source_item, vertical_mode source_anchor)
{
    bool conflicting =
        !isset(bottom_) && isset(top_) && isset(vertical_center_);
    if (conflicting)
    {
        report_anchor_error(vertical_conflict);
    }
    else if (isset(baseline_))
    {
        report_anchor_error(baseline_conflict);
        conflicting = true;
    }
    if (!accepts_target(source_item, conflicting))
    {
        return;
    }
    set_vertical_entry(bottom_, std::move(source_item), source_anchor);
}

void anchors::set_baseline(item_ptr source_item, vertical_mode source_anchor)
{
    const bool conflicting =
        isset(top_) || isset(vertical_center_) || isset(bottom_);
    if (conflicting)
    {
        report_anchor_error(baseline_conflict);
    }
    if (!accepts_target(source_item, conflicting))
    {
        return;
    }
    own_baseline_conn_ = item_->baseline_offset.value_changed().connect(
        [this] { recalculate_vertical(); });
    set_vertical_entry(baseline_, std::move(source_item), source_anchor);
}

void anchors::set_vertical_entry(vertical_entry& entry, item_ptr source_item,
                                 vertical_mode source_anchor)
{
    entry.item = std::move(source_item);
    entry.mode = source_anchor;
    entry.conn = entry.item->anchors.vertical_changed().connect(
        [this] { recalculate_vertical(); });
    entry.baseline_conn.disconnect();
    if (source_anchor == baseline)
    {
        entry.baseline_conn =
            entry.item->baseline_offset.value_changed().connect(
                [this] { recalculate_vertical(); });
    }

    recalculate_vertical();
}

void anchors::fill(item_ptr source_item)
{
    clear();
    set_top(source_item, anchors::top);
    set_bottom(source_item, anchors::bottom);
    set_left(source_item, anchors::left);
    set_right(source_item, anchors::right);
}

void anchors::center_in(item_ptr source_item)
{
    clear();
    set_horizontal_center(source_item, anchors::horizontal_center);
    set_vertical_center(source_item, anchors::vertical_center);
}

void anchors::clear()
{
    clear_horizontal();
    clear_vertical();
}

void anchors::clear_horizontal()
{
    left_.reset();
    horizontal_center_.reset();
    right_.reset();
}

void anchors::clear_vertical()
{
    top_.reset();
    vertical_center_.reset();
    bottom_.reset();
    baseline_.reset();
    own_baseline_conn_.disconnect();
}

void anchors::recalculate_horizontal()
{
    // item_ is already null while the owning item runs its before_destroyed
    // callbacks, and anchor chains can still reach us at that point.
    if (!item_)
    {
        return;
    }
    // Like QQuickAnchors: a cycle (A anchored to B anchored to A) re-enters
    // here through horizontal_changed; stop instead of recursing forever.
    if (horizontal_depth_ >= max_update_depth)
    {
        report_anchor_error(
            "Possible anchor loop detected on horizontal anchor.");
        return;
    }
    const depth_guard guard{horizontal_depth_};

    bool changed = false;

    if (overrides_width())
    {
        if (const auto width = calc_width())
        {
            changed |= item_->width.assign(*width);
        }
    }

    if (overrides_x())
    {
        if (const auto x = calc_x())
        {
            changed |= item_->x.assign(*x);
        }
    }

    if (changed)
    {
        horizontal_changed_();
    }
}

void anchors::recalculate_vertical()
{
    if (!item_)
    {
        return;
    }
    if (vertical_depth_ >= max_update_depth)
    {
        report_anchor_error(
            "Possible anchor loop detected on vertical anchor.");
        return;
    }
    const depth_guard guard{vertical_depth_};

    bool changed = false;

    if (overrides_height())
    {
        if (const auto height = calc_height())
        {
            changed |= item_->height.assign(*height);
        }
    }

    if (overrides_y())
    {
        if (const auto y = calc_y())
        {
            changed |= item_->y.assign(*y);
        }
    }

    if (changed)
    {
        vertical_changed_();
    }
}

anchors::target_relation anchors::classify_target(const item_ptr& it) const
{
    if (!item_ || !it || it == item_)
    {
        return target_relation::invalid;
    }
    if (item_->parent() == it)
    {
        return target_relation::parent;
    }
    if (item_->parent() == it->parent())
    {
        return target_relation::sibling;
    }
    if (item_->accepts_external_anchor_target(*it))
    {
        return target_relation::external_parent;
    }
    return target_relation::invalid;
}

std::optional<unit> anchors::calc_x(const horizontal_entry& entry) const
{
    const auto relation = classify_target(entry.item);
    if (relation == target_relation::invalid)
    {
        report_invalid_target(entry.reported_invalid);
        return std::nullopt;
    }
    entry.reported_invalid = false;
    const auto x =
        relation == target_relation::sibling ? *entry.item->x : unit{0};
    switch (entry.mode)
    {
    case anchors::left:
        return x;
    case anchors::horizontal_center:
        return x + center_offset(*entry.item, entry.item->width);
    case anchors::right:
        return x + entry.item->width;
    }

    return {};
}

std::optional<unit> anchors::calc_y(const vertical_entry& entry) const
{
    const auto relation = classify_target(entry.item);
    if (relation == target_relation::invalid)
    {
        report_invalid_target(entry.reported_invalid);
        return std::nullopt;
    }
    entry.reported_invalid = false;
    const auto y =
        relation == target_relation::sibling ? *entry.item->y : unit{0};
    switch (entry.mode)
    {
    case anchors::top:
        return y;
    case anchors::vertical_center:
        return y + center_offset(*entry.item, entry.item->height);
    case anchors::bottom:
        return y + entry.item->height;
    case anchors::baseline:
        return y + entry.item->baseline_offset;
    }

    return {};
}

bool anchors::overrides_x() const
{
    return isset(left_) || isset(horizontal_center_) || isset(right_);
}

bool anchors::overrides_y() const
{
    return isset(top_) || isset(vertical_center_) || isset(bottom_) ||
           isset(baseline_);
}

bool anchors::overrides_width() const
{
    int set_count = isset(left_) + isset(right_) + isset(horizontal_center_);
    return set_count == 2;
}

bool anchors::overrides_height() const
{
    int set_count = isset(top_) + isset(bottom_) + isset(vertical_center_);
    return set_count == 2;
}

bool anchors::x_depends_on_width() const
{
    return isset(right_) || isset(horizontal_center_);
}

bool anchors::y_depends_on_height() const
{
    return isset(bottom_) || isset(vertical_center_);
}

std::optional<unit> anchors::calc_x() const
{
    if (isset(left_))
    {
        const auto left_x = calc_x(left_);
        return left_x ? std::optional{*left_margin + *left_x} : std::nullopt;
    }
    if (isset(right_))
    {
        const auto right_x = calc_x(right_);
        return right_x ? std::optional{*right_x - right_margin - item_->width}
                       : std::nullopt;
    }
    if (isset(horizontal_center_))
    {
        const auto center_x = calc_x(horizontal_center_);
        return center_x ? std::optional{*center_x + horizontal_center_offset -
                                        center_offset(*item_, item_->width)}
                        : std::nullopt;
    }
    return *item_->x;
}

std::optional<unit> anchors::calc_y() const
{
    if (isset(top_))
    {
        const auto top_y = calc_y(top_);
        return top_y ? std::optional{*top_margin + *top_y} : std::nullopt;
    }
    if (isset(bottom_))
    {
        const auto bottom_y = calc_y(bottom_);
        return bottom_y
                   ? std::optional{*bottom_y - bottom_margin - item_->height}
                   : std::nullopt;
    }
    if (isset(vertical_center_))
    {
        const auto center_y = calc_y(vertical_center_);
        return center_y ? std::optional{*center_y + vertical_center_offset -
                                        center_offset(*item_, item_->height)}
                        : std::nullopt;
    }
    if (isset(baseline_))
    {
        const auto baseline_y = calc_y(baseline_);
        return baseline_y ? std::optional{*baseline_y + baseline_offset -
                                          item_->baseline_offset}
                          : std::nullopt;
    }
    return *item_->y;
}

// Like QQuickAnchorsPrivate::calcStretch, a stretch with an invalid edge
// leaves the size as it is.
std::optional<unit> anchors::calc_width() const
{
    if (isset(left_) && isset(right_))
    {
        const auto left_x = calc_x(left_);
        const auto right_x = calc_x(right_);
        if (!left_x || !right_x)
        {
            return std::nullopt;
        }
        return *right_x - *left_x - left_margin - right_margin;
    }
    if (isset(left_) && isset(horizontal_center_))
    {
        const auto left_x = calc_x(left_);
        const auto center_x = calc_x(horizontal_center_);
        if (!left_x || !center_x)
        {
            return std::nullopt;
        }
        return 2 *
               (*center_x + horizontal_center_offset - *left_x - left_margin);
    }
    if (isset(right_) && isset(horizontal_center_))
    {
        const auto right_x = calc_x(right_);
        const auto center_x = calc_x(horizontal_center_);
        if (!right_x || !center_x)
        {
            return std::nullopt;
        }
        return 2 *
               (*right_x - right_margin - *center_x - horizontal_center_offset);
    }
    return *item_->width;
}

std::optional<unit> anchors::calc_height() const
{
    if (isset(top_) && isset(bottom_))
    {
        const auto top_y = calc_y(top_);
        const auto bottom_y = calc_y(bottom_);
        if (!top_y || !bottom_y)
        {
            return std::nullopt;
        }
        return *bottom_y - *top_y - top_margin - bottom_margin;
    }
    if (isset(top_) && isset(vertical_center_))
    {
        const auto top_y = calc_y(top_);
        const auto center_y = calc_y(vertical_center_);
        if (!top_y || !center_y)
        {
            return std::nullopt;
        }
        return 2 * (*center_y + vertical_center_offset - *top_y - top_margin);
    }
    if (isset(bottom_) && isset(vertical_center_))
    {
        const auto bottom_y = calc_y(bottom_);
        const auto center_y = calc_y(vertical_center_);
        if (!bottom_y || !center_y)
        {
            return std::nullopt;
        }
        return 2 *
               (*bottom_y - bottom_margin - *center_y - vertical_center_offset);
    }
    return *item_->height;
}

} // namespace circle