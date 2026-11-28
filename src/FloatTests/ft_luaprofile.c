/* Freelancer Reworked: float-switch checks -- the luaprofile Lua 3.2 copy (it has the parser).
** Scripts are compiled and run; the number constants take every encoding path of the parser
** (small integer, negative small integer, word operand, constant table, shared constants). */

#include <float.h>
#include <stdio.h>
#include <string.h>

#include "lua.h"

static FILE *G_Out;

static void EmitGlobal (char *Name) {
  double Value;
  unsigned __int64 Bits;
  lua_beginblock();
  Value = lua_getnumber(lua_getglobal(Name));
  lua_endblock();
  memcpy(&Bits, &Value, sizeof(Bits));
  fprintf(G_Out, "d %016I64x\n", Bits);
}

static const char *G_Scripts[] = {
  "a1 = 0  a2 = 1  a3 = 255  a4 = 256  a5 = 65535  a6 = 65536  a7 = 1000000",
  "a1 = -1  a2 = -255  a3 = -256  a4 = -65535  a5 = -65536  a6 = -0  a7 = -1000000",
  "a1 = 0.5  a2 = -0.5  a3 = 3.25  a4 = 255.5  a5 = 1e10  a6 = 1e-10  a7 = 123456.789",
  "a1 = 7 - 2.5  a2 = 7 / 2  a3 = 7 * 2.5  a4 = 7 + 2.5  a5 = -(7 / 3)  a6 = 1 / 3  a7 = 2 / 3 - 1",
  "a1 = 0.1  a2 = 0.1  a3 = 0.1 + 0.2  a4 = 0.2  a5 = 3.75  a6 = 3.75  a7 = 3.75 * 0.1",
  "local t = {10, 20.5, -30, 40000, 65535.5}  a1 = t[1]  a2 = t[2]  a3 = t[3]  a4 = t[4]  a5 = t[5]"
  "  a6 = t[1] + t[2] * t[3]  a7 = t[4] / t[5]",
  "local s = 0  local i = 1  while i <= 100 do s = s + i / 7  i = i + 1 end  a1 = s  a2 = i"
  "  a3 = s - i  a4 = s / i  a5 = 99999  a6 = 100000 - 1  a7 = 70000 * 3"
};

int main (int argc, char **argv) {
  static char *Names[] = {"a1", "a2", "a3", "a4", "a5", "a6", "a7"};
  int Script, Name;
  char Buffer[1024];
  if (argc < 2) return 2;
  G_Out = fopen(argv[1], "w");
  if (G_Out == NULL) return 2;
#if defined(_M_IX86)
  if (argc > 2 && strcmp(argv[2], "--pc24") == 0)
    _controlfp(_PC_24, _MCW_PC);
#endif
  lua_open();
  for (Script = 0; Script < (int)(sizeof(G_Scripts) / sizeof(G_Scripts[0])); Script++) {
    fprintf(G_Out, "G luaprofile.script%d\n", Script);
    strcpy(Buffer, G_Scripts[Script]);
    fprintf(G_Out, "i %d\n", lua_dostring(Buffer));
    for (Name = 0; Name < 7; Name++)
      EmitGlobal(Names[Name]);
  }
  fprintf(G_Out, "G end\ni 1\n");
  fclose(G_Out);
  return 0;
}
