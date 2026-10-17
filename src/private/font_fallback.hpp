#pragma once

#include <include/core/SkFontMgr.h>
#include <include/core/SkRefCnt.h>

namespace circle::detail {

// The platform font manager used for per-character fallback while shaping;
// null where only bundled fonts exist (WebAssembly).
sk_sp<SkFontMgr> fallback_font_manager();

} // namespace circle::detail
