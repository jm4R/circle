#pragma once

#include <circle/font.hpp>
#include <circle/utils/sdl_utils.hpp>

#include <cstddef>
#include <memory>
#include <string>

namespace circle {

struct font_database_impl;

class font_database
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

    sdl::font_context get(const font& f);

private:
    std::unique_ptr<font_database_impl> impl_;
};

} // namespace circle