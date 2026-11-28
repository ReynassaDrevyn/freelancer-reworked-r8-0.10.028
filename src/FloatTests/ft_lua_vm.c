/* Freelancer Reworked: float-switch checks -- Thorn's Lua 3.2 copy.
** The math library is called through the C API. Thorn has no parser, so the subtraction and
** division opcodes run from a small binary chunk that is assembled here. */

#include <string.h>

#include "lua.h"
#include "lualib.h"
#include "lobject.h"
#include "lopcodes.h"
#include "lundump.h"

#include "ft_emit.h"

static unsigned char G_Chunk[256];
static int G_ChunkSize;

static void PutByte (int Value) { G_Chunk[G_ChunkSize++] = (unsigned char)Value; }

static void PutLong (unsigned long Value) {
  PutByte((int)(Value >> 24) & 0xff);
  PutByte((int)(Value >> 16) & 0xff);
  PutByte((int)(Value >> 8) & 0xff);
  PutByte((int)Value & 0xff);
}

static void PutString (const char *Text) {
  size_t Size = strlen(Text) + 1;
  PutLong((unsigned long)Size);
  memcpy(G_Chunk + G_ChunkSize, Text, Size);
  G_ChunkSize += (int)Size;
}

/* r = a - b; q = a / b */
static void BuildChunk (void) {
  static const char *Names[4] = {"a", "b", "r", "q"};
  static const unsigned char Code[] = {
    4, 0,                     /* stack size, parameter count */
    GETGLOBAL, 0, GETGLOBAL, 1, SUBOP, SETGLOBAL, 2,
    GETGLOBAL, 0, GETGLOBAL, 1, DIVOP, SETGLOBAL, 3,
    ENDCODE
  };
  const real Test = TEST_NUMBER;
  const char *Signature = SIGNATURE;
  int Index;
  G_ChunkSize = 0;
  PutByte(ID_CHUNK);
  while (*Signature) PutByte(*Signature++);
  PutByte(VERSION);
  PutByte((int)sizeof(real));
  memcpy(G_Chunk + G_ChunkSize, &Test, sizeof(Test));
  G_ChunkSize += (int)sizeof(Test);
  PutLong(0);                 /* lineDefined */
  PutString("=float_tests");  /* source */
  PutLong(sizeof(Code));
  memcpy(G_Chunk + G_ChunkSize, Code, sizeof(Code));
  G_ChunkSize += (int)sizeof(Code);
  PutLong(0);                 /* locals */
  PutLong(4);                 /* constants */
  for (Index = 0; Index < 4; Index++) {
    PutByte(-LUA_T_STRING);
    PutString(Names[Index]);
  }
}

static double Call1 (char *Name, double X) {
  double Result;
  lua_beginblock();
  lua_pushnumber(X);
  lua_callfunction(lua_getglobal(Name));
  Result = lua_getnumber(lua_getresult(1));
  lua_endblock();
  return Result;
}

static double Call2 (char *Name, double X, double Y) {
  double Result;
  lua_beginblock();
  lua_pushnumber(X);
  lua_pushnumber(Y);
  lua_callfunction(lua_getglobal(Name));
  Result = lua_getnumber(lua_getresult(1));
  lua_endblock();
  return Result;
}

void FtRunLuaVm (void) {
  int Index;
  lua_open();
  lua_mathlibopen();

  FtGroup("thorn_lua.mathlib");   /* the library works in degrees */
  for (Index = 0; Index < 1200; Index++) {
    const double Degrees = FtDyadic(1 << 20, 8);          /* [-4096, 4096] */
    const double Unit = FtUnit();
    const double Positive = (double)((int)(FtNext() % 16777215u) + 1) / 4096.0;
    FtD(Call1("sin", Degrees));
    FtD(Call1("cos", Degrees));
    FtD(Call1("tan", (double)FtDyadic(80 * 256, 8)));     /* [-80, 80] degrees */
    FtD(Call1("asin", Unit));
    FtD(Call1("acos", Unit));
    FtD(Call1("atan", (double)FtDyadic(1 << 20, 10)));
    FtD(Call2("atan2", (double)FtDyadic(1 << 20, 10), (double)FtDyadic(1 << 20, 10)));
    FtD(Call1("sqrt", Positive));
    FtD(Call1("log", Positive));
    FtD(Call1("log10", Positive));
    FtD(Call1("exp", (double)FtDyadic(20 * 256, 8)));     /* [-20, 20] */
    FtD(Call1("abs", Degrees));
    FtD(Call1("floor", Degrees));
    FtD(Call1("ceil", Degrees));
    FtD(Call2("mod", Degrees, Positive));
    FtD(Call1("deg", Unit));
    FtD(Call1("rad", Degrees));
  }

  FtGroup("thorn_lua.vm_arithmetic");
  BuildChunk();
  for (Index = 0; Index < 1500; Index++) {
    const double A = FtDyadic(1 << 22, 10);
    double B = FtDyadic(1 << 22, 10);
    if (B == 0) B = 0.5;
    lua_beginblock();
    lua_pushnumber(A);
    lua_setglobal("a");
    lua_pushnumber(B);
    lua_setglobal("b");
    FtI(lua_dobuffer((char *)G_Chunk, G_ChunkSize, "float_tests"));
    FtD(lua_getnumber(lua_getglobal("r")));
    FtD(lua_getnumber(lua_getglobal("q")));
    lua_endblock();
  }
}
