#ifndef AEVUM_LUA_PLATFORM_H
#define AEVUM_LUA_PLATFORM_H

#include <stddef.h>

void lua_output64(const char *,size_t);
void lua_error_output64(const char *,const char *);
unsigned int lua_seed64(void);

#define lua_writestring(s,l) lua_output64((s),(l))
#define lua_writeline() lua_output64("\n",1)
#define lua_writestringerror(s,p) lua_error_output64((s),(p))
#define luai_makeseed() lua_seed64()

#endif
