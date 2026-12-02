# Godot-style plugin adapter sketch

Each independently built extension owns its own `circle::embedded_view`; the
engine does not create or schedule Circle objects:

```cpp
class plugin_control : public engine_custom_view {
public:
    void init(void* current_gl_context) override {
        view.initialize_opengl(current_gl_context);
        root = view.make_content<plugin_ui>();
    }
    void resize(int width, int height, float dpr) override {
        view.set_size(width, height, dpr);
    }
    void process(float delta) override {
        view.update(std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::duration<float>{delta}));
    }
    void draw() override { view.render(); } // engine presents later
    void input(engine_event native) override {
        circle::event translated = translate(native);
        view.handle_event(translated);
    }
private:
    circle::embedded_view view;
    circle::ptr<plugin_ui> root;
};
```

Two instances or two DLL/SO plugins need no shared Circle-aware coordinator.
They may share the engine GL context: Circle internally shares only the GPU
device while each view retains its own runtime, queue, scene and clock.
