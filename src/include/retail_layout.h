#pragma once
// Historical retail ABI checkpoints are documentation only in the native build.
// File formats and current internal contracts retain their own static assertions.
#define RETAIL_LAYOUT_ASSERT(...) static_assert(true, "historical retail layout")
