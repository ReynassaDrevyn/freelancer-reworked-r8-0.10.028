// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

/*
** luaprofile: retail FUN_06803340 alloc 0x7C, FUN_06802830 stack 0x800.
** TObject 16 × STACK_UNIT 128 = 0x800; last = base+0x7f0.
** Not PUC-Rio — layout checks only.
*/

#include "lobject.h"
#include "lstate.h"

#if defined(_M_IX86)
typedef char LuaStateSizeCheck[(sizeof(struct lua_State) == 0x7C) ? 1 : -1];


#endif // retail Lua state allocation; tracked in M25
// The value stride also holds on x64 and remains an unconditional data contract.
typedef char LuaTObjectSizeCheck[(sizeof(TObject) == 16) ? 1 : -1];
