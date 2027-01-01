#include <circle/utils/font_database.hpp>

#include <circle/diagnostics.hpp>

#include "private/font_fallback.hpp"

#include <include/core/SkData.h>
#include <include/core/SkFontMgr.h>
#include <include/core/SkGraphics.h>
#include <include/core/SkTypeface.h>
#include <include/ports/SkFontMgr_data.h>

#if defined(__ANDROID__)
#    include <include/ports/SkFontMgr_android.h>
#    include <include/ports/SkFontScanner_FreeType.h>
#elif defined(__linux__)
#    include <include/ports/SkFontMgr_fontconfig.h>
#    include <include/ports/SkFontScanner_FreeType.h>
#elif defined(__APPLE__)
#    include <include/ports/SkFontMgr_mac_ct.h> // covers macOS and iOS
#elif defined(_WIN32)
#    include <include/ports/SkTypeface_win.h>
#endif

#include <algorithm>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace circle {

// ---------------------------------------------------------------------------
// Cache key: (family, weight, italic)  — size is NOT part of SkTypeface
// ---------------------------------------------------------------------------
struct typeface_key
{
    std::string family;
    int weight;
    bool italic;

    bool operator==(const typeface_key& o) const noexcept
    {
        return family == o.family && weight == o.weight && italic == o.italic;
    }
};

struct typeface_key_hash
{
    std::size_t operator()(const typeface_key& k) const noexcept
    {
        std::size_t h = std::hash<std::string>{}(k.family);
        h ^= std::hash<int>{}(k.weight) + 0x9e3779b9u + (h << 6) + (h >> 2);
        h ^= std::hash<bool>{}(k.italic) + 0x9e3779b9u + (h << 6) + (h >> 2);
        return h;
    }
};

namespace {

// The typeface of a registered family. Skia compares names exactly, while
// `family` is in lower case.
sk_sp<SkTypeface> match_registered(SkFontMgr& manager,
                                   const std::string& family,
                                   const SkFontStyle& style)
{
    for (int index = 0; index < manager.countFamilies(); ++index)
    {
        SkString name;
        manager.getFamilyName(index, &name);
        std::string normalized = name.c_str();
        std::transform(normalized.begin(), normalized.end(), normalized.begin(),
                       [](unsigned char value) { return std::tolower(value); });
        if (normalized == family)
        {
            return manager.matchFamilyStyle(name.c_str(), style);
        }
    }
    return nullptr;
}

sk_sp<SkFontMgr> make_system_font_mgr()
{
#if defined(__ANDROID__)
    return SkFontMgr_New_Android(nullptr, SkFontScanner_Make_FreeType());
#elif defined(__linux__)
    return SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType());
#elif defined(__APPLE__)
    return SkFontMgr_New_CoreText(nullptr); // covers macOS and iOS
#elif defined(_WIN32)
    return SkFontMgr_New_DirectWrite();
#else
    return nullptr; // WASM / other platforms: only bundled fonts available
#endif
}

sk_sp<SkTypeface> match_default_family(SkFontMgr& manager,
                                       const SkFontStyle& style)
{
#ifdef _WIN32
    // DirectWrite finds nothing without a family; this asks for the font of
    // the system instead.
    return manager.legacyMakeTypeface(nullptr, style);
#else
    sk_sp<SkTypeface> typeface{manager.matchFamilyStyle(nullptr, style)};
#    ifdef __APPLE__
    // Without a family, CoreText returns the default font in its regular
    // style, whatever style was asked for.
    if (typeface && typeface->fontStyle() != style)
    {
        SkString name;
        typeface->getFamilyName(&name);
        if (sk_sp<SkTypeface> styled{
                manager.matchFamilyStyle(name.c_str(), style)})
        {
            return styled;
        }
    }
#    endif
    return typeface;
#endif
}

class shared_font_repository
{
public:
    shared_font_repository()
    {
        // Cache statics must outlive the repository and every font database.
        SkGraphics::PurgeFontCache();
    }

    void retain_database()
    {
        std::lock_guard<std::mutex> lock{mutex_};
        ++active_databases_;
    }

    void release_database()
    {
        bool last;
        {
            std::lock_guard<std::mutex> lock{mutex_};
            last = --active_databases_ == 0;
        }
        if (last)
        {
            SkGraphics::PurgeFontCache();
        }
    }

    void add_memory(const std::byte* data, std::size_t length)
    {
        std::lock_guard<std::mutex> lock{mutex_};
        const auto duplicate = std::find_if(
            registered_data_.begin(), registered_data_.end(),
            [data](const auto& value) { return value->data() == data; });
        if (duplicate != registered_data_.end())
        {
            return;
        }
        if (auto value = SkData::MakeWithoutCopy(data, length))
        {
            registered_data_.push_back(std::move(value));
            custom_manager_.reset();
            cache_.clear();
        }
    }

    sk_sp<SkFontMgr> system_manager()
    {
        std::lock_guard<std::mutex> lock{mutex_};
        if (!manager_)
        {
            manager_ = make_system_font_mgr();
        }
        return manager_;
    }

    // Null when there is no such family.
    sk_sp<SkTypeface> match_family(const std::string& family,
                                   const SkFontStyle& style)
    {
        const auto system = system_manager();
        std::lock_guard<std::mutex> lock{mutex_};
        if (auto* registered = registered_manager())
        {
            if (auto typeface = match_registered(*registered, family, style))
            {
                return typeface;
            }
        }
        return system ? sk_sp<SkTypeface>{system->matchFamilyStyle(
                            family.c_str(), style)}
                      : nullptr;
    }

    sk_sp<SkTypeface> match(const std::string& family, const SkFontStyle& style)
    {
        const typeface_key key{family, style.weight(),
                               style.slant() != SkFontStyle::kUpright_Slant};
        std::lock_guard<std::mutex> lock{mutex_};
        if (const auto found = cache_.find(key); found != cache_.end())
        {
            return found->second;
        }
        if (!manager_)
        {
            manager_ = make_system_font_mgr();
        }
        sk_sp<SkTypeface> typeface;
        if (auto* registered = registered_manager();
            registered && !family.empty())
        {
            typeface = match_registered(*registered, family, style);
        }
        if (!typeface && manager_)
        {
            if (!family.empty())
            {
                typeface = sk_sp<SkTypeface>(
                    manager_->matchFamilyStyle(family.c_str(), style));
            }
            if (!typeface)
            {
                typeface = match_default_family(*manager_, style);
            }
        }
        if (!typeface && custom_manager_)
        {
            const int count = custom_manager_->countFamilies();
            if (count > 0)
            {
                SkString name;
                custom_manager_->getFamilyName(0, &name);
                typeface = sk_sp<SkTypeface>(
                    custom_manager_->matchFamilyStyle(name.c_str(), style));
            }
        }
        cache_.emplace(key, typeface);
        return typeface;
    }

private:
    // Null without registered fonts. Needs the lock.
    SkFontMgr* registered_manager()
    {
        if (!custom_manager_ && !registered_data_.empty())
        {
            custom_manager_ = SkFontMgr_New_Custom_Data(
                SkSpan(registered_data_.data(), registered_data_.size()));
        }
        return custom_manager_.get();
    }

    std::mutex mutex_;
    std::size_t active_databases_{};
    std::vector<sk_sp<SkData>> registered_data_;
    sk_sp<SkFontMgr> custom_manager_;
    sk_sp<SkFontMgr> manager_;
    std::unordered_map<typeface_key, sk_sp<SkTypeface>, typeface_key_hash>
        cache_;
};

shared_font_repository& shared_fonts()
{
    static shared_font_repository value;
    return value;
}

} // namespace

namespace detail {

sk_sp<SkFontMgr> fallback_font_manager()
{
    return shared_fonts().system_manager();
}

} // namespace detail

// ---------------------------------------------------------------------------
// Pimpl
// ---------------------------------------------------------------------------
struct font_database_impl
{
    font_database_impl() { shared_fonts().retain_database(); }
    ~font_database_impl()
    {
        typeface_cache.clear();
        custom_mgr.reset();
        shared_fonts().release_database();
    }

    std::vector<sk_sp<SkData>> registered_data;
    sk_sp<SkFontMgr> custom_mgr; // bundled fonts (lazy)
    std::string emergency_family;
    std::unordered_map<typeface_key, sk_sp<SkTypeface>, typeface_key_hash>
        typeface_cache;

    // Null without registered fonts.
    SkFontMgr* custom()
    {
        if (!custom_mgr && !registered_data.empty())
        {
            custom_mgr = SkFontMgr_New_Custom_Data(
                SkSpan(registered_data.data(), registered_data.size()));
        }
        return custom_mgr.get();
    }

    sk_sp<SkTypeface> match(const std::string& family, const SkFontStyle& style)
    {
        // 1. The family itself, among the added fonts and then elsewhere
        if (!family.empty())
        {
            if (auto* manager = custom())
            {
                if (auto tf = match_registered(*manager, family, style))
                {
                    return tf;
                }
            }
            if (auto tf = shared_fonts().match_family(family, style))
            {
                return tf;
            }
        }

        // 2. Emergency family in custom fonts
        if (auto* manager = custom(); manager && !emergency_family.empty())
        {
            if (auto tf = match_registered(*manager, emergency_family, style))
            {
                return tf;
            }
        }

        // 3. Shared immutable system repository.
        if (auto tf = shared_fonts().match(family, style))
        {
            return tf;
        }

        // 4. Any bundled font as last resort
        if (auto* manager = custom())
        {
            const int count = manager->countFamilies();
            for (int i = 0; i < count; ++i)
            {
                SkString name;
                manager->getFamilyName(i, &name);
                if (sk_sp<SkTypeface> tf{
                        manager->matchFamilyStyle(name.c_str(), style)})
                {
                    return tf;
                }
            }
        }

        return nullptr;
    }
};

// ---------------------------------------------------------------------------
// font_database
// ---------------------------------------------------------------------------
font_database::font_database() : impl_{std::make_unique<font_database_impl>()}
{
}

font_database::~font_database() = default;
font_database::font_database(font_database&&) noexcept = default;
font_database& font_database::operator=(font_database&&) noexcept = default;

void font_database::add_shared_memory(const std::byte* data, std::size_t length)
{
    shared_fonts().add_memory(data, length);
}

void font_database::add_file(const char* path)
{
    auto data = SkData::MakeFromFileName(path);
    if (data)
    {
        impl_->registered_data.push_back(std::move(data));
        impl_->custom_mgr.reset();
        impl_->typeface_cache.clear();
    }
}

void font_database::add_memory(const std::byte* data, std::size_t length)
{
    auto skData = SkData::MakeWithoutCopy(data, length);
    if (skData)
    {
        impl_->registered_data.push_back(std::move(skData));
        impl_->custom_mgr.reset();
        impl_->typeface_cache.clear();
    }
}

void font_database::set_emergency_family(std::string name)
{
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    impl_->emergency_family = std::move(name);
}

std::size_t font_database::custom_font_count_for_test() const
{
    return impl_->registered_data.size();
}

const std::string& font_database::emergency_family_for_test() const
{
    return impl_->emergency_family;
}

gfx::font_context font_database::get(const font& f)
{
    auto family = *f.family;
    std::transform(family.begin(), family.end(), family.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    const bool is_italic = *f.italic;
    int weight = static_cast<int>(*f.weight);
    if (*f.bold && weight < static_cast<int>(font_weight::bold))
    {
        weight = static_cast<int>(font_weight::bold);
    }

    const typeface_key key{family, weight, is_italic};

    auto it = impl_->typeface_cache.find(key);
    if (it == impl_->typeface_cache.end())
    {
        const SkFontStyle sk_style(weight, SkFontStyle::kNormal_Width,
                                   is_italic ? SkFontStyle::kItalic_Slant
                                             : SkFontStyle::kUpright_Slant);

        auto tf = impl_->match(family, sk_style);
        if (!tf)
        {
            report_diagnostic(
                {diagnostic_category::resources,
                 "No font found, so text stays invisible. Add one with "
                 "font_database::add_memory() or add_file()."});
        }
        it = impl_->typeface_cache.emplace(key, std::move(tf)).first;
    }
    if (!it->second)
    {
        return {};
    }

    const float size_px =
        (*f.pixel_size > 0)
            ? static_cast<float>(*f.pixel_size)
            : static_cast<float>(*f.point_size) * (96.0f / 72.0f);

    return gfx::font_context{it->second.get(), size_px,
                             is_italic && !it->second->isItalic()};
}

} // namespace circle