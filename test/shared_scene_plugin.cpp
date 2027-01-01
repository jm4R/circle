#include "shared_scene_contract.hpp"

#include <circle/all.hpp>

using namespace circle;

namespace {

struct marker : attached_object
{
    int value{};
};

} // namespace

COMPONENT(rectangle, plugin_part)
{
    shared_state* state{};
    property<std::string> caption;
    trackable<vector_model<std::string>> names;

    BODY(plugin_part)
    {
        obj.color = circle::color{0xff0000};
        obj.width = 60;
        obj.height = 60;
        root->names->reset({"a", "b"});
        CHILD(button, press)
        {
            obj.width = 60;
            obj.height = 30;
            obj.text = BIND_EQ(root->caption);
            obj.clicked += SLOT
            {
                root->state->clicks = *root->state->clicks + 1;
            };
        }
        CHILDREN(root->names, label)
        {
            obj.y = 30;
            obj.text = BIND_EQ(model);
        };
    }
};

PLUGIN_EXPORT void create_part(shared_state& state, ptr<item>& result)
{
    auto part = make_ptr<plugin_part>();
    part->state = &state;
    part->x = BIND((state.position, position), position * 2);
    part->caption = BIND_EQ(state.caption);
    part->attached<marker>().value = 7;
    result = std::move(part);
}

PLUGIN_EXPORT bool built_with_assertions()
{
#ifdef NDEBUG
    return false;
#else
    return true;
#endif
}

PLUGIN_EXPORT void plugin_version(version_number& result)
{
    result = header_version;
}
