#pragma once

#include <cmath>

namespace circle {

using easing_curve = float (*)(float);

namespace easing {

constexpr inline auto pi_val = 3.14159265358979323846f;

template <int N>
constexpr float ipow(float x) noexcept
{
    auto res = 1.0f;
    for (int i = 0; i < N; ++i)
    {
        res *= x;
    }
    return res;
}

constexpr inline auto in_out = [](float x, easing_curve in, easing_curve out) {
    if (x < 0.5f)
    {
        return in(x * 2) / 2;
    }
    else
    {
        return out((x - 0.5f) * 2) / 2 + 0.5f;
    }
};

constexpr inline auto in2_out = [](float x, easing_curve in, easing_curve out) {
    constexpr float bias = 0.25f;
    if (x < bias)
    {
        return in(x / bias) * bias;
    }
    else
    {
        return bias + out((x - bias) / (1.0f - bias)) * (1.0f - bias);
    }
};

constexpr inline easing_curve linear = [](float x) { return x; };

constexpr inline easing_curve in_quad = [](float x) { return x * x; };
constexpr inline easing_curve out_quad = [](float x) {
    return 1.0f - (1.0f - x) * (1.0f - x);
};
constexpr inline easing_curve in_out_quad = [](float x) {
    return in_out(x, in_quad, out_quad);
};
constexpr inline easing_curve out_in_quad = [](float x) {
    return in_out(x, out_quad, in_quad);
};
constexpr inline easing_curve in2_out_quad = [](float x) {
    return in2_out(x, in_quad, out_quad);
};

constexpr inline easing_curve in_cubic = [](float x) { return x * x * x; };
constexpr inline easing_curve out_cubic = [](float x) {
    return 1.0f - ipow<3>(1.0f - x);
};
constexpr inline easing_curve in_out_cubic = [](float x) {
    return in_out(x, in_cubic, out_cubic);
};
constexpr inline easing_curve out_in_cubic = [](float x) {
    return in_out(x, out_cubic, in_cubic);
};

constexpr inline easing_curve in_quart = [](float x) { return x * x * x * x; };
constexpr inline easing_curve out_quart = [](float x) {
    return 1.0f - ipow<4>(1.0f - x);
};
constexpr inline easing_curve in_out_quart = [](float x) {
    return in_out(x, in_quart, out_quart);
};
constexpr inline easing_curve out_in_quart = [](float x) {
    return in_out(x, out_quart, in_quart);
};

constexpr inline easing_curve in_quint = [](float x) {
    return x * x * x * x * x;
};
constexpr inline easing_curve out_quint = [](float x) {
    return 1.0f - ipow<5>(1.0f - x);
};
constexpr inline easing_curve in_out_quint = [](float x) {
    return in_out(x, in_quint, out_quint);
};
constexpr inline easing_curve out_in_quint = [](float x) {
    return in_out(x, out_quint, in_quint);
};

// Qt keeps exponential endpoint corrections in the interior samples.
constexpr inline easing_curve in_expo = [](float x) {
    return x == 0.f || x == 1.f ? x : std::pow(2.f, 10.f * (x - 1.f)) - .001f;
};
constexpr inline easing_curve out_expo = [](float x) {
    return x == 1.f ? 1.f : 1.001f * (1.f - std::pow(2.f, -10.f * x));
};
constexpr inline easing_curve in_out_expo = [](float x) {
    if (x == 0.f || x == 1.f)
    {
        return x;
    }
    if (x < .5f)
    {
        return .5f * std::pow(2.f, 20.f * x - 10.f) - .0005f;
    }
    return 1.0005f * (1.f - .5f * std::pow(2.f, 10.f - 20.f * x));
};

constexpr inline easing_curve out_in_expo = [](float x) {
    return in_out(x, out_expo, in_expo);
};

constexpr inline easing_curve in_circ = [](float x) {
    return 1.0f - std::sqrt(1.0f - x * x);
};
constexpr inline easing_curve out_circ = [](float x) {
    return std::sqrt(1.0f - (x - 1.0f) * (x - 1.0f));
};
constexpr inline easing_curve in_out_circ = [](float x) {
    return in_out(x, in_circ, out_circ);
};
constexpr inline easing_curve out_in_circ = [](float x) {
    return in_out(x, out_circ, in_circ);
};

constexpr inline easing_curve in_back = [](float x) {
    constexpr float c1 = 1.70158f, c3 = c1 + 1.0f;
    return c3 * x * x * x - c1 * x * x;
};
constexpr inline easing_curve out_back = [](float x) {
    constexpr float c1 = 1.70158f, c3 = c1 + 1.0f;
    return 1.0f + c3 * ipow<3>(x - 1.0f) + c1 * ipow<2>(x - 1.0f);
};
constexpr inline easing_curve in_out_back = [](float x) {
    constexpr float overshoot = 1.70158f * 1.525f;
    const float t = x < .5f ? 2.f * x : 2.f * x - 2.f;
    const float bend =
        (overshoot + 1.f) * t + (x < .5f ? -overshoot : overshoot);
    return .5f * t * t * bend + (x < .5f ? 0.f : 1.f);
};
constexpr inline easing_curve out_in_back = [](float x) {
    return in_out(x, out_back, in_back);
};

constexpr inline easing_curve in_elastic = [](float x) -> float {
    constexpr float c4 = (2.0f * pi_val) / 3.0f;
    return x == 0.0f   ? 0.0f
           : x == 1.0f ? 1.0f
                       : -std::pow(2.0f, 10.0f * x - 10.0f) *
                             std::sin((x * 10.0f - 10.75f) * c4);
};
constexpr inline easing_curve out_elastic = [](float x) -> float {
    constexpr float c4 = (2.0f * pi_val) / 3.0f;
    return x == 0.0f   ? 0.0f
           : x == 1.0f ? 1.0f
                       : std::pow(2.0f, -10.0f * x) *
                                 std::sin((x * 10.0f - 0.75f) * c4) +
                             1.0f;
};
constexpr inline easing_curve in_out_elastic = [](float x) {
    return in_out(x, in_elastic, out_elastic);
};
constexpr inline easing_curve out_in_elastic = [](float x) {
    if (x == 0.f || x == .5f || x == 1.f)
    {
        return x;
    }
    // Qt retains amplitude 1 for each half-sized change, shifting the phase.
    constexpr float period = .3f, phase = period / 12.f;
    const bool first_half = x < .5f;
    const float t = first_half ? 2.f * x : 2.f * x - 2.f;
    const float wave = std::sin((t - phase) * 2.f * pi_val / period);
    const float decay = std::pow(2.f, (first_half ? -10.f : 10.f) * t);
    return .5f + (first_half ? decay * wave : -decay * wave);
};

constexpr inline easing_curve out_bounce = [](float x) -> float {
    constexpr float n1 = 7.5625f, d1 = 2.75f;
    if (x < 1.0f / d1)
    {
        return n1 * x * x;
    }
    if (x < 2.0f / d1)
    {
        x -= 1.5f / d1;
        return n1 * x * x + 0.75f;
    }
    if (x < 2.5f / d1)
    {
        x -= 2.25f / d1;
        return n1 * x * x + 0.9375f;
    }
    x -= 2.625f / d1;
    return n1 * x * x + 0.984375f;
};
constexpr inline easing_curve in_bounce = [](float x) {
    return 1.0f - out_bounce(1.0f - x);
};
constexpr inline easing_curve in_out_bounce = [](float x) {
    return in_out(x, in_bounce, out_bounce);
};
constexpr inline easing_curve out_in_bounce = [](float x) {
    const auto half = [](float t) {
        if (t == 1.f)
        {
            return .5f;
        }
        const float value = out_bounce(t);
        return t < 4.f / 11.f ? .5f * value : value - .5f;
    };
    return x < .5f ? half(2.f * x) : 1.f - half(2.f - 2.f * x);
};

constexpr inline easing_curve source = [](float) { return 0.0f; };
constexpr inline easing_curve target = [](float) { return 1.0f; };
constexpr inline easing_curve jump = [](float x) {
    return x > 0.5f ? 1.0f : 0.0f;
};

} // namespace easing
} // namespace circle
