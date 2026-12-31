#pragma once

#include <circle/export.hpp>

#include <circle/controls/control.hpp>
#include <circle/reactive/property.hpp>

#include <vector>

namespace circle {

// QML Container: an ordered list of content items with a current index.
// Ownership is explicit: add_item<T>() creates an item the container owns;
// add_item()/insert_item() of an existing item only observe it, and the caller
// keeps its owner. remove_item() destroys owned items and detaches observed
// ones; take_item() detaches and returns any item, handing an owned item's
// ownership back through the returned ptr.
class CIRCLE_API container : public control
{
public: /*properties*/
    readonly_property<int, container> count{0};
    property<int> current_index{-1};
    readonly_property<item_ptr, container> current_item;

public:
    container();

    template <typename T>
    tracking_ptr<T> add_item()
    {
        static_assert(std::is_base_of_v<item, T>, "Content must be an item");
        auto created = make_ptr<T>();
        auto result =
            static_pointer_cast<T>(item::tracking_from(created.get()));
        insert_owned(static_cast<int>(items_.size()), std::move(created));
        return result;
    }

    // Children are content items; other objects are only owned.
    using child_container = container;
    template <typename T>
    tracking_ptr<T> add()
    {
        if constexpr (detail::content_item_type<T>)
        {
            return add_item<T>();
        }
        else
        {
            return item::add<T>();
        }
    }
    void add(item_ptr content) { add_item(std::move(content)); }
    void insert(item_ptr content, std::size_t index)
    {
        insert_item(static_cast<int>(index), std::move(content));
    }
    // The sibling can also be a repeater, which has no index of its own.
    void insert_after(const item_ptr& sibling, item_ptr content);

    void add_item(item_ptr content);
    void insert_item(int index, item_ptr content);
    void move_item(int from, int to);
    void remove_item(const item_ptr& content);
    ptr<item> take_item(int index);
    item_ptr item_at(int index) const;
    int index_of(const item* content) const;

    void increment_current_index();
    void decrement_current_index();

protected:
    void set_count(int value) { count.set(value); }
    void set_current_item(item_ptr value)
    {
        current_item.set(std::move(value));
    }
    // Called after the content list or its order changed.
    virtual void content_changed() {}
    // Called when a content item enters the container, before content_changed.
    virtual void content_added(item& content) { static_cast<void>(content); }
    // Inserts an item the container owns.
    void insert_owned(int index, ptr<item> owned);

private:
    struct entry
    {
        item_ptr content;
        bool owned{};
        scoped_connection destroyed;
    };

    void insert_entry(int index, item_ptr content, bool owned,
                      item_ptr after = {});
    ptr<item> erase_entry(std::size_t position);
    void repair_current_index(int preferred);
    void publish_state();

    std::vector<entry> items_;
    bool repairing_{};
};

} // namespace circle
