#include "stack_policy.h"

#include <string.h>

enum {
    storage_containers_offset = 0x2f0,
    storage_items_offset = 0x410
};

typedef struct {
    const void *data;
    int32_t count;
    int32_t capacity;
} UnrealArray;

typedef struct {
    int32_t inventory_id;
    uint8_t location_and_padding[28];
    const void *inventory_class;
    uint8_t weak_actor[8];
    int32_t max_slots;
    uint8_t communal_and_padding[4];
} StorageContainer;

_Static_assert(sizeof(InventoryEntry) == 0x40, "Unexpected inventory entry size");
_Static_assert(offsetof(InventoryEntry, inventory_id) == 0x0c, "Unexpected inventory ID offset");
_Static_assert(offsetof(InventoryEntry, item_type) == 0x20, "Unexpected item type offset");
_Static_assert(offsetof(InventoryEntry, count) == 0x28, "Unexpected item count offset");
_Static_assert(offsetof(InventoryEntry, attribute_count) == 0x38, "Unexpected attribute count offset");
_Static_assert(sizeof(StorageContainer) == 0x38, "Unexpected storage container size");
_Static_assert(offsetof(StorageContainer, inventory_class) == 0x20, "Unexpected inventory class offset");
_Static_assert(offsetof(StorageContainer, max_slots) == 0x30, "Unexpected inventory capacity offset");
_Static_assert(sizeof(UnrealArray) == 0x10, "Unexpected array header size");

bool inventory_read_slots(const void *storage, int32_t inventory_id, InventorySlots *slots)
{
    if (storage == NULL || slots == NULL || inventory_id < 0) {
        return false;
    }

    const uint8_t *bytes = storage;
    UnrealArray containers;
    UnrealArray entries;
    memcpy(&containers, bytes + storage_containers_offset, sizeof(containers));
    memcpy(&entries, bytes + storage_items_offset, sizeof(entries));
    if (containers.data == NULL || containers.count <= 0 || containers.count > containers.capacity ||
        entries.count < 0 || entries.count > entries.capacity || (entries.count > 0 && entries.data == NULL)) {
        return false;
    }

    const uint8_t *records = containers.data;
    for (int32_t index = 0; index < containers.count; ++index) {
        StorageContainer record;
        memcpy(&record, records + (size_t)index * sizeof(record), sizeof(record));
        if (record.inventory_id != inventory_id) {
            continue;
        }
        if (record.max_slots < 0 || record.inventory_class == NULL) {
            return false;
        }
        *slots = (InventorySlots){ entries.data, (size_t)entries.count, record.inventory_class,
            (uint32_t)record.max_slots };
        return true;
    }
    return false;
}

const InventoryEntry *inventory_find_merge(const InventorySlots *slots, int32_t inventory_id,
    const void *item_type, uint32_t stack_limit)
{
    if (item_type == NULL || stack_limit < 2) {
        return NULL;
    }
    for (size_t index = 0; index < slots->entry_count; ++index) {
        const InventoryEntry *entry = &slots->entries[index];
        if (entry->inventory_id == inventory_id && entry->item_type == item_type &&
            entry->attribute_count == 0 && entry->count > 0 && (uint32_t)entry->count < stack_limit) {
            return entry;
        }
    }
    return NULL;
}

StackRoom inventory_stack_room(const InventorySlots *slots, int32_t inventory_id,
    const void *item_type, uint32_t stack_limit)
{
    StackRoom room = {0};
    for (size_t index = 0; index < slots->entry_count; ++index) {
        const InventoryEntry *entry = &slots->entries[index];
        if (entry->inventory_id != inventory_id || entry->count <= 0) {
            continue;
        }
        ++room.occupied_slots;
        if (item_type != NULL && entry->item_type == item_type && entry->attribute_count == 0 &&
            (uint32_t)entry->count < stack_limit) {
            room.room_in_existing_stacks += stack_limit - (uint32_t)entry->count;
        }
    }
    if (room.occupied_slots < slots->max_slots) {
        room.free_slots = slots->max_slots - room.occupied_slots;
    }
    return room;
}
