#pragma once
#include "NativeSourceRecursiveTransferV2.h"
#include <string>
#include <vector>

namespace ores::source_transfer {
/* A scheduler-owned bounded value. No invocation pointer, record handle or
 * array token survives freeze. Thaw allocates only in the recipient owner. */
struct FrozenValue {
    int64_t scalar = 0;
    std::string text;
    std::vector<FrozenValue> children;
};
bool valid_layout(const OresSourceValueLayoutV2 &layout);
bool freeze(const OresSourceValueLayoutV2 &layout, const OresSourceValueAccessV2 *access,
            int64_t value, FrozenValue &out);
bool thaw(const OresSourceValueLayoutV2 &layout, const OresSourceValueAccessV2 *access,
          const FrozenValue &value, int64_t &out);
} // namespace ores::source_transfer
