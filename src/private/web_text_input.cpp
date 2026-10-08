#ifdef __EMSCRIPTEN__

#    include "private/web_text_input.hpp"

#    include <emscripten/em_js.h>

EM_JS(void, circle_focus_web_text_input, (), {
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
    }
    element.focus({preventScroll : true});
});

EM_JS(void, circle_blur_web_text_input, (), {
    var element = Module.circleTextInput;
    if (element && document.activeElement == element)
    {
        element.blur();
        if (Module.canvas)
        {
            Module.canvas.focus({preventScroll : true});
        }
    }
});

namespace circle::detail {

void start_web_text_input()
{
    circle_focus_web_text_input();
}

void stop_web_text_input()
{
    circle_blur_web_text_input();
}

} // namespace circle::detail

#endif
