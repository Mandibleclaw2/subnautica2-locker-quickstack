#include "../stack_policy.h"

#undef NDEBUG
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const char titanium = 't';
    const char quartz = 'q';
    const InventoryEntry entries[] = {
        { .inventory_id = 42, .item_type = &titanium, .count = 150 },
        { .inventory_id = 42, .item_type = &titanium, .count = 98 },
        { .inventory_id = 42, .item_type = &titanium, .count = 10, .attribute_count = 1 },
        { .inventory_id = 42, .item_type = &quartz, .count = 3 },
        { .inventory_id = 88, .item_type = &titanium, .count = 20 },
    };

    const char player_class = 'p';
    uint8_t containers[2][0x38] = {{0}};
    const int32_t other_id = 88;
    const int32_t target_id = 42;
    const int32_t target_capacity = 4;
    const void *class_pointer = &player_class;
    memcpy(containers[0], &other_id, sizeof(other_id));
    memcpy(containers[1], &target_id, sizeof(target_id));
    memcpy(containers[1] + 0x20, &class_pointer, sizeof(class_pointer));
    memcpy(containers[1] + 0x30, &target_capacity, sizeof(target_capacity));

    uint8_t storage[0x420] = {0};
    const struct { const void *data; int32_t count; int32_t capacity; } container_array = { containers, 2, 2 },
        item_array = { entries, 5, 5 };
    memcpy(storage + 0x2f0, &container_array, sizeof(container_array));
    memcpy(storage + 0x410, &item_array, sizeof(item_array));

    InventorySlots slots;
    assert(!inventory_read_slots(storage, 43, &slots));
    assert(!inventory_read_slots(storage, 88, &slots));
    assert(inventory_read_slots(storage, target_id, &slots));
    assert(slots.entries == entries && slots.entry_count == 5 && slots.inventory_class == &player_class);

    assert(inventory_find_merge(&slots, 42, &titanium, 99) == &entries[1]);
    assert(inventory_find_merge(&slots, 42, &titanium, 999) == &entries[0]);
    assert(inventory_find_merge(&slots, 42, &titanium, 1) == NULL);
    assert(inventory_find_merge(&slots, 42, &titanium, 0) == NULL);
    assert(inventory_find_merge(&slots, 42, &quartz, 999) == &entries[3]);
    assert(inventory_find_merge(&slots, 88, &titanium, 99) == &entries[4]);
    assert(inventory_find_merge(&slots, 42, &titanium, 2) == NULL);
    assert(entries[0].count == 150);
    StackRoom room = inventory_stack_room(&slots, target_id, &titanium, 99);
    assert(room.occupied_slots == 4 && room.free_slots == 0 && room.room_in_existing_stacks == 1);
    const char silver = 's';
    const InventoryEntry example[] = {
        { .inventory_id = 42, .item_type = &silver, .count = 5 },
        { .inventory_id = 42, .item_type = &titanium, .count = 5 },
        { .inventory_id = 42, .item_type = &quartz, .count = 4 },
    };
    slots = (InventorySlots){ example, 3, &player_class, 35 };
    room = inventory_stack_room(&slots, target_id, &silver, 10);
    assert(room.occupied_slots == 3 && room.free_slots == 32 && room.room_in_existing_stacks == 5);
    puts("Stack limits, inventory isolation, attributes, and existing stack preservation passed.");
}
