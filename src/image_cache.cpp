#include <circle/image_cache.hpp>

#include "private/image_decode.hpp"

#include <include/codec/SkCodec.h>
#include <include/core/SkData.h>
#include <include/core/SkImageInfo.h>

#include <list>
#include <unordered_map>
#include <utility>

namespace circle {

namespace detail {

struct image_cache_impl
{
    struct entry
    {
        sk_sp<SkImage> image;
        std::size_t bytes{};
        std::list<std::string>::iterator position;
    };

    std::size_t capacity{image_cache::default_capacity};
    std::size_t bytes{};
    std::unordered_map<std::string, entry> entries;
    std::list<std::string> order;

    void erase(std::unordered_map<std::string, entry>::iterator found)
    {
        bytes -= found->second.bytes;
        order.erase(found->second.position);
        entries.erase(found);
    }

    void trim()
    {
        while (bytes > capacity && !order.empty())
        {
            erase(entries.find(order.back()));
        }
    }
};

sk_sp<SkImage> decode_image_file(const std::string& path)
{
    auto data = SkData::MakeFromFileName(path.c_str());
    if (!data)
    {
        return nullptr;
    }
    auto codec = SkCodec::MakeFromData(std::move(data));
    if (!codec)
    {
        return nullptr;
    }
    const auto info = codec->getInfo()
                          .makeColorType(kN32_SkColorType)
                          .makeAlphaType(kPremul_SkAlphaType);
    auto [image, result] = codec->getImage(info);
    if (result != SkCodec::kSuccess && result != SkCodec::kIncompleteInput)
    {
        return nullptr;
    }
    return image;
}

sk_sp<SkImage> image_cache_access::find(image_cache& cache,
                                        const std::string& source)
{
    auto& impl = *cache.impl_;
    const auto found = impl.entries.find(source);
    if (found == impl.entries.end())
    {
        return nullptr;
    }
    impl.order.splice(impl.order.begin(), impl.order, found->second.position);
    return found->second.image;
}

void image_cache_access::insert(image_cache& cache, const std::string& source,
                                sk_sp<SkImage> image)
{
    auto& impl = *cache.impl_;
    if (!image)
    {
        return;
    }
    if (const auto found = impl.entries.find(source);
        found != impl.entries.end())
    {
        impl.erase(found);
    }
    const auto bytes = image->imageInfo().computeMinByteSize();
    if (bytes > impl.capacity)
    {
        return;
    }
    impl.order.push_front(source);
    impl.entries.emplace(
        source,
        image_cache_impl::entry{std::move(image), bytes, impl.order.begin()});
    impl.bytes += bytes;
    impl.trim();
}

} // namespace detail

image_cache::image_cache() : impl_{std::make_unique<detail::image_cache_impl>()}
{
}

image_cache::~image_cache() = default;

void image_cache::set_capacity(std::size_t bytes)
{
    impl_->capacity = bytes;
    impl_->trim();
}

std::size_t image_cache::capacity() const
{
    return impl_->capacity;
}

std::size_t image_cache::size() const
{
    return impl_->bytes;
}

std::size_t image_cache::count() const
{
    return impl_->entries.size();
}

void image_cache::clear()
{
    impl_->entries.clear();
    impl_->order.clear();
    impl_->bytes = 0;
}

void image_cache::remove(const std::string& source)
{
    if (const auto found = impl_->entries.find(source);
        found != impl_->entries.end())
    {
        impl_->erase(found);
    }
}

} // namespace circle
