#ifndef LOCKER_QUICKSTACK_STACK_POLICY_H
#define LOCKER_QUICKSTACK_STACK_POLICY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The fields used by the policy match FUWEInventoryItem in build 0.2.0.1-141370. */
typedef struct {
    uint8_t replication[12];
    int32_t inventory_id;
    uint8_t item_id[16];
    const void *item_type;
    int32_t count;
    uint32_t padding;
    const void *attributes;
    int32_t attribute_count;
    int32_t attribute_capacity;
} InventoryEntry;

typedef struct {
    const InventoryEntry *entries;
    size_t entry_count;
    const void *inventory_class;
    uint32_t max_slots;
} InventorySlots;

typedef struct {
    const InventoryEntry *merge_entry;
    uint64_t room_in_existing_stacks;
    uint64_t room_in_free_slots;
} StackRoom;

/* Reads a logical inventory from a storage actor after the caller validates the game build. */
bool inventory_read_slots(const void *storage, int32_t inventory_id, InventorySlots *slots);

/* A stack limit of zero admits the item into free slots only, one unit per slot. */
StackRoom inventory_stack_room(const InventorySlots *slots, int32_t inventory_id,
    const void *item_type, uint32_t stack_limit);

#endif
