#include "NativeSourceTransferV2.hpp"
#include "NativeRecordRegion.h"
#include "NativeStringRegionInternal.h"
#include "SourceActorStringIngress.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace ores::source_transfer {
namespace {
constexpr size_t max_layout_nodes = 1024;
constexpr size_t max_layout_depth = 32;
constexpr size_t max_values = 131072;
constexpr size_t max_bytes = 32 * 1024 * 1024;
constexpr size_t max_array_items = 65536;
struct Budget {
    size_t values = max_values, bytes = max_bytes;
    bool consume(size_t text_bytes) {
        if (!values || text_bytes > bytes)
            return false;
        --values;
        bytes -= text_bytes;
        return true;
    }
};
bool validate(const OresSourceValueLayoutV2 &layout, uint64_t index, size_t depth,
              std::array<uint8_t, max_layout_nodes> &states) {
    if (index >= layout.node_count || depth > max_layout_depth || states[index] == 1)
        return false;
    if (states[index] == 2)
        return true;
    const auto &node = layout.nodes[index];
    if (node.reserved || node.child_begin > layout.edge_count || node.child_count > layout.edge_count - node.child_begin)
        return false;
    switch (node.kind) {
    case ORES_SOURCE_VALUE_INT:
    case ORES_SOURCE_VALUE_BOOL:
    case ORES_SOURCE_VALUE_STRING:
    case ORES_SOURCE_VALUE_VOID:
        if (node.schema || node.child_count || node.writable_fields)
            return false;
        break;
    case ORES_SOURCE_VALUE_RECORD:
        if (node.schema <= 0 || node.child_count > 16 || node.writable_fields >> node.child_count)
            return false;
        break;
    case ORES_SOURCE_VALUE_OPTION:
    case ORES_SOURCE_VALUE_RESULT:
        if (node.schema <= 0 || node.writable_fields || node.child_count != (node.kind == ORES_SOURCE_VALUE_OPTION ? 1u : 2u))
            return false;
        break;
    case ORES_SOURCE_VALUE_ARRAY:
        if (node.schema || node.writable_fields || node.child_count != 1)
            return false;
        break;
    default:
        return false;
    }
    states[index] = 1;
    for (uint64_t i = 0; i < node.child_count; ++i)
        if (!validate(layout, layout.edges[node.child_begin + i], depth + 1, states))
            return false;
    states[index] = 2;
    return true;
}
bool valid_scalar(uint32_t kind, int64_t value) {
    return (kind != ORES_SOURCE_VALUE_BOOL || value == 0 || value == 1) &&
           (kind != ORES_SOURCE_VALUE_VOID || value == 0);
}
bool freeze_value(const OresSourceValueLayoutV2 &layout, uint64_t index,
                  const OresSourceValueAccessV2 *access, int64_t raw, FrozenValue &out,
                  Budget &budget, size_t depth) {
    if (depth > max_layout_depth || !budget.consume(0))
        return false;
    const auto &node = layout.nodes[index];
    switch (node.kind) {
    case ORES_SOURCE_VALUE_INT:
    case ORES_SOURCE_VALUE_BOOL:
    case ORES_SOURCE_VALUE_VOID:
        out.scalar = raw;
        return valid_scalar(node.kind, raw);
    case ORES_SOURCE_VALUE_STRING: {
        const char *data = nullptr;
        size_t bytes = 0;
        if (!ores_string_region_view(raw, &data, &bytes) || bytes > budget.bytes ||
            !ores_source_actor_string_valid_utf8(data, bytes))
            return false;
        budget.bytes -= bytes;
        out.text.assign(data, bytes);
        return true;
    }
    case ORES_SOURCE_VALUE_RECORD: {
        if (ores_record_check_shape(raw, node.schema, node.child_count))
            return false;
        out.children.resize(node.child_count);
        for (uint64_t i = 0; i < node.child_count; ++i) {
            const auto field = ores_record_get(raw, node.schema, i);
            if (!freeze_value(layout, layout.edges[node.child_begin + i], access, field, out.children[i], budget, depth + 1))
                return false;
        }
        return true;
    }
    case ORES_SOURCE_VALUE_OPTION:
    case ORES_SOURCE_VALUE_RESULT: {
        if (ores_record_check_shape(raw, node.schema, 2))
            return false;
        const auto tag = ores_record_get(raw, node.schema, 0);
        const auto payload = ores_record_get(raw, node.schema, 1);
        if (tag != 0 && tag != 1)
            return false;
        out.scalar = tag;
        if (node.kind == ORES_SOURCE_VALUE_OPTION && !tag)
            return payload == 0;
        out.children.resize(1);
        const auto child = node.kind == ORES_SOURCE_VALUE_OPTION ? 0 : 1 - tag;
        return freeze_value(layout, layout.edges[node.child_begin + child], access, payload, out.children[0], budget, depth + 1);
    }
    case ORES_SOURCE_VALUE_ARRAY: {
        int64_t count = 0;
        if (!access || !access->size || !access->get || !access->size(access->context, raw, &count) ||
            count < 0 || static_cast<uint64_t>(count) > max_array_items || static_cast<uint64_t>(count) > budget.values)
            return false;
        out.children.resize(static_cast<size_t>(count));
        const auto child = layout.edges[node.child_begin];
        for (int64_t i = 0; i < count; ++i) {
            int64_t value = 0;
            if (!access->get(access->context, raw, i, &value) ||
                !freeze_value(layout, child, access, value, out.children[static_cast<size_t>(i)], budget, depth + 1))
                return false;
        }
        return true;
    }
    default:
        return false;
    }
}
bool thaw_value(const OresSourceValueLayoutV2 &layout, uint64_t index,
                const OresSourceValueAccessV2 *access, const FrozenValue &value, int64_t &out,
                Budget &budget, size_t depth) {
    if (depth > max_layout_depth || !budget.consume(value.text.size()))
        return false;
    const auto &node = layout.nodes[index];
    switch (node.kind) {
    case ORES_SOURCE_VALUE_INT:
    case ORES_SOURCE_VALUE_BOOL:
    case ORES_SOURCE_VALUE_VOID:
        out = value.scalar;
        return valid_scalar(node.kind, out) && value.children.empty();
    case ORES_SOURCE_VALUE_STRING:
        out = ores_string_region_owned_copy(value.text.data(), value.text.size());
        return out != 0 && value.children.empty();
    case ORES_SOURCE_VALUE_RECORD: {
        if (value.children.size() != node.child_count)
            return false;
        std::array<int64_t, 16> fields{};
        for (uint64_t i = 0; i < node.child_count; ++i)
            if (!thaw_value(layout, layout.edges[node.child_begin + i], access, value.children[i], fields[i], budget, depth + 1))
                return false;
        out = ores_record_new_mutable(node.schema, node.child_count, fields.data(), node.writable_fields);
        return out > 0;
    }
    case ORES_SOURCE_VALUE_OPTION:
    case ORES_SOURCE_VALUE_RESULT: {
        const auto tag = value.scalar;
        if (tag != 0 && tag != 1)
            return false;
        int64_t fields[] = {tag, 0};
        if (node.kind == ORES_SOURCE_VALUE_OPTION && !tag) {
            if (!value.children.empty())
                return false;
        } else {
            if (value.children.size() != 1)
                return false;
            const auto child = node.kind == ORES_SOURCE_VALUE_OPTION ? 0 : 1 - tag;
            if (!thaw_value(layout, layout.edges[node.child_begin + child], access, value.children[0], fields[1], budget, depth + 1))
                return false;
        }
        out = ores_record_new(node.schema, 2, fields);
        return out > 0;
    }
    case ORES_SOURCE_VALUE_ARRAY: {
        if (!access || !access->new_array || !access->add || value.children.size() > max_array_items ||
            !access->new_array(access->context, &out))
            return false;
        const auto child = layout.edges[node.child_begin];
        for (const auto &element : value.children) {
            int64_t item = 0;
            if (!thaw_value(layout, child, access, element, item, budget, depth + 1) || !access->add(access->context, out, item))
                return false;
        }
        return true;
    }
    default:
        return false;
    }
}
} // namespace
bool valid_layout(const OresSourceValueLayoutV2 &layout) {
    if (!layout.nodes || !layout.node_count || layout.node_count > max_layout_nodes ||
        layout.edge_count > 16 * max_layout_nodes || (layout.edge_count && !layout.edges))
        return false;
    std::array<uint8_t, max_layout_nodes> states{};
    return validate(layout, layout.root, 1, states);
}
bool freeze(const OresSourceValueLayoutV2 &layout, const OresSourceValueAccessV2 *access,
            int64_t value, FrozenValue &out) {
    if (!valid_layout(layout))
        return false;
    FrozenValue result;
    Budget budget;
    if (!freeze_value(layout, layout.root, access, value, result, budget, 1))
        return false;
    out = std::move(result);
    return true;
}
bool thaw(const OresSourceValueLayoutV2 &layout, const OresSourceValueAccessV2 *access,
          const FrozenValue &value, int64_t &out) {
    if (!valid_layout(layout))
        return false;
    int64_t result = 0;
    Budget budget;
    if (!thaw_value(layout, layout.root, access, value, result, budget, 1))
        return false;
    out = result;
    return true;
}
} // namespace ores::source_transfer
