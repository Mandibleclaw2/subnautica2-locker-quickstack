#include "../stack_runtime.c"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static uint8_t storage[0x420];
static uint8_t component[0x138];
_Alignas(8) static const char player_token = 'p';
_Alignas(8) static const char locker_token = 'l';
_Alignas(8) static const char floating_token = 'b';
_Alignas(8) static const char foreign_token = 'f';
static const int32_t inventory_id = 12;
static const int32_t max_slots = 2;
static uint8_t resource[0x4d8];
static uint8_t other_resource[0x4d8];
static uint8_t foreign_type[0x4d8];

extern uintptr_t run_storage_branch(const void *entry, const void *storage_actor, const InventoryEntry *item, const int32_t *id);

static const void *mock_find_storage(const void *subsystem, const int32_t *id)
{
    (void)subsystem;
    return *id == inventory_id ? storage : NULL;
}

static const void *mock_resolve(const void *object)
{
    return object;
}

static bool mock_child_of(const void *type, const void *parent)
{
    return type == parent;
}

static bool mock_vanilla_full(const void *owner, const int32_t *id)
{
    (void)owner;
    (void)id;
    return false;
}

static int32_t mock_vanilla_count(const void *component)
{
    (void)component;
    return 8;
}

static bool mock_vanilla_space(const void *component, const EntryArray *requested)
{
    (void)component;
    (void)requested;
    return true;
}

static int32_t mock_grow_array(uint32_t layout, EntryArray *array, int32_t *capacity)
{
    assert(layout == 0x840);
    *capacity = array->count + 1;
    array->data = realloc(array->data, (size_t)*capacity * sizeof(*array->data));
    assert(array->data != NULL);
    return array->count;
}

static void mock_copy_entry(InventoryEntry *out, const InventoryEntry *entry)
{
    *out = *entry;
}

static int add_notifications;
static int remove_notifications;
static int busy_resets;

static void mock_view_add(void *view, const InventoryEntry *entry)
{
    (void)view;
    (void)entry;
    ++add_notifications;
}

static void mock_view_remove(void *view, const InventoryEntry *entry)
{
    (void)view;
    (void)entry;
    ++remove_notifications;
}

static void mock_clear_item_busy(void *model)
{
    uint8_t *row = model;
    assert(row[item_view_busy] != 0);
    row[item_view_busy] = 0;
    ++busy_resets;
}

static uintptr_t branch_destination(const uint8_t *instruction)
{
    int32_t relative;
    memcpy(&relative, instruction + 1, sizeof(relative));
    return (uintptr_t)((intptr_t)(instruction + 5) + relative);
}

static void verify_installed_storage_branches(const GameBuild *build, const InventoryEntry *item, const InventoryEntry *merge_entry)
{
    const Branch *branches = build->branches;
    const size_t branch_count = slot_capacity_enabled() ? build->branch_count : 2;
    uint8_t *image = VirtualAlloc(NULL, build->image_size, MEM_RESERVE, PAGE_NOACCESS);
    assert(image != NULL);
    assert(VirtualAlloc(image, 0x1000, MEM_COMMIT, PAGE_READWRITE) == image);

    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)image;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x100;
    IMAGE_NT_HEADERS64 *headers = (IMAGE_NT_HEADERS64 *)(image + dos->e_lfanew);
    headers->Signature = IMAGE_NT_SIGNATURE;
    headers->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    headers->OptionalHeader.SizeOfImage = build->image_size;
    assert(install_branches(image) == -1);
    headers->FileHeader.TimeDateStamp = build->timestamp;

    for (size_t index = 0; index < branch_count; ++index) {
        const Branch *branch = &branches[index];
        uint8_t *site = image + branch->rva;
        assert(VirtualAlloc(site, branch->length, MEM_COMMIT, PAGE_READWRITE) != NULL);
        memcpy(site, branch->expected, branch->length);
    }
    const Branch *last = &branches[branch_count - 1];
    image[last->rva] ^= 1;
    assert(install_branches(image) == -2);
    for (size_t index = 0; index < branch_count - 1; ++index) {
        const Branch *branch = &branches[index];
        assert(memcmp(image + branch->rva, branch->expected, branch->length) == 0);
    }
    image[last->rva] ^= 1;

    /* Test continuations stand in for native append and merge. They never touch game state. */
    static const uint8_t append[] = {0xb8, 1, 0, 0, 0, 0xc3};
    static const uint8_t make_guid[] = {0xb8, 2, 0, 0, 0, 0xc3};
    static const uint8_t increment[] = {0x48, 0x89, 0xf8, 0xc3};
    memcpy(image + build->lkq_new_entry, append, sizeof(append));
    memcpy(image + build->lkq_make_guid, make_guid, sizeof(make_guid));
    memcpy(image + build->lkq_increment_entry, increment, sizeof(increment));

    DWORD previous;
    for (size_t index = 0; index < branch_count; ++index) {
        const Branch *branch = &branches[index];
        assert(VirtualProtect(image + branch->rva, branch->length, PAGE_EXECUTE_READ, &previous));
    }
    assert(install_branches(image) == 1);

    for (size_t index = 0; index < branch_count; ++index) {
        const Branch *branch = &branches[index];
        uint8_t *site = image + branch->rva;
        assert(site[0] == branch->instruction);
        const uint8_t *relay = (const uint8_t *)branch_destination(site);
        assert(relay[0] == 0xff && relay[1] == 0x25);
        assert(pointer_at(relay, 6) == branch->target);
        MEMORY_BASIC_INFORMATION memory;
        assert(VirtualQuery(site, &memory, sizeof(memory)) != 0 && memory.Protect == PAGE_EXECUTE_READ);
    }

    assert(run_storage_branch(image + branches[0].rva, storage, item, &inventory_id) == 2);
    assert(run_storage_branch(image + branches[1].rva, storage, item, &inventory_id) == (uintptr_t)merge_entry);
    default_limit = 2;
    assert(run_storage_branch(image + branches[1].rva, storage, item, &inventory_id) == 1);
    assert(VirtualFree((void *)branch_destination(image + branches[0].rva), 0, MEM_RELEASE));
    assert(VirtualFree(image, 0, MEM_RELEASE));
    puts("Build and signature rejection, all branch relays, and the executed storage merge branches passed.");
}

int main(void)
{
    const uint8_t *cached_world = component;
    memcpy(component + component_inventory_id, &inventory_id, sizeof(inventory_id));
    memcpy(component + component_max_items, &max_slots, sizeof(max_slots));
    memcpy(component + component_cached_world, &cached_world, sizeof(cached_world));

    uint8_t record[0x38] = {0};
    const void *inventory_class = &locker_token;
    memcpy(record, &inventory_id, sizeof(inventory_id));
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    memcpy(record + 0x30, &max_slots, sizeof(max_slots));

    InventoryEntry entries[] = {
        { .inventory_id = 12, .item_type = resource, .count = 3 },
        { .inventory_id = 12, .item_type = other_resource, .count = 4 },
        { .inventory_id = 89, .item_type = resource, .count = 1 },
    };
    const struct { const void *data; int32_t count; int32_t capacity; }
        container_array = { record, 1, 1 },
        item_array = { entries, 3, 3 };
    memcpy(storage + 0x2f0, &container_array, sizeof(container_array));
    memcpy(storage + 0x410, &item_array, sizeof(item_array));
    player_class = &player_token;
    locker_class = &locker_token;
    floating_class = &floating_token;
    locker_stack_slots = true;
    class_child_of = mock_child_of;
    find_storage = mock_find_storage;
    get_world = mock_resolve;
    get_subsystem = mock_resolve;
    vanilla_inventory_full = mock_vanilla_full;
    vanilla_component_count = mock_vanilla_count;
    vanilla_has_space = mock_vanilla_space;
    default_limit = 5;

    grow_array = mock_grow_array;
    copy_entry = mock_copy_entry;
    vanilla_view_add = mock_view_add;
    vanilla_view_remove = mock_view_remove;
    clear_item_busy = mock_clear_item_busy;

    const InventoryEntry one = { .item_type = resource, .count = 1 };
    const InventoryEntry attributed = { .item_type = resource, .count = 1, .attribute_count = 1 };
    assert(inventory_full(component, &inventory_id));
    assert(!lkq_entry_full(component, &inventory_id, &one));
    assert(!lkq_component_full(component, &one));
    const InventoryEntry unfamiliar = { .item_type = foreign_type, .count = 1 };
    assert(lkq_entry_full(component, &inventory_id, &unfamiliar));
    assert(lkq_component_full(component, &unfamiliar));
    InventorySlots slots;
    assert(component_slots(component, &slots, &(int32_t){0}));
    assert(inventory_stack_room(&slots, inventory_id, NULL, 0).occupied_slots == 2);
    entries[0].item_id[0] = 1;
    entries[1].item_id[0] = 2;
    EntryArray view_rows;
    assert(view_items(component, &view_rows) == &view_rows);
    assert(view_rows.count == 2 && view_count(component) == 2);
    assert(view_rows.data[0].count == 3 && view_rows.data[1].count == 4);
    free(view_rows.data);

    uint8_t view[0xf0] = {0};
    uint8_t row[item_view_busy + 1] = {0};
    const void *view_component = component;
    memcpy(view + inventory_view_component, &view_component, sizeof(view_component));
    memcpy(row + item_view_guid, entries[0].item_id, sizeof(entries[0].item_id));
    const void *row_data[] = { row };
    const struct { const void *const *data; int32_t count; int32_t capacity; } view_models = { row_data, 1, 1 };
    memcpy(view + inventory_view_models, &view_models, sizeof(view_models));
    view_add(view, &entries[0]);
    view_add(view, &entries[1]);
    assert(add_notifications == 1);
    row[item_view_busy] = 1;
    view_remove(view, &entries[1]);
    assert(row[item_view_busy] == 1 && busy_resets == 0);
    view_remove(view, &entries[0]);
    assert(row[item_view_busy] == 0 && busy_resets == 1 && remove_notifications == 0);
    view_remove(view, &entries[0]);
    assert(busy_resets == 1);
    entries[0].count = 0;
    view_remove(view, &entries[0]);
    assert(remove_notifications == 1);
    entries[0].count = 3;
    inventory_class = &floating_token;
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    assert(inventory_full(component, &inventory_id));
    assert(!lkq_entry_full(component, &inventory_id, &one));
    inventory_class = &locker_token;
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    assert(lkq_entry_full(component, &inventory_id, &attributed));
    assert(lkq_should_search(storage, &one, &inventory_id));
    assert(lkq_find_merge(storage, &one, &inventory_id) == &entries[0]);
    assert(lkq_component_count_for_add(component, resource, 2) + 2 <= max_slots);
    assert(lkq_component_count_for_add(component, resource, 3) + 3 > max_slots);

    InventoryEntry requested[] = {one, one, { .item_type = other_resource, .count = 1 }};
    EntryArray batch = {requested, 3, 3};
    assert(component_has_space(component, &batch));
    requested[0].count = 2;
    assert(!component_has_space(component, &batch));

    resource[type_usable] = 1;
    other_resource[type_usable] = 1;
    other_resource[type_pickup_destination] = pickup_toolbar_and_equip_if_new;
    const InventoryEntry fish = { .item_type = other_resource, .count = 1 };
    assert(!lkq_should_search(storage, &one, &inventory_id));
    assert(!lkq_should_search(storage, &fish, &inventory_id));
    assert(lkq_entry_full(component, &inventory_id, &one));
    assert(lkq_entry_full(component, &inventory_id, &fish));

    stack_inventory_usables = true;
    assert(lkq_should_search(storage, &one, &inventory_id));
    assert(lkq_should_search(storage, &fish, &inventory_id));
    assert(lkq_find_merge(storage, &one, &inventory_id) == &entries[0]);
    assert(lkq_find_merge(storage, &fish, &inventory_id) == &entries[1]);
    assert(!lkq_entry_full(component, &inventory_id, &one));
    assert(!lkq_entry_full(component, &inventory_id, &fish));
    assert(lkq_component_count_for_add(component, other_resource, 1) + 1 <= max_slots);
    assert(lkq_component_count_for_add(component, other_resource, 2) + 2 > max_slots);
    assert(!lkq_should_search(storage, &attributed, &inventory_id));

    other_resource[type_tool] = 1;
    assert(!lkq_should_search(storage, &fish, &inventory_id));
    other_resource[type_tool] = 0;
    other_resource[type_unique] = 1;
    assert(!lkq_should_search(storage, &fish, &inventory_id));
    other_resource[type_unique] = 0;
    other_resource[type_pickup_destination] = 2; /* Equipment */
    assert(!lkq_should_search(storage, &fish, &inventory_id));
    other_resource[type_pickup_destination] = pickup_toolbar_and_equip_if_new;

    const int32_t captured = 1;
    memcpy(resource + type_captured_tag_count, &captured, sizeof(captured));
    assert(!lkq_should_search(storage, &one, &inventory_id));
    memset(resource + type_captured_tag_count, 0, sizeof(captured));
    entries[1].attribute_count = 1;
    assert(lkq_find_merge(storage, &fish, &inventory_id) == NULL);
    entries[1].attribute_count = 0;

    stack_inventory_usables = false;
    resource[type_usable] = 0;
    other_resource[type_usable] = 0;
    other_resource[type_pickup_destination] = pickup_inventory;

    ItemLimit override = { resource, type_name(resource), 2 };
    item_limits = &override;
    item_limit_count = 1;
    assert(lkq_should_search(storage, &one, &inventory_id));
    assert(lkq_find_merge(storage, &one, &inventory_id) == NULL);
    assert(entries[0].count == 3 && lkq_entry_full(component, &inventory_id, &one));

    inventory_class = &player_token;
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    assert(!inventory_full(component, &inventory_id));
    assert(lkq_component_count_for_add(component, resource, 2) == 8);
    assert(component_has_space(component, &batch));
    assert(lkq_should_search(storage, &one, &inventory_id));
    backpack_stack_slots = true;
    assert(inventory_full(component, &inventory_id));
    assert(view_count(component) == 2);
    assert(lkq_entry_full(component, &inventory_id, &one));
    const InventoryEntry other = { .item_type = other_resource, .count = 1 };
    assert(!lkq_entry_full(component, &inventory_id, &other));
    backpack_stack_slots = false;

    inventory_class = &foreign_token;
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    assert(!lkq_should_search(storage, &one, &inventory_id));
    assert(!inventory_full(component, &inventory_id));
    assert(lkq_component_count_for_add(component, resource, 2) == 8);
    assert(component_has_space(component, &batch));
    puts("Native inventory admission, batching, merge, per-item override, and stock fallback passed.");

    inventory_class = &player_token;
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    item_limits = NULL;
    item_limit_count = 0;
    for (size_t index = 0; index < sizeof(game_builds) / sizeof(game_builds[0]); ++index) {
        for (int use_slots = 0; use_slots < 2; ++use_slots) {
            default_limit = 5;
            locker_stack_slots = use_slots != 0;
            verify_installed_storage_branches(&game_builds[index], &one, &entries[0]);
        }
    }
}
