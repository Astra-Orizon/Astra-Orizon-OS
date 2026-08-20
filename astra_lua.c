#include "astra_lua.h"

#include "upstream/lua/lua.h"

#define LUA_BLOCK_FREE 0x46524545u
#define LUA_BLOCK_USED 0x55534544u
#define LUA_MIN_SPLIT  16u

typedef struct LuaBlock {
    unsigned int size;
    unsigned int state;
    struct LuaBlock *previous;
    struct LuaBlock *next;
} LuaBlock;

typedef union {
    unsigned long long alignment;
    unsigned char bytes[ASTRA_LUA_HEAP_SIZE];
} LuaArena;

static LuaArena lua_arena;
static LuaBlock *lua_first_block;
static astra_lua_writer_t lua_writer;

static unsigned int align_size(unsigned int size)
{
    return (size + 15u) & ~15u;
}

static void bytes_copy(void *destination, const void *source, unsigned int size)
{
    unsigned char *out = (unsigned char *)destination;
    const unsigned char *in = (const unsigned char *)source;

    while (size-- != 0u)
        *out++ = *in++;
}

static void arena_reset(void)
{
    lua_first_block = (LuaBlock *)lua_arena.bytes;
    lua_first_block->size = ASTRA_LUA_HEAP_SIZE - (unsigned int)sizeof(LuaBlock);
    lua_first_block->state = LUA_BLOCK_FREE;
    lua_first_block->previous = (LuaBlock *)0;
    lua_first_block->next = (LuaBlock *)0;
}

static void split_block(LuaBlock *block, unsigned int wanted)
{
    unsigned int header_size = (unsigned int)sizeof(LuaBlock);
    LuaBlock *tail;

    if (block->size < wanted + header_size + LUA_MIN_SPLIT)
        return;

    tail = (LuaBlock *)((unsigned char *)(block + 1) + wanted);
    tail->size = block->size - wanted - header_size;
    tail->state = LUA_BLOCK_FREE;
    tail->previous = block;
    tail->next = block->next;
    if (tail->next != (LuaBlock *)0)
        tail->next->previous = tail;
    block->next = tail;
    block->size = wanted;
}

static void merge_with_next(LuaBlock *block)
{
    LuaBlock *next = block->next;

    if (next == (LuaBlock *)0 || next->state != LUA_BLOCK_FREE)
        return;

    block->size += (unsigned int)sizeof(LuaBlock) + next->size;
    block->next = next->next;
    if (block->next != (LuaBlock *)0)
        block->next->previous = block;
}

static void *arena_allocate(unsigned int size)
{
    LuaBlock *block;

    if (size == 0u)
        return (void *)0;
    size = align_size(size);

    for (block = lua_first_block; block != (LuaBlock *)0; block = block->next) {
        if (block->state == LUA_BLOCK_FREE && block->size >= size) {
            split_block(block, size);
            block->state = LUA_BLOCK_USED;
            return (void *)(block + 1);
        }
    }
    return (void *)0;
}

static void arena_free(void *pointer)
{
    LuaBlock *block;

    if (pointer == (void *)0)
        return;

    block = ((LuaBlock *)pointer) - 1;
    if (block->state != LUA_BLOCK_USED)
        return;

    block->state = LUA_BLOCK_FREE;
    merge_with_next(block);
    if (block->previous != (LuaBlock *)0 &&
        block->previous->state == LUA_BLOCK_FREE) {
        block = block->previous;
        merge_with_next(block);
    }
}

static void *lua_allocator(void *user_data, void *pointer,
                           size_t old_size, size_t new_size)
{
    LuaBlock *block;
    void *replacement;
    unsigned int wanted;
    unsigned int copy_size;

    (void)user_data;
    (void)old_size;

    if (new_size == 0u) {
        arena_free(pointer);
        return (void *)0;
    }

    if (new_size > ASTRA_LUA_HEAP_SIZE)
        return (void *)0;
    wanted = align_size((unsigned int)new_size);

    if (pointer == (void *)0)
        return arena_allocate(wanted);

    block = ((LuaBlock *)pointer) - 1;
    if (block->state != LUA_BLOCK_USED)
        return (void *)0;

    if (block->size >= wanted) {
        split_block(block, wanted);
        return pointer;
    }

    if (block->next != (LuaBlock *)0 &&
        block->next->state == LUA_BLOCK_FREE &&
        block->size + (unsigned int)sizeof(LuaBlock) + block->next->size >= wanted) {
        merge_with_next(block);
        split_block(block, wanted);
        block->state = LUA_BLOCK_USED;
        return pointer;
    }

    replacement = arena_allocate(wanted);
    if (replacement == (void *)0)
        return (void *)0;
    copy_size = block->size < wanted ? block->size : wanted;
    bytes_copy(replacement, pointer, copy_size);
    arena_free(pointer);
    return replacement;
}

static void write_bytes(const char *text, unsigned int length)
{
    if (lua_writer != (astra_lua_writer_t)0 && text != (const char *)0 && length != 0u)
        lua_writer(text, length);
}

static void write_text(const char *text)
{
    unsigned int length = 0u;

    if (text == (const char *)0)
        return;
    while (text[length] != '\0')
        length++;
    write_bytes(text, length);
}

static void write_integer(lua_Integer value)
{
    char buffer[24];
    unsigned int position = sizeof(buffer);
    lua_Unsigned magnitude;

    if (value < 0)
        magnitude = (lua_Unsigned)(0u - (lua_Unsigned)value);
    else
        magnitude = (lua_Unsigned)value;

    do {
        buffer[--position] = (char)('0' + (magnitude % 10u));
        magnitude /= 10u;
    } while (magnitude != 0u);

    if (value < 0)
        buffer[--position] = '-';
    write_bytes(buffer + position, (unsigned int)sizeof(buffer) - position);
}

static int astra_print(lua_State *state)
{
    int count = lua_gettop(state);

    for (int index = 1; index <= count; index++) {
        int type;

        if (index != 1)
            write_text("\t");

        type = lua_type(state, index);
        if (type == LUA_TSTRING) {
            size_t length = 0u;
            const char *text = lua_tolstring(state, index, &length);
            write_bytes(text, (unsigned int)length);
        }
        else if (type == LUA_TNUMBER && lua_isinteger(state, index)) {
            write_integer(lua_tointeger(state, index));
        }
        else if (type == LUA_TNUMBER) {
            size_t length = 0u;
            const char *text = lua_tolstring(state, index, &length);
            write_bytes(text, (unsigned int)length);
        }
        else if (type == LUA_TBOOLEAN) {
            write_text(lua_toboolean(state, index) ? "true" : "false");
        }
        else if (type == LUA_TNIL) {
            write_text("nil");
        }
        else {
            write_text(lua_typename(state, type));
        }
    }

    write_text("\n");
    return 0;
}

typedef struct {
    const char *source;
    size_t length;
    int delivered;
} AstraLuaReader;

static const char *read_source(lua_State *state, void *data, size_t *size)
{
    AstraLuaReader *reader = (AstraLuaReader *)data;

    (void)state;
    if (reader->delivered) {
        *size = 0u;
        return (const char *)0;
    }
    reader->delivered = 1;
    *size = reader->length;
    return reader->source;
}

static void write_error(lua_State *state, const char *prefix)
{
    const char *message = lua_tostring(state, -1);

    write_text(prefix);
    if (message != (const char *)0)
        write_text(message);
    else
        write_text(lua_typename(state, lua_type(state, -1)));
    write_text("\n");
}

static void enable_fpu(void)
{
#if defined(__i386__)
    unsigned int control;

    __asm__ volatile("mov %%cr0, %0" : "=r"(control));
    control |= (1u << 1);
    control &= ~(1u << 2);
    control &= ~(1u << 3);
    __asm__ volatile("mov %0, %%cr0" : : "r"(control));
    __asm__ volatile("fninit");
#endif
}

void astra_lua_set_writer(astra_lua_writer_t writer)
{
    lua_writer = writer;
}

unsigned int astra_lua_heap_capacity(void)
{
    return ASTRA_LUA_HEAP_SIZE;
}

int astra_lua_run(const char *source, unsigned int length)
{
    lua_State *state;
    AstraLuaReader reader;
    int result;

    if (source == (const char *)0)
        return -1;

    enable_fpu();
    arena_reset();
    state = lua_newstate(lua_allocator, (void *)0, 0x41535452u);
    if (state == (lua_State *)0) {
        write_text("lua: unable to create interpreter state\n");
        return LUA_ERRMEM;
    }

    lua_pushcfunction(state, astra_print);
    lua_setglobal(state, "print");

    reader.source = source;
    reader.length = (size_t)length;
    reader.delivered = 0;
    result = lua_load(state, read_source, &reader, "@astra", "t");
    if (result != LUA_OK) {
        write_error(state, "lua: syntax error: ");
        lua_close(state);
        arena_reset();
        return result;
    }

    result = lua_pcall(state, 0, LUA_MULTRET, 0);
    if (result != LUA_OK)
        write_error(state, "lua: runtime error: ");

    lua_close(state);
    arena_reset();
    return result;
}
