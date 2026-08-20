#include <stdio.h>
#include <string.h>

#include "../astra_lua.h"

static char output[1024];
static unsigned int output_size;

static void capture(const char *text, unsigned int length)
{
    for (unsigned int index = 0; index < length && output_size + 1u < sizeof(output); index++)
        output[output_size++] = text[index];
    output[output_size] = '\0';
}

int main(void)
{
    static const char syntax_error[] = "local = broken\n";
    static const char runtime_error[] = "local value = nil\nreturn value + 1\n";
    static const char program[] =
        "print('Hello from Lua inside Astra!')\n"
        "local value = 10 + 20\n"
        "print(value)\n"
        "for i = 1, 3 do print('Lua loop', i) end\n"
        "local function triangular(n)\n"
        "  if n == 0 then return 0 end\n"
        "  return n + triangular(n - 1)\n"
        "end\n"
        "local values = {2, 4, 8}\n"
        "print(triangular(10), values[3])\n";
    static const char expected[] =
        "Hello from Lua inside Astra!\n"
        "30\n"
        "Lua loop\t1\n"
        "Lua loop\t2\n"
        "Lua loop\t3\n"
        "55\t8\n";
    int result;

    astra_lua_set_writer(capture);

    result = astra_lua_run(syntax_error, (unsigned int)(sizeof(syntax_error) - 1u));
    if (result == 0 || strstr(output, "lua: syntax error:") == NULL) {
        fprintf(stderr, "Lua syntax-error test failed (status %d):\n%s", result, output);
        return 1;
    }

    output_size = 0u;
    output[0] = '\0';
    result = astra_lua_run(runtime_error, (unsigned int)(sizeof(runtime_error) - 1u));
    if (result == 0 || strstr(output, "lua: runtime error:") == NULL) {
        fprintf(stderr, "Lua runtime-error test failed (status %d):\n%s", result, output);
        return 1;
    }

    output_size = 0u;
    output[0] = '\0';
    result = astra_lua_run(program, (unsigned int)(sizeof(program) - 1u));
    if (result != 0 || strcmp(output, expected) != 0) {
        fprintf(stderr, "Lua host test failed (status %d):\n%s", result, output);
        return 1;
    }

    fputs(output, stdout);
    return 0;
}
