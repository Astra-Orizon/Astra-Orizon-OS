#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

extern void lua_set_output64(void (*)(const char *));
extern void lua_flush64(void);

static lua_State *state;
static unsigned budget;

static void execution_limit(lua_State *L,lua_Debug *ar)
{
    (void)ar;

    if(budget==0 || --budget==0)
        luaL_error(L,"Execution limit reached");
}

static int initialize(lua_State *L)
{
    static const luaL_Reg libraries[]={
        {"_G",luaopen_base},
        {"math",luaopen_math},
        {"string",luaopen_string},
        {"table",luaopen_table},
        {"coroutine",luaopen_coroutine},
        {"utf8",luaopen_utf8},
        {0,0}
    };

    for(const luaL_Reg *lib=libraries;
        lib->func;lib++){

        luaL_requiref(L,lib->name,lib->func,1);
        lua_pop(L,1);
    }

    return 0;
}

void lua_terminal64(const char *source,
                    void (*print)(const char *))
{
    lua_set_output64(print);

    if(!state){
        state=luaL_newstate();

        if(!state){
            print("Lua: insufficient memory");
            return;
        }

        lua_pushcfunction(state,initialize);

        if(lua_pcall(state,0,0,0)!=LUA_OK){
            print("Lua initialization failed");
            lua_close(state);
            state=0;
            return;
        }

        print("Lua 5.5.1 - AevumOS native x86-64");
    }

    lua_settop(state,0);

    budget=1000;

    lua_sethook(state,execution_limit,
                LUA_MASKCOUNT,1000);

    int status=luaL_loadstring(state,source);

    if(status==LUA_OK)
        status=lua_pcall(state,0,0,0);

    lua_sethook(state,0,0,0);

    if(status!=LUA_OK){
        const char *message=lua_tostring(state,-1);
        print(message?message:"Lua execution error");
    }

    lua_settop(state,0);
    lua_flush64();
}

void lua_reset64(void)
{
    if(state){
        lua_close(state);
        state=0;
    }
}
