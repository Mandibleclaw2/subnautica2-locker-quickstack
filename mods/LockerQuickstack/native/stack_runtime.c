#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <limits.h>
#include <string.h>

#include "stack_policy.h"

enum {
    game_timestamp = 0xf73574dc,
    game_image_size = 0x0d559000,
    ue4ss_timestamp = 0x6af51acf,
    type_pickup_destination = 0x128,
    type_unique = 0x12a,
    type_unique_per_category = 0x12b,
    type_captured_tag_count = 0x220,
    type_usable = 0x4d2,
    type_tool = 0x4d4,
    type_non_singleton = 0x4d7,
    object_name = 0x18
};

typedef struct {
    const void *type;
    uint64_t name;
    uint32_t limit;
} ItemLimit;

typedef bool (*ClassChildOf)(const void *, const void *);

static const void *player_class;
static const void *locker_class;
static const void *floating_class;
static ClassChildOf class_child_of;
static ItemLimit *item_limits;
static size_t item_limit_count;
static uint32_t default_limit;
static bool installed;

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
    if (type == NULL || byte_at(type, type_pickup_destination) != 0 ||
        byte_at(type, type_unique) || byte_at(type, type_unique_per_category) ||
        byte_at(type, type_usable) || byte_at(type, type_tool) ||
        integer_at(type, type_captured_tag_count) != 0) {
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

extern void lkq_merge_begin(void);
extern void lkq_merge_select(void);
typedef struct {
    size_t rva;
    uint8_t instruction;
    const uint8_t *expected;
    size_t length;
    const void *target;
} Branch;

#define BRANCH(rva, instruction, expected, target) {rva, instruction, (const uint8_t *)expected, sizeof(expected) - 1, (const void *)target}
#define JUMP(rva, expected, target) BRANCH(rva, 0xe9, expected, target)
static const Branch branches[] = {
    JUMP(0x05ac46bf, "\x48\x85\xc0\x0f\x84\xcb\x00\x00\x00\x44\x38\xb8\xd7\x04\x00\x00\x0f\x84\xbe\x00\x00\x00", lkq_merge_begin),
    JUMP(0x05ac4760, "\x8b\x95\x18\x04\x00\x00\x41\x8b\xcf\x85\xd2\x7e\x26\x4c\x8b\x46\x20\x48\x8b\xbd\x10\x04\x00\x00\x4c\x39\x47\x20\x75\x0b\x8b\x03\x39\x47\x0c\x0f\x84\x96\x00\x00\x00\xff\xc1\x48\x83\xc7\x40\x3b\xca\x7c\xe5", lkq_merge_select),
};

#undef JUMP
#undef BRANCH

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

static uint8_t *allocate_branch_table(uint8_t *image)
{
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    for (size_t offset = game_image_size; offset < 0x70000000; offset += info.dwAllocationGranularity) {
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
    enum { branch_count = sizeof(branches) / sizeof(branches[0]), slot_size = 32 };
    const IMAGE_NT_HEADERS64 *headers = module_headers(image);
    if (headers == NULL || headers->FileHeader.TimeDateStamp != game_timestamp ||
        headers->OptionalHeader.SizeOfImage != game_image_size) {
        return -1;
    }
    for (size_t index = 0; index < branch_count; ++index) {
        const Branch *branch = &branches[index];
        if (memcmp(image + branch->rva, branch->expected, branch->length) != 0) {
            return -2;
        }
    }

    uint8_t *table = allocate_branch_table(image);
    if (table == NULL) {
        return -3;
    }
    for (size_t index = 0; index < branch_count; ++index) {
        write_indirect_jump(table + index * slot_size, branches[index].target);
    }
    DWORD previous;
    const size_t table_bytes = branch_count * slot_size;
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

    lkq_make_guid = image + 0x05ac46d5;
    lkq_new_entry = image + 0x05ac4793;
    lkq_increment_entry = image + 0x05ac481f;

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
    if (lua_size(&lua) != 4) {
        lua_push(&lua, -4);
        return 1;
    }
    int64_t limit = lua_integer(&lua, 1);
    const void *player = (const void *)(uintptr_t)lua_integer(&lua, 1);
    const void *locker = (const void *)(uintptr_t)lua_integer(&lua, 1);
    const void *floating = (const void *)(uintptr_t)lua_integer(&lua, 1);
    if (limit < 1 || limit > INT_MAX || player == NULL || locker == NULL) {
        lua_push(&lua, -4);
        return 1;
    }

    default_limit = (uint32_t)limit;
    player_class = player;
    locker_class = locker;
    floating_class = floating;
    int status = installed ? 1 : install_branches((uint8_t *)GetModuleHandleW(NULL));
    installed = status == 1;
    lua_push(&lua, status);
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
