# Lua in Astra

This directory vendors the unmodified `src/` directory from the official
Lua 5.5.1 release archive. `UPSTREAM_README` is the release's original
README and `lua.h` contains Lua's license.

- Source: `https://www.lua.org/ftp/lua-5.5.1.tar.gz`
- SHA-256: `1c4b4068d67061f2a2231ad2b5422e77acea1487ea9890f6320af614f4373dce`

Astra compiles only the upstream core/VM sources listed in the root
`Makefile`. It deliberately does not compile the desktop interpreter
(`lua.c`), bytecode compiler (`luac.c`), or host-OS libraries. Platform
integration is provided by `astra_lua.c`, `astra_lua_platform.c`, and the
headers under `lua_compat/include/`.

The kernel build defines `LUA_32BITS`, selecting Lua's supported 32-bit
integer and floating-point configuration for Astra's i386 kernel. This
changes the numeric range, not Lua syntax.
