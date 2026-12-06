#include "../stack_runtime.c"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

static uint8_t storage[0x420];
static uint8_t player[0x138];
static const char player_token = 'p';
static const char locker_token = 'l';
static const char foreign_token = 'f';
static const int32_t inventory_id = 12;
static const int32_t max_slots = 2;
static uint8_t resource[0x4d8];
static uint8_t other_resource[0x4d8];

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

static uintptr_t branch_destination(const uint8_t *instruction)
{
    int32_t relative;
    memcpy(&relative, instruction + 1, sizeof(relative));
    return (uintptr_t)((intptr_t)(instruction + 5) + relative);
}

static void verify_installed_storage_branches(const InventoryEntry *item, const InventoryEntry *merge_entry)
{
    const size_t branch_count = sizeof(branches) / sizeof(branches[0]);
    uint8_t *image = VirtualAlloc(NULL, game_image_size, MEM_RESERVE, PAGE_NOACCESS);
    assert(image != NULL);
    assert(VirtualAlloc(image, 0x1000, MEM_COMMIT, PAGE_READWRITE) == image);

    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)image;
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x100;
    IMAGE_NT_HEADERS64 *headers = (IMAGE_NT_HEADERS64 *)(image + dos->e_lfanew);
    headers->Signature = IMAGE_NT_SIGNATURE;
    headers->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    headers->OptionalHeader.SizeOfImage = game_image_size;
    assert(install_branches(image) == -1);
    headers->FileHeader.TimeDateStamp = game_timestamp;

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
    memcpy(image + 0x05ac4793, append, sizeof(append));
    memcpy(image + 0x05ac46d5, make_guid, sizeof(make_guid));
    memcpy(image + 0x05ac481f, increment, sizeof(increment));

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
    const uint8_t *cached_world = player;
    memcpy(player + component_inventory_id, &inventory_id, sizeof(inventory_id));
    memcpy(player + component_max_items, &max_slots, sizeof(max_slots));
    memcpy(player + component_cached_world, &cached_world, sizeof(cached_world));

    uint8_t record[0x38] = {0};
    const void *inventory_class = &player_token;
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
    class_child_of = mock_child_of;
    find_storage = mock_find_storage;
    get_world = mock_resolve;
    get_subsystem = mock_resolve;
    vanilla_inventory_full = mock_vanilla_full;
    vanilla_component_count = mock_vanilla_count;
    vanilla_has_space = mock_vanilla_space;
    default_limit = 5;

    const InventoryEntry one = { .item_type = resource, .count = 1 };
    const InventoryEntry attributed = { .item_type = resource, .count = 1, .attribute_count = 1 };
    assert(inventory_full(player, &inventory_id));
    assert(!lkq_entry_full(player, &inventory_id, &one));
    assert(lkq_entry_full(player, &inventory_id, &attributed));
    assert(lkq_should_search(storage, &one, &inventory_id));
    assert(lkq_find_merge(storage, &one, &inventory_id) == &entries[0]);
    assert(lkq_component_count_for_add(player, resource, 2) + 2 <= max_slots);
    assert(lkq_component_count_for_add(player, resource, 3) + 3 > max_slots);

    InventoryEntry requested[] = {one, one, { .item_type = other_resource, .count = 1 }};
    EntryArray batch = {requested, 3, 3};
    assert(component_has_space(player, &batch));
    requested[0].count = 2;
    assert(!component_has_space(player, &batch));

    ItemLimit override = { resource, type_name(resource), 2 };
    item_limits = &override;
    item_limit_count = 1;
    assert(lkq_should_search(storage, &one, &inventory_id));
    assert(lkq_find_merge(storage, &one, &inventory_id) == NULL);
    assert(entries[0].count == 3 && lkq_entry_full(player, &inventory_id, &one));

    inventory_class = &foreign_token;
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    assert(!lkq_should_search(storage, &one, &inventory_id));
    assert(!inventory_full(player, &inventory_id));
    assert(lkq_component_count_for_add(player, resource, 2) == 8);
    assert(component_has_space(player, &batch));
    puts("Native inventory admission, batching, merge, per-item override, and stock fallback passed.");

    inventory_class = &player_token;
    memcpy(record + 0x20, &inventory_class, sizeof(inventory_class));
    item_limits = NULL;
    item_limit_count = 0;
    verify_installed_storage_branches(&one, &entries[0]);
}
