#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <limits.h>
#include <string.h>

#include "stack_policy.h"

enum {
    ue4ss_timestamp = 0x6af51acf,
    component_inventory_id = 0x128,
    component_max_items = 0x134,
    component_cached_world = 0xb8,
    type_pickup_destination = 0x128,
    type_unique = 0x12a,
    type_unique_per_category = 0x12b,
    type_captured_tag_count = 0x220,
    type_usable = 0x4d2,
    type_tool = 0x4d4,
    type_non_singleton = 0x4d7,
    pickup_inventory = 0,
    pickup_toolbar_and_equip_if_new = 13,
    object_name = 0x18,
    inventory_view_component = 0x70,
    inventory_view_models = 0xe0,
    item_view_guid = 0x6c,
    item_view_busy = 0xb0
};

typedef struct {
    InventoryEntry *data;
    int32_t count;
    int32_t capacity;
} EntryArray;

typedef struct {
    const void *type;
    uint64_t name;
    uint32_t limit;
} ItemLimit;

typedef const void *(*FindStorage)(const void *, const int32_t *);
typedef const void *(*ResolveObject)(const void *);
typedef bool (*InventoryFull)(const void *, const int32_t *);
typedef bool (*ComponentSpace)(const void *, const EntryArray *);
typedef bool (*ComponentFull)(const void *);
typedef int32_t (*ComponentCount)(const void *);
typedef EntryArray *(*GetItems)(const void *, EntryArray *);
typedef int32_t (*GrowArray)(uint32_t, EntryArray *, int32_t *);
typedef void (*CopyEntry)(InventoryEntry *, const InventoryEntry *);
typedef void (*ViewItemChanged)(void *, const InventoryEntry *);
typedef void (*ClearItemBusy)(void *);
typedef bool (*ClassChildOf)(const void *, const void *);

static const void *player_class;
static const void *locker_class;
static const void *floating_class;
static ClassChildOf class_child_of;
static ItemLimit *item_limits;
static size_t item_limit_count;
static uint32_t default_limit;
static bool installed;
static bool locker_stack_slots;
static bool backpack_stack_slots;
static bool stack_inventory_usables;

static FindStorage find_storage;
static ResolveObject get_world;
static ResolveObject get_subsystem;
static InventoryFull vanilla_inventory_full;
static ComponentSpace vanilla_has_space;
static ComponentFull vanilla_component_full;
static ComponentCount vanilla_component_count;
static GetItems vanilla_view_items;
static GrowArray grow_array;
static CopyEntry copy_entry;
static ViewItemChanged vanilla_view_add;
static ViewItemChanged vanilla_view_remove;
static ClearItemBusy clear_item_busy;

/* These destinations resume the stock allocation and update code. */
const void *lkq_make_guid;
const void *lkq_new_entry;
const void *lkq_increment_entry;

static int32_t integer_at(const void *object, size_t offset)
{
    int32_t value;
    memcpy(&value, (const uint8_t *)object + offset, sizeof(value));
    return value;
}

static const void *pointer_at(const void *object, size_t offset)
{
    const void *value;
    memcpy(&value, (const uint8_t *)object + offset, sizeof(value));
    return value;
}

static uint8_t byte_at(const void *object, size_t offset)
{
    return ((const uint8_t *)object)[offset];
}

static uint64_t type_name(const void *type)
{
    uint64_t name;
    memcpy(&name, (const uint8_t *)type + object_name, sizeof(name));
    return name;
}

static uint32_t type_limit(const void *type)
{
    if (type == NULL || byte_at(type, type_unique) || byte_at(type, type_unique_per_category) ||
        byte_at(type, type_tool) || integer_at(type, type_captured_tag_count) != 0) {
        return 0;
    }
    const bool usable = byte_at(type, type_usable) != 0;
    if (usable && !stack_inventory_usables) {
        return 0;
    }
    const uint8_t destination = byte_at(type, type_pickup_destination);
    if (destination != pickup_inventory && (!usable || destination != pickup_toolbar_and_equip_if_new)) {
        return 0;
    }
    for (size_t index = 0; index < item_limit_count; ++index) {
        const ItemLimit *rule = &item_limits[index];
        if (rule->type == type && rule->name == type_name(type)) {
            return rule->limit;
        }
    }
    return default_limit;
}

static uint32_t entry_limit(const InventoryEntry *entry)
{
    return entry != NULL && entry->attribute_count == 0 ? type_limit(entry->item_type) : 0;
}

static bool scoped_slots(const void *storage, int32_t inventory_id, InventorySlots *slots)
{
    if (!inventory_read_slots(storage, inventory_id, slots)) {
        return false;
    }
    const void *inventory_class = slots->inventory_class;
    if ((uintptr_t)inventory_class & 1) {
        return false;
    }
    return class_child_of(inventory_class, player_class) || class_child_of(inventory_class, locker_class) ||
        (floating_class != NULL && class_child_of(inventory_class, floating_class));
}

static bool slot_capacity_enabled(void)
{
    return locker_stack_slots || backpack_stack_slots;
}

static bool stack_slots(const void *storage, int32_t id, InventorySlots *slots)
{
    if (!slot_capacity_enabled() || !inventory_read_slots(storage, id, slots)) {
        return false;
    }
    const void *inventory_class = slots->inventory_class;
    return !((uintptr_t)inventory_class & 1) &&
        ((backpack_stack_slots && class_child_of(inventory_class, player_class)) ||
            (locker_stack_slots && (class_child_of(inventory_class, locker_class) ||
                (floating_class != NULL && class_child_of(inventory_class, floating_class)))));
}

static bool component_slots(const void *component, InventorySlots *slots, int32_t *id)
{
    *id = integer_at(component, component_inventory_id);
    const void *world = pointer_at(component, component_cached_world);
    if (world == NULL) {
        world = get_world(component);
    }
    const void *subsystem = world == NULL ? NULL : get_subsystem(world);
    const void *storage = subsystem == NULL ? NULL : find_storage(subsystem, id);
    int32_t capacity = integer_at(component, component_max_items);
    if (capacity < 0 || !stack_slots(storage, *id, slots)) {
        return false;
    }
    slots->max_slots = (uint32_t)capacity;
    return true;
}

bool lkq_should_search(const void *storage, const InventoryEntry *entry, const int32_t *id)
{
    InventorySlots slots;
    return entry->item_type != NULL &&
        (byte_at(entry->item_type, type_non_singleton) ||
            (entry_limit(entry) > 0 && scoped_slots(storage, *id, &slots)));
}

const InventoryEntry *lkq_find_merge(const void *storage, const InventoryEntry *entry, const int32_t *id)
{
    InventorySlots slots;
    const uint32_t limit = entry_limit(entry);
    if (limit > 0 && scoped_slots(storage, *id, &slots)) {
        return inventory_find_merge(&slots, *id, entry->item_type, limit);
    }

    /* Mirror the stock scan for an item outside the configured stacking policy. */
    const InventoryEntry *items = pointer_at(storage, 0x410);
    const int32_t count = integer_at(storage, 0x418);
    for (int32_t index = 0; index < count; ++index) {
        if (items[index].inventory_id == *id && items[index].item_type == entry->item_type) {
            return &items[index];
        }
    }
    return NULL;
}

static bool inventory_full(const void *subsystem, const int32_t *id)
{
    InventorySlots slots;
    if (!stack_slots(find_storage(subsystem, id), *id, &slots)) {
        return vanilla_inventory_full(subsystem, id);
    }
    return inventory_stack_room(&slots, *id, NULL, 0).free_slots == 0;
}

bool lkq_entry_full(const void *subsystem, const int32_t *id, const InventoryEntry *entry)
{
    InventorySlots slots;
    const void *storage = find_storage(subsystem, id);
    if (storage == NULL) {
        return true;
    }
    if (!stack_slots(storage, *id, &slots)) {
        return vanilla_inventory_full(subsystem, id);
    }
    StackRoom room = inventory_stack_room(&slots, *id, entry->item_type, entry_limit(entry));
    return room.room_in_existing_stacks == 0 && room.free_slots == 0;
}

bool lkq_component_full(const void *component, const InventoryEntry *entry)
{
    int32_t id;
    InventorySlots slots;
    if (!component_slots(component, &slots, &id)) {
        return vanilla_component_full(component);
    }
    StackRoom room = inventory_stack_room(&slots, id, entry->item_type, entry_limit(entry));
    return room.room_in_existing_stacks == 0 && room.free_slots == 0;
}

int32_t lkq_component_count_for_add(const void *component, const void *item_type, int32_t quantity)
{
    int32_t id;
    InventorySlots slots;
    if (quantity <= 0 || !component_slots(component, &slots, &id) || slots.max_slots == INT_MAX) {
        return vanilla_component_count(component);
    }

    const uint32_t limit = type_limit(item_type);
    StackRoom room = inventory_stack_room(&slots, id, item_type, limit);
    bool fits = (uint32_t)quantity <= room.room_in_existing_stacks + (uint64_t)room.free_slots * (limit == 0 ? 1 : limit);
    /* These call sites compare (return value + quantity) with the component's slot limit. */
    return (int32_t)slots.max_slots - quantity + (fits ? 0 : 1);
}

static bool component_has_space(const void *component, const EntryArray *requested)
{
    int32_t id;
    InventorySlots slots;
    if (!component_slots(component, &slots, &id)) {
        return vanilla_has_space(component, requested);
    }
    if (requested == NULL || requested->count < 0 || requested->count > requested->capacity ||
        (requested->count > 0 && requested->data == NULL)) {
        return false;
    }

    uint64_t free_slots = inventory_stack_room(&slots, id, NULL, 0).free_slots;
    for (int32_t index = 0; index < requested->count; ++index) {
        const InventoryEntry *item = &requested->data[index];
        const uint32_t limit = entry_limit(item);
        uint64_t units = item->count > 0 ? (uint32_t)item->count : 1;
        uint64_t needed = units;
        if (limit > 0) {
            int32_t previous = 0;
            while (previous < index &&
                (requested->data[previous].item_type != item->item_type || requested->data[previous].attribute_count != 0)) {
                ++previous;
            }
            if (previous < index) {
                continue;
            }
            for (int32_t next = index + 1; next < requested->count; ++next) {
                const InventoryEntry *same = &requested->data[next];
                if (same->item_type == item->item_type && same->attribute_count == 0) {
                    units += same->count > 0 ? (uint32_t)same->count : 1;
                }
            }
            StackRoom room = inventory_stack_room(&slots, id, item->item_type, limit);
            needed = units > room.room_in_existing_stacks
                ? (units - room.room_in_existing_stacks + limit - 1) / limit : 0;
        }
        if (needed > free_slots) {
            return false;
        }
        free_slots -= needed;
    }
    return true;
}

/* The inventory screen otherwise expands the same stored entry into one row per unit. */
static EntryArray *view_items(const void *component, EntryArray *out)
{
    int32_t id;
    InventorySlots slots;
    if (!component_slots(component, &slots, &id)) {
        return vanilla_view_items(component, out);
    }

    *out = (EntryArray){0};
    for (size_t index = 0; index < slots.entry_count; ++index) {
        const InventoryEntry *entry = &slots.entries[index];
        if (entry->inventory_id == id && entry->count > 0) {
            int32_t row = out->count;
            if (row == out->capacity) {
                /* Layout argument mirrors the game's 64-byte inventory array with 8-byte alignment. */
                row = grow_array(0x840, out, &out->capacity);
            }
            out->count = row + 1;
            copy_entry(&out->data[row], entry);
        }
    }
    return out;
}

static int32_t view_count(const void *component)
{
    int32_t id;
    InventorySlots slots;
    if (component_slots(component, &slots, &id)) {
        return (int32_t)inventory_stack_room(&slots, id, NULL, 0).occupied_slots;
    }
    return vanilla_component_count(component);
}

static uint8_t *find_view_item(const void *view, const InventoryEntry *entry)
{
    uint8_t *const *models = pointer_at(view, inventory_view_models);
    const int32_t count = integer_at(view, inventory_view_models + 8);
    const int32_t capacity = integer_at(view, inventory_view_models + 12);
    if (models != NULL && count <= capacity) {
        for (int32_t index = 0; index < count; ++index) {
            uint8_t *model = models[index];
            if (model != NULL && memcmp(model + item_view_guid, entry->item_id, sizeof(entry->item_id)) == 0) {
                return model;
            }
        }
    }
    return NULL;
}

static void view_add(void *view, const InventoryEntry *entry)
{
    const void *component = pointer_at(view, inventory_view_component);
    int32_t id;
    InventorySlots slots;
    if (component != NULL && component_slots(component, &slots, &id) && find_view_item(view, entry) != NULL) {
        return;
    }
    vanilla_view_add(view, entry);
}

static void view_remove(void *view, const InventoryEntry *entry)
{
    const void *component = pointer_at(view, inventory_view_component);
    int32_t id;
    InventorySlots slots;
    if (component != NULL && component_slots(component, &slots, &id)) {
        for (size_t index = 0; index < slots.entry_count; ++index) {
            const InventoryEntry *stored = &slots.entries[index];
            if (stored->inventory_id == id && stored->count > 0 &&
                memcmp(stored->item_id, entry->item_id, sizeof(entry->item_id)) == 0) {
                /* A successful partial transfer keeps the model the stock UI would have removed. */
                uint8_t *model = find_view_item(view, entry);
                if (model != NULL && model[item_view_busy] != 0) {
                    clear_item_busy(model);
                }
                return;
            }
        }
    }
    vanilla_view_remove(view, entry);
}

extern void lkq_merge_begin(void);
extern void lkq_merge_select(void);
extern void lkq_move_full(void);
extern void lkq_add_type_full(void);
extern void lkq_component_entry_full(void);
extern void lkq_count_one_rsi(void);
extern void lkq_count_one_rbp(void);
extern void lkq_count_requested_rbp(void);
extern void lkq_count_requested_rsi(void);

typedef struct {
    size_t rva;
    uint8_t instruction;
    const uint8_t *expected;
    size_t length;
    const void *target;
} Branch;

#define BRANCH(rva, instruction, expected, target) {rva, instruction, (const uint8_t *)expected, sizeof(expected) - 1, (const void *)target}
#define JUMP(rva, expected, target) BRANCH(rva, 0xe9, expected, target)
#define CALL(rva, expected, target) BRANCH(rva, 0xe8, expected, target)

/* The shared inventory code moved by the same offset in build 142521. */
#define INVENTORY_BRANCHES(shift) \
    JUMP(0x05ac46bf - (shift), "\x48\x85\xc0\x0f\x84\xcb\x00\x00\x00\x44\x38\xb8\xd7\x04\x00\x00\x0f\x84\xbe\x00\x00\x00", lkq_merge_begin), \
    JUMP(0x05ac4760 - (shift), "\x8b\x95\x18\x04\x00\x00\x41\x8b\xcf\x85\xd2\x7e\x26\x4c\x8b\x46\x20\x48\x8b\xbd\x10\x04\x00\x00\x4c\x39\x47\x20\x75\x0b\x8b\x03\x39\x47\x0c\x0f\x84\x96\x00\x00\x00\xff\xc1\x48\x83\xc7\x40\x3b\xca\x7c\xe5", lkq_merge_select), \
    JUMP(0x05ad3340 - (shift), "\x48\x89\x5c\x24\x08", inventory_full), \
    JUMP(0x05ad1310 - (shift), "\x48\x89\x5c\x24\x08", component_has_space), \
    CALL(0x05ad40b1 - (shift), "\xe8\x8a\xf2\xff\xff", lkq_move_full), \
    CALL(0x05adbecf - (shift), "\xe8\x6c\x74\xff\xff", lkq_add_type_full), \
    CALL(0x05ac6e5b - (shift), "\xe8\xe0\xc4\x00\x00", lkq_entry_full), \
    CALL(0x05ac6bfc - (shift), "\xe8\x4f\xc6\x00\x00", lkq_component_entry_full), \
    CALL(0x05ac4908 - (shift), "\xe8\x23\xff\x00\x00", lkq_count_one_rsi), \
    CALL(0x05ac49ca - (shift), "\xe8\x61\xfe\x00\x00", lkq_count_requested_rbp), \
    CALL(0x05ac4a23 - (shift), "\xe8\x08\xfe\x00\x00", lkq_count_one_rbp), \
    CALL(0x05ac38e6 - (shift), "\xe8\x45\x0f\x01\x00", lkq_count_one_rbp), \
    CALL(0x05ac391f - (shift), "\xe8\x0c\x0f\x01\x00", lkq_count_one_rbp), \
    CALL(0x05ac7b48 - (shift), "\xe8\xe3\xcc\x00\x00", lkq_count_one_rsi), \
    CALL(0x05ac7efd - (shift), "\xe8\x2e\xc9\x00\x00", lkq_count_requested_rsi),

static const Branch branches_141370[] = {
    INVENTORY_BRANCHES(0)
    CALL(0x06cb0568, "\xe8\xd3\xec\xe1\xfe", view_items),
    CALL(0x069f5aa3, "\xe8\xc8\xef\x2b\x00", view_add),
    CALL(0x069f5c23, "\xe8\x88\xf0\x2b\x00", view_remove),
    CALL(0x06c9fd61, "\xe8\xca\x4a\xe3\xfe", view_count),
    CALL(0x06c9fd81, "\xe8\xaa\x4a\xe3\xfe", view_count),
};

static const Branch branches_142521[] = {
    INVENTORY_BRANCHES(0x4fd0)
    CALL(0x06cabb28, "\xe8\x43\xe7\xe1\xfe", view_items),
    CALL(0x069f1493, "\xe8\x98\xeb\x2b\x00", view_add),
    CALL(0x069f1613, "\xe8\x58\xec\x2b\x00", view_remove),
    CALL(0x06c9b371, "\xe8\xea\x44\xe3\xfe", view_count),
    CALL(0x06c9b391, "\xe8\xca\x44\xe3\xfe", view_count),
};

#undef INVENTORY_BRANCHES

#undef CALL
#undef JUMP
#undef BRANCH

typedef struct {
    uint32_t timestamp;
    uint32_t image_size;
    const Branch *branches;
    size_t branch_count;
    size_t find_storage;
    size_t get_world;
    size_t get_subsystem;
    size_t vanilla_component_full;
    size_t vanilla_component_count;
    size_t vanilla_view_items;
    size_t grow_array;
    size_t copy_entry;
    size_t vanilla_view_add;
    size_t vanilla_view_remove;
    size_t clear_item_busy;
    size_t lkq_make_guid;
    size_t lkq_new_entry;
    size_t lkq_increment_entry;
} GameBuild;

static const GameBuild game_builds[] = {
    { /* 0.2.0.1-141370 */
        .timestamp = 0xf73574dc, .image_size = 0x0d559000,
        .branches = branches_141370, .branch_count = sizeof(branches_141370) / sizeof(Branch),
        .find_storage = 0x5acb760,
        .get_world = 0x3ae9e30,
        .get_subsystem = 0x5acbd00,
        .vanilla_component_full = 0x5ad3250,
        .vanilla_component_count = 0x5ad4830,
        .vanilla_view_items = 0x5acf240,
        .grow_array = 0x12170e0,
        .copy_entry = 0x5abd770,
        .vanilla_view_add = 0x6cb4a70,
        .vanilla_view_remove = 0x6cb4cb0,
        .clear_item_busy = 0x6c9f8c0,
        .lkq_make_guid = 0x5ac46d5,
        .lkq_new_entry = 0x5ac4793,
        .lkq_increment_entry = 0x5ac481f,
    },
    { /* 0.2.0.2-142521 */
        .timestamp = 0x0238b1c8, .image_size = 0x0d552000,
        .branches = branches_142521, .branch_count = sizeof(branches_142521) / sizeof(Branch),
        .find_storage = 0x5ac6790,
        .get_world = 0x3ae6470,
        .get_subsystem = 0x5ac6d30,
        .vanilla_component_full = 0x5ace280,
        .vanilla_component_count = 0x5acf860,
        .vanilla_view_items = 0x5aca270,
        .grow_array = 0x12170e0,
        .copy_entry = 0x5ab87a0,
        .vanilla_view_add = 0x6cb0030,
        .vanilla_view_remove = 0x6cb0270,
        .clear_item_busy = 0x6c9aed0,
        .lkq_make_guid = 0x5abf705,
        .lkq_new_entry = 0x5abf7c3,
        .lkq_increment_entry = 0x5abf84f,
    },
};

static const IMAGE_NT_HEADERS64 *module_headers(const uint8_t *base)
{
    if (base == NULL) {
        return NULL;
    }
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return NULL;
    }
    const IMAGE_NT_HEADERS64 *headers = (const IMAGE_NT_HEADERS64 *)(base + dos->e_lfanew);
    return headers->Signature == IMAGE_NT_SIGNATURE && headers->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC
        ? headers : NULL;
}

static void write_indirect_jump(uint8_t *at, const void *target)
{
    static const uint8_t jump[] = {0xff, 0x25, 0, 0, 0, 0};
    memcpy(at, jump, sizeof(jump));
    memcpy(at + sizeof(jump), &target, sizeof(target));
}

static uint8_t *allocate_branch_table(uint8_t *image, size_t image_size)
{
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    for (size_t offset = image_size; offset < 0x70000000; offset += info.dwAllocationGranularity) {
        uintptr_t candidate = ((uintptr_t)image + offset) & ~(uintptr_t)(info.dwAllocationGranularity - 1);
        uint8_t *table = VirtualAlloc((void *)candidate, info.dwPageSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        if (table != NULL) {
            return table;
        }
    }
    return NULL;
}

static int install_branches(uint8_t *image)
{
    enum { merge_branch_count = 2, slot_size = 32 };
    const IMAGE_NT_HEADERS64 *headers = module_headers(image);
    if (headers == NULL) {
        return -1;
    }
    const GameBuild *build = NULL;
    for (size_t index = 0; index < sizeof(game_builds) / sizeof(game_builds[0]); ++index) {
        const GameBuild *candidate = &game_builds[index];
        if (candidate->timestamp == headers->FileHeader.TimeDateStamp &&
            candidate->image_size == headers->OptionalHeader.SizeOfImage) {
            build = candidate;
            break;
        }
    }
    if (build == NULL) {
        return -1;
    }
    const Branch *branches = build->branches;
    const size_t branch_count = slot_capacity_enabled() ? build->branch_count : merge_branch_count;
    for (size_t index = 0; index < branch_count; ++index) {
        const Branch *branch = &branches[index];
        if (memcmp(image + branch->rva, branch->expected, branch->length) != 0) {
            return -2;
        }
    }

    uint8_t *table = allocate_branch_table(image, build->image_size);
    if (table == NULL) {
        return -3;
    }
    for (size_t index = 0; index < branch_count; ++index) {
        write_indirect_jump(table + index * slot_size, branches[index].target);
    }
    uint8_t *full_trampoline = table + branch_count * slot_size;
    uint8_t *space_trampoline = full_trampoline + slot_size;
    if (slot_capacity_enabled()) {
        memcpy(full_trampoline, branches[2].expected, 5);
        write_indirect_jump(full_trampoline + 5, image + branches[2].rva + 5);
        memcpy(space_trampoline, branches[3].expected, 5);
        write_indirect_jump(space_trampoline + 5, image + branches[3].rva + 5);
    }
    DWORD previous;
    const size_t table_bytes = (branch_count + (slot_capacity_enabled() ? 2 : 0)) * slot_size;
    if (!VirtualProtect(table, table_bytes, PAGE_EXECUTE_READ, &previous)) {
        VirtualFree(table, 0, MEM_RELEASE);
        return -3;
    }
    FlushInstructionCache(GetCurrentProcess(), table, table_bytes);

    DWORD protections[branch_count];
    size_t prepared = 0;
    for (; prepared < branch_count; ++prepared) {
        const Branch *branch = &branches[prepared];
        if (!VirtualProtect(image + branch->rva, branch->length, PAGE_EXECUTE_READWRITE, &protections[prepared])) {
            break;
        }
    }
    HMODULE pinned;
    if (prepared != branch_count ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            (LPCWSTR)(const void *)install_branches, &pinned)) {
        while (prepared > 0) {
            --prepared;
            const Branch *branch = &branches[prepared];
            VirtualProtect(image + branch->rva, branch->length, protections[prepared], &previous);
        }
        VirtualFree(table, 0, MEM_RELEASE);
        return -3;
    }

    find_storage = (FindStorage)(image + build->find_storage);
    get_world = (ResolveObject)(image + build->get_world);
    get_subsystem = (ResolveObject)(image + build->get_subsystem);
    vanilla_inventory_full = (InventoryFull)full_trampoline;
    vanilla_has_space = (ComponentSpace)space_trampoline;
    vanilla_component_full = (ComponentFull)(image + build->vanilla_component_full);
    vanilla_component_count = (ComponentCount)(image + build->vanilla_component_count);
    vanilla_view_items = (GetItems)(image + build->vanilla_view_items);
    grow_array = (GrowArray)(image + build->grow_array);
    copy_entry = (CopyEntry)(image + build->copy_entry);
    vanilla_view_add = (ViewItemChanged)(image + build->vanilla_view_add);
    vanilla_view_remove = (ViewItemChanged)(image + build->vanilla_view_remove);
    clear_item_busy = (ClearItemBusy)(image + build->clear_item_busy);
    lkq_make_guid = image + build->lkq_make_guid;
    lkq_new_entry = image + build->lkq_new_entry;
    lkq_increment_entry = image + build->lkq_increment_entry;

    for (size_t index = 0; index < branch_count; ++index) {
        const Branch *branch = &branches[index];
        uint8_t *address = image + branch->rva;
        int32_t displacement = (int32_t)((intptr_t)(table + index * slot_size) - (intptr_t)(address + 5));
        address[0] = branch->instruction;
        memcpy(address + 1, &displacement, sizeof(displacement));
        memset(address + 5, 0x90, branch->length - 5);
        FlushInstructionCache(GetCurrentProcess(), address, branch->length);
    }
    while (prepared > 0) {
        --prepared;
        const Branch *branch = &branches[prepared];
        VirtualProtect(image + branch->rva, branch->length, protections[prepared], &previous);
    }
    return 1;
}

/* The pinned UE4SS build exports these methods over a wrapper whose first member is lua_State*. */
typedef struct { void *state; } LuaStack;
typedef int (*LuaSize)(const LuaStack *);
typedef int64_t (*LuaInteger)(const LuaStack *, int);
typedef void (*LuaPush)(const LuaStack *, int64_t);

static LuaSize lua_size;
static LuaInteger lua_integer;
static LuaPush lua_push;

static bool resolve_lua(void)
{
    HMODULE ue4ss = GetModuleHandleW(L"UE4SS.dll");
    const IMAGE_NT_HEADERS64 *headers = module_headers((const uint8_t *)ue4ss);
    if (headers == NULL || headers->FileHeader.TimeDateStamp != ue4ss_timestamp) {
        return false;
    }
    lua_size = (LuaSize)GetProcAddress(ue4ss, "?get_stack_size@Lua@LuaMadeSimple@RC@@QEBAHXZ");
    lua_integer = (LuaInteger)GetProcAddress(ue4ss, "?get_integer@Lua@LuaMadeSimple@RC@@QEBA_JH@Z");
    lua_push = (LuaPush)GetProcAddress(ue4ss, "?set_integer@Lua@LuaMadeSimple@RC@@QEBAX_J@Z");
    class_child_of = (ClassChildOf)GetProcAddress(ue4ss, "?IsChildOf@UStruct@Unreal@RC@@QEBA_NPEBV123@@Z");
    return lua_size != NULL && lua_integer != NULL && lua_push != NULL && class_child_of != NULL;
}

__declspec(dllexport) int lkq_configure(void *state)
{
    if (!resolve_lua()) {
        return 0;
    }
    LuaStack lua = {state};
    if (lua_size(&lua) != 7) {
        lua_push(&lua, -4);
        return 1;
    }
    int64_t limit = lua_integer(&lua, 1);
    const void *player = (const void *)(uintptr_t)lua_integer(&lua, 1);
    const void *locker = (const void *)(uintptr_t)lua_integer(&lua, 1);
    const void *floating = (const void *)(uintptr_t)lua_integer(&lua, 1);
    const int64_t lockers = lua_integer(&lua, 1);
    const int64_t backpack = lua_integer(&lua, 1);
    const int64_t inventory_usables = lua_integer(&lua, 1);
    if (limit < 1 || limit > INT_MAX || player == NULL || locker == NULL ||
        (lockers != 0 && lockers != 1) || (backpack != 0 && backpack != 1) ||
        (inventory_usables != 0 && inventory_usables != 1)) {
        lua_push(&lua, -4);
        return 1;
    }

    default_limit = (uint32_t)limit;
    player_class = player;
    locker_class = locker;
    floating_class = floating;
    locker_stack_slots = lockers != 0;
    backpack_stack_slots = backpack != 0;
    stack_inventory_usables = inventory_usables != 0;
    int status = installed ? 1 : install_branches((uint8_t *)GetModuleHandleW(NULL));
    installed = status == 1;
    lua_push(&lua, status);
    return 1;
}

__declspec(dllexport) int lkq_occupied_stack_slots(void *state)
{
    if (!installed || !slot_capacity_enabled()) {
        return 0;
    }
    LuaStack lua = {state};
    if (lua_size(&lua) != 1) {
        return 0;
    }
    const void *component = (const void *)(uintptr_t)lua_integer(&lua, 1);
    int32_t id;
    InventorySlots slots;
    if (component == NULL || !component_slots(component, &slots, &id)) {
        return 0;
    }
    lua_push(&lua, inventory_stack_room(&slots, id, NULL, 0).occupied_slots);
    return 1;
}

__declspec(dllexport) int lkq_set_item_limit(void *state)
{
    if (!installed) {
        return 0;
    }
    LuaStack lua = {state};
    if (lua_size(&lua) != 2) {
        return 0;
    }
    const void *type = (const void *)(uintptr_t)lua_integer(&lua, 1);
    int64_t limit = lua_integer(&lua, 1);
    if (type == NULL || limit < 1 || limit > INT_MAX) {
        return 0;
    }
    for (size_t index = 0; index < item_limit_count; ++index) {
        if (item_limits[index].type == type) {
            item_limits[index] = (ItemLimit){type, type_name(type), (uint32_t)limit};
            lua_push(&lua, 1);
            return 1;
        }
    }

    HANDLE heap = GetProcessHeap();
    size_t bytes = (item_limit_count + 1) * sizeof(*item_limits);
    ItemLimit *rules = item_limits == NULL ? HeapAlloc(heap, 0, bytes) : HeapReAlloc(heap, 0, item_limits, bytes);
    if (rules == NULL) {
        return 0;
    }
    item_limits = rules;
    item_limits[item_limit_count++] = (ItemLimit){type, type_name(type), (uint32_t)limit};
    lua_push(&lua, 1);
    return 1;
}

__declspec(dllexport) int lkq_reset_item_limits(void *state)
{
    (void)state;
    if (item_limits != NULL) {
        HeapFree(GetProcessHeap(), 0, item_limits);
        item_limits = NULL;
    }
    item_limit_count = 0;
    return 0;
}
