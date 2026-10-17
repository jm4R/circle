#pragma once

#include <circle/export.hpp>

#include <circle/font.hpp>
#include <circle/utils/gfx.hpp>

#include <cstddef>
#include <memory>
#include <string>

namespace circle {

class runtime;
struct font_database_impl;

class CIRCLE_API font_database
{
public:
    explicit font_database();
    ~font_database();

    font_database(const font_database&) = delete;
    font_database& operator=(const font_database&) = delete;
    font_database(font_database&&) = default;
    font_database& operator=(font_database&&) = default;

    void add_file(const char* path);
    void add_memory(const std::byte* data, std::size_t length);

    void set_emergency_familly(std::string name);

    gfx::font_context get(const font& f);

private:
    std::size_t custom_font_count_for_test() const;
    const std::string& emergency_family_for_test() const;
    static void add_shared_memory(const std::byte* data, std::size_t length);

    std::unique_ptr<font_database_impl> impl_;
    friend class runtime;
    friend struct font_database_test_access;
};

} // namespace circle
