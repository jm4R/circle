#ifdef __EMSCRIPTEN__

#    include "private/web_text_input.hpp"

#    include <circle/event.hpp>
#    include <circle/scene.hpp>

#    include <emscripten/em_js.h>
#    include <emscripten/em_macros.h>

#    include <cstdint>
#    include <cstdlib>
#    include <memory>

namespace {

using js_string = std::unique_ptr<char, decltype(&std::free)>;

} // namespace

extern "C" {

EMSCRIPTEN_KEEPALIVE void circle_web_text_input_commit(circle::scene* target,
                                                       char* text)
{
    const js_string owned_text{text, &std::free};
    circle::text_input_event event{owned_text.get()};
    target->send_text_input_event(event);
}

EMSCRIPTEN_KEEPALIVE void circle_web_text_input_compose(circle::scene* target,
                                                        char* text)
{
    const js_string owned_text{text, &std::free};
    circle::input_method_event event{owned_text.get()};
    target->send_input_method_event(event);
}

EMSCRIPTEN_KEEPALIVE void circle_web_text_input_key(circle::scene* target,
                                                    std::uint32_t key)
{
    circle::key_event event;
    event.key = static_cast<circle::key_code>(key);
    event.type = circle::key_event_type::press;
    target->send_key_event(event);
    event.type = circle::key_event_type::release;
    event.accepted = false;
    target->send_key_event(event);
}
}

EM_JS_DEPS(circle_web_text_input, "$stringToNewUTF8");

EM_JS(void, circle_focus_web_text_input, (void* target), {
    var element = Module.circleTextInput;
    if (!element)
    {
        element = document.createElement("textarea");
        element.setAttribute("autocomplete", "off");
        element.style.cssText =
            "position:absolute;left:0;top:0;width:1px;height:1px;padding:0;" +
            "border:0;opacity:0;resize:none;pointer-events:none;font-size:16px";
        document.body.appendChild(element);
        Module.circleTextInput = element;

        var placeholder = " ";
        element.circleReset = function()
        {
            element.value = placeholder;
            element.setSelectionRange(placeholder.length, placeholder.length);
        };
        var send = function(callback, text)
        {
            callback(element.circleTarget, stringToNewUTF8(text));
        };
        var send_key = function(key)
        {
            _circle_web_text_input_key(element.circleTarget, key);
        };

        element.addEventListener(
            "compositionupdate", function(event) {
                if (element.circleTarget)
                {
                    send(_circle_web_text_input_compose, event.data || "");
                }
            });
        element.addEventListener(
            "compositionend", function(event) {
                if (!element.circleTarget)
                {
                    return;
                }
                if (event.data)
                {
                    send(_circle_web_text_input_commit, event.data);
                }
                else
                {
                    send(_circle_web_text_input_compose, "");
                }
                element.circleReset();
            });
        element.addEventListener(
            "input", function(event) {
                if (event.isComposing || !element.circleTarget)
                {
                    return;
                }
                var type = event.inputType || "";
                if (type === "insertLineBreak" || type === "insertParagraph")
                {
                    send_key(0x0d);
                }
                else if (type === "deleteContentBackward")
                {
                    send_key(0x08);
                }
                else if (type === "deleteContentForward")
                {
                    send_key(0x7f);
                }
                else if (type.startsWith("insert"))
                {
                    var text = event.data != null
                                   ? event.data
                                   : element.value.slice(placeholder.length);
                    if (text)
                    {
                        send(_circle_web_text_input_commit, text);
                    }
                }
                element.circleReset();
            });
    }
    element.circleTarget = target;
    element.circleReset();
    element.focus({preventScroll: true});
});

EM_JS(void, circle_blur_web_text_input, (), {
    var element = Module.circleTextInput;
    if (element && document.activeElement === element)
    {
        element.blur();
        if (Module.canvas)
        {
            Module.canvas.focus({preventScroll: true});
        }
    }
    if (element)
    {
        element.circleTarget = 0;
    }
});

EM_JS(void, circle_place_web_text_input,
      (float x, float y, float width, float height), {
          var element = Module.circleTextInput;
          if (!element || !Module.canvas)
          {
              return;
          }
          var bounds = Module.canvas.getBoundingClientRect();
          element.style.left = (bounds.left + window.scrollX + x) + "px";
          element.style.top = (bounds.top + window.scrollY + y) + "px";
          element.style.width = width + "px";
          element.style.height = height + "px";
      });

namespace circle::detail {

void start_web_text_input(scene& target)
{
    circle_focus_web_text_input(&target);
}

void stop_web_text_input()
{
    circle_blur_web_text_input();
}

void set_web_text_input_area(rect area)
{
    circle_place_web_text_input(area.x, area.y, area.width, area.height);
}

} // namespace circle::detail

#endif
