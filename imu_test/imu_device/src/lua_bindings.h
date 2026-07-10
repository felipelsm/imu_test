#ifndef LUA_BINDINGS_H
#define LUA_BINDINGS_H

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

/* Forward declarations for Lua registration/init */
void lua_register_functions(lua_State *L);
int lua_init(void);

#endif // LUA_BINDINGS_H
