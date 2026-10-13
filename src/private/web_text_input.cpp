#ifdef __EMSCRIPTEN__

#    include "private/web_text_input.hpp"

#    include <circle/event.hpp>
#    include <circle/scene.hpp>

#    include <SDL3/SDL_clipboard.h>
#    include <emscripten/em_js.h>
#    include <emscripten/em_macros.h>

#    include <cstdint>
#    include <cstdlib>
#    include <functional>
#    include <map>
#    include <memory>
#    include <optional>
#    include <string>
#    include <utility>

namespace {

using js_string = std::unique_ptr<char, decltype(&std::free)>;

std::optional<std::string>* clipboard_capture{};

using clipboard_receiver = std::function<void(std::optional<std::string>)>;
std::map<int, clipboard_receiver> clipboard_reads;
int next_clipboard_read{};

void send_key(circle::scene& target, circle::key_code key,
              circle::key_modifiers modifiers)
{
    circle::key_event event;
    event.key = key;
    event.modifiers = modifiers;
    event.type = circle::key_event_type::press;
    target.send_key_event(event);
    event.type = circle::key_event_type::release;
    event.accepted = false;
    target.send_key_event(event);
}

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
    send_key(*target, static_cast<circle::key_code>(key),
             circle::key_modifiers::none);
}

EMSCRIPTEN_KEEPALIVE const char*
    circle_web_text_input_copy(circle::scene* target, int cut)
{
    static std::optional<std::string> copied;
    copied.reset();
    clipboard_capture = &copied;
    send_key(*target, cut ? circle::key_code::x : circle::key_code::c,
             circle::key_modifiers::left_control);
    clipboard_capture = nullptr;
    return copied ? copied->c_str() : nullptr;
}

EMSCRIPTEN_KEEPALIVE void circle_web_clipboard_read(int request, char* text)
{
    const js_string owned_text{text, &std::free};
    const auto found = clipboard_reads.find(request);
    if (found == clipboard_reads.end())
    {
        return;
    }
    auto receive = std::move(found->second);
    clipboard_reads.erase(found);
    receive(owned_text ? std::optional<std::string>{owned_text.get()}
                       : std::nullopt);
}

EMSCRIPTEN_KEEPALIVE void circle_web_text_input_paste(circle::scene* target,
                                                      char* text)
{
    const js_string owned_text{text, &std::free};
    SDL_SetClipboardText(owned_text.get());
    send_key(*target, circle::key_code::v, circle::key_modifiers::left_control);
}
}

EM_JS_DEPS(circle_web_text_input, "$stringToNewUTF8,$UTF8ToString");

EM_JS(void, circle_focus_web_text_input,
      (void* target, int multi_line, int hidden, const char* input_mode,
       const char* autocapitalize, int autocorrect),
      {
    var elements = Module.circleTextInputs;
    if (!elements)
    {
        var placeholder = " ";
        var create = function(tag)
        {
            var element = document.createElement(tag);
            element.setAttribute("autocomplete", "off");
            element.style.cssText =
                "position:absolute;left:0;top:0;width:1px;height:1px;" +
                "padding:0;border:0;opacity:0;resize:none;" +
                "pointer-events:none;font-size:16px";
            document.body.appendChild(element);

            element.circleReset = function()
            {
                element.value = placeholder;
                element.setSelectionRange(placeholder.length,
                                          placeholder.length);
            };
            var send = function(callback, text)
            {
                callback(element.circleTarget, stringToNewUTF8(text));
            };
            var send_key = function(key)
            {
                _circle_web_text_input_key(element.circleTarget, key);
            };

            element.addEventListener("compositionupdate", function(event) {
                if (element.circleTarget)
                {
                    send(_circle_web_text_input_compose, event.data || "");
                }
            });
            element.addEventListener("compositionend", function(event) {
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
            element.addEventListener("input", function(event) {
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
            var copy = function(event, cut)
            {
                if (!element.circleTarget)
                {
                    return;
                }
                event.preventDefault();
                var text =
                    _circle_web_text_input_copy(element.circleTarget, cut);
                if (text)
                {
                    event.clipboardData.setData("text/plain",
                                                UTF8ToString(text));
                }
                element.circleReset();
            };
            element.addEventListener(
                "copy", function(event) { copy(event, 0); });
            element.addEventListener(
                "cut", function(event) { copy(event, 1); });
            element.addEventListener(
                "paste", function(event) {
                    if (!element.circleTarget)
                    {
                        return;
                    }
                    event.preventDefault();
                    var text = event.clipboardData.getData("text/plain");
                    if (text)
                    {
                        send(_circle_web_text_input_paste, text);
                    }
                });
            element.addEventListener("keydown", function(event) {
                if (event.key === "Enter" && !event.code &&
                    element.circleTarget && element.tagName === "INPUT")
                {
                    event.preventDefault();
                    send_key(0x0d);
                }
            });
            return element;
        };
        window.addEventListener(
            "keydown",
            function(event) {
                var element = Module.circleTextInput;
                if (!element || !element.circleTarget ||
                    document.activeElement !== element ||
                    !(event.ctrlKey || event.metaKey) || event.altKey)
                {
                    return;
                }
                var key = event.key.toLowerCase();
                if (key === "c" || key === "x")
                {
                    element.select();
                    event.stopPropagation();
                }
                else if (key === "v")
                {
                    event.stopPropagation();
                }
            },
            true);
        elements = Module.circleTextInputs = {
            single: create("input"),
            multi: create("textarea")
        };
    }

    var element = multi_line ? elements.multi : elements.single;
    var previous = Module.circleTextInput;
    if (previous && previous !== element)
    {
        previous.circleTarget = 0;
        element.style.left = previous.style.left;
        element.style.top = previous.style.top;
        element.style.width = previous.style.width;
        element.style.height = previous.style.height;
    }
    Module.circleTextInput = element;

    if (!multi_line)
    {
        element.type = hidden ? "password" : "text";
    }
    element.inputMode = UTF8ToString(input_mode);
    element.setAttribute("autocapitalize", UTF8ToString(autocapitalize));
    element.setAttribute("autocorrect", autocorrect ? "on" : "off");
    element.spellcheck = !!autocorrect;
    element.circleTarget = target;
    element.circleReset();
    if (document.activeElement === element)
    {
        element.blur();
    }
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

EM_JS(void, circle_write_web_clipboard, (const char* text), {
    if (navigator.clipboard && navigator.clipboard.writeText)
    {
        navigator.clipboard.writeText(UTF8ToString(text))
            .catch(function() {});
    }
});

EM_JS(void, circle_read_web_clipboard, (int request), {
    if (!navigator.clipboard || !navigator.clipboard.readText)
    {
        _circle_web_clipboard_read(request, 0);
        return;
    }
    navigator.clipboard.readText().then(
        function(text) {
            _circle_web_clipboard_read(request, stringToNewUTF8(text));
        },
        function() { _circle_web_clipboard_read(request, 0); });
});

EM_JS(int, circle_web_clipboard_readable, (), {
    var clipboard = navigator.clipboard;
    return clipboard && clipboard.readText ? 1 : 0;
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

namespace {

bool has_hint(input_method_hints hints, input_method_hints hint)
{
    return (hints & hint) != input_method_hints::none;
}

const char* input_mode(input_method_hints hints)
{
    if (has_hint(hints, input_method_hints::digits_only))
    {
        return "numeric";
    }
    if (has_hint(hints, input_method_hints::formatted_numbers_only))
    {
        return "decimal";
    }
    if (has_hint(hints, input_method_hints::dialable_characters_only))
    {
        return "tel";
    }
    if (has_hint(hints, input_method_hints::email_characters_only))
    {
        return "email";
    }
    if (has_hint(hints, input_method_hints::url_characters_only))
    {
        return "url";
    }
    return "text";
}

const char* autocapitalize(input_method_hints hints)
{
    if (has_hint(hints, input_method_hints::uppercase_only) ||
        has_hint(hints, input_method_hints::prefer_uppercase))
    {
        return "characters";
    }
    if (has_hint(hints, input_method_hints::no_auto_uppercase) ||
        has_hint(hints, input_method_hints::hidden_text) ||
        has_hint(hints, input_method_hints::lowercase_only) ||
        has_hint(hints, input_method_hints::email_characters_only) ||
        has_hint(hints, input_method_hints::url_characters_only))
    {
        return "off";
    }
    return "sentences";
}

bool autocorrect(input_method_hints hints)
{
    return !has_hint(hints, input_method_hints::no_predictive_text) &&
           !has_hint(hints, input_method_hints::hidden_text) &&
           !has_hint(hints, input_method_hints::sensitive_data);
}

} // namespace

void start_web_text_input(scene& target, input_method_hints hints)
{
    circle_focus_web_text_input(
        &target, has_hint(hints, input_method_hints::multi_line),
        has_hint(hints, input_method_hints::hidden_text), input_mode(hints),
        autocapitalize(hints), autocorrect(hints));
}

void stop_web_text_input()
{
    circle_blur_web_text_input();
}

void write_web_clipboard(const std::string& text)
{
    if (clipboard_capture)
    {
        *clipboard_capture = text;
        return;
    }
    circle_write_web_clipboard(text.c_str());
}

void read_web_clipboard(clipboard_receiver receive)
{
    const int request = ++next_clipboard_read;
    clipboard_reads.emplace(request, std::move(receive));
    circle_read_web_clipboard(request);
}

bool web_clipboard_readable()
{
    return circle_web_clipboard_readable() != 0;
}

void set_web_text_input_area(rect area)
{
    circle_place_web_text_input(area.x, area.y, area.width, area.height);
}

} // namespace circle::detail

#endif
