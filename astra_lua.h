#ifndef ASTRA_LUA_H
#define ASTRA_LUA_H

#define ASTRA_LUA_VERSION "Lua 5.5.0"
#define ASTRA_LUA_HEAP_SIZE (1024u * 1024u)

typedef void (*astra_lua_writer_t)(const char *text, unsigned int length);

void astra_lua_set_writer(astra_lua_writer_t writer);
int astra_lua_run(const char *source, unsigned int length);
unsigned int astra_lua_heap_capacity(void);

#endif
