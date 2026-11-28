// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

// rpc_packet.h -- the RPC packet base and the packet-type registry, shared by
// rpclocal.dll (src/rpclocal/) and remoteserver.dll (src/RemoteServer/).
//
// Retail compiles this code into both DLLs: remoteserver's IServerImpl::FireWeapon
// (.text:06bd8140) allocates through its own serializer at IServerImpl+0x08
// (`MOV ECX,[EBP+0x8]` / CALL FUN_06be1750), whose body is the same as rpclocal's
// FUN_06d96300 (null out -> 4, (Channel << 16 | Opcode) map lookup, miss -> 0x19,
// else the factory's answer). Member bodies for rpclocal are in
// src/rpclocal/rpc_transport.cpp; nothing here is exported -- each module links its
// own definitions.
//
// Ground truth: docs/re/rpclocal.md, EXE/Disasm/rpclocal.dll.txt.
#include "retail_layout.h"

#pragma once

#include <iosfwd>
#include <cstdint>
using FRpcArg = std::uintptr_t; // native local argument slots, never serialized
#include <map>
#include <string>

class CDAPacket;

// ===========================================================================
// FRpcRefObject -- the refcounted root every packet (and the serializer) derives from.
//
// Vtable .rdata:06db3c54 has ONE slot, the scalar deleting dtor LAB_06d8f4d0, whose dtor
// FUN_06d8f4c0 only stores that vptr back. The use count sits at +0x04; every retail
// constructor that reaches this base writes 1 there (e.g. 06d9afb3 in FLPACKET_COMMON_
// FIREWEAPON's, 06d95e92 in the serializer's).
// ===========================================================================
class FRpcRefObject {
public:
    FRpcRefObject() : UsageCount(1) {}
    virtual ~FRpcRefObject();                   // FUN_06d8f4c0 / scalar LAB_06d8f4d0

    // FUN_06d8f4a0, every instruction:
    //   06d8f4a0 MOV EAX,[ECX+4] / TEST / JBE -> 06d8f4b8 MOV EAX,[ECX+4] / RET
    //   06d8f4a7 DEC / MOV [ECX+4],EAX / 06d8f4ad JNZ -> 06d8f4b8 (re-reads the count)
    //   06d8f4af MOV EAX,[ECX] / PUSH 1 / CALL [EAX] -- scalar deleting dtor, delete flag
    //   06d8f4b5 XOR EAX,EAX / RET
    unsigned int Release();

    unsigned int UsageCount;                    // +0x04
};

// Shared local packet object. Wire transport was retired in Phase A/M22a.
class CDAPacket : public FRpcRefObject {
public:
    explicit CDAPacket(unsigned int InPacketId);
    ~CDAPacket() override;
    // Keep the two original virtual slots; local delivery never serializes packets.
    virtual unsigned int Encode(unsigned char**, unsigned int, unsigned int* OutLength);
    virtual unsigned int Decode(const unsigned char*, unsigned int, unsigned int* OutLength);
    virtual void Dump(std::ostream& Out) const;
    unsigned int GetChannel() const { return PacketId >> 16; }
    unsigned int GetOpcode() const { return PacketId & 0xfff; }
    // Every nonempty concrete packet returns the address of its own typed member.
    virtual unsigned char* Payload() { return nullptr; }
    virtual const unsigned char* Payload() const { return nullptr; }
    unsigned int* PayloadDwords() { return reinterpret_cast<unsigned int*>(Payload()); }
    const unsigned int* PayloadDwords() const { return reinterpret_cast<const unsigned int*>(Payload()); }
    void AddRef();
    CDAPacket* AsRaw() { return this; }
    CDAPacket* Field_0x08; // retained unused queue link; queues own their nodes
    unsigned int PacketId;
};
using FPacketBase = CDAPacket;

// ===========================================================================
// The retail packet factory -- one per registered class.
//
// FLPACKET_COMMON_FIREWEAPON's, FUN_06d9af70, is the model for all 162:
//     06d9af71  MOV  ESI,dword ptr [ESP + 0x4]   ; the single argument, CDAPacket**
//     06d9af75  PUSH 0x40                        ; THE SIZE LIVES HERE, not in the registry
//     06d9af77  MOV  dword ptr [ESI],0x0         ; *out = 0 before anything else
//     06d9af7d  CALL MSVCRT.DLL::operator_new
//     06d9af87  JZ   LAB_06d9af9a                ; -> MOV EAX,0x5 / RET
//     06d9af8b  CALL FUN_06d9afb0                ; the class ctor, __thiscall, returns this
//     06d9af94  MOV  dword ptr [ESI],EAX         ; *out = packet
//     06d9af96  XOR  EAX,EAX / 06d9af99 RET      ; 0 = success
// Every one of the 162 ends in a BARE `RET`: __cdecl with one stack argument, which is
// what the caller does at 06d96366 `PUSH EBX` / 06d96367 `CALL dword ptr [EAX]` /
// 06d96369 `ADD ESP,0x4`. The generated body is RpcPacketFactory<T> in
// src/rpclocal/rpc_packet_registry.cpp.
typedef int (*FPacketFactoryFn)(FPacketBase** OutPacket);

// Retail's two return codes, read off 06d9af9a and 06d9af96.
const int kPacketFactoryOk = 0;
const int kPacketFactoryNoMemory = 5;
// FUN_06d960a0's duplicate-id answer, 06d960e4 `MOV EAX,0x42`.
const int kPacketRegisterDuplicate = 0x42;
// FUN_06d96300's two failures: 06d9630d `MOV EAX,0x4` for a null out pointer and
// 06d96372 `MOV EAX,0x19` when the id is not in the map.
const int kPacketAllocateNullOut = 4;
const int kPacketAllocateUnknownType = 0x19;

// ===========================================================================
// FPacketTypeInfo / FPacketSerializer -- the retail packet-type registry.
//
// Retail: FUN_06d960a0(Serializer, Channel << 16 | Opcode, "FLPACKET_...", Factory),
// 162 registrations spread over three registrators (FUN_06d9ace0 channel 1,
// FUN_06d9bc80 channel 2, FUN_06d9f100 channel 3). The serializer object itself lives
// at IServerImpl+0x08 (built by FUN_06d95e50) and at IClient+0x08.
//
// The table is a std::map keyed on the packet id, at serializer+0x08 (06d960a7
// `LEA ESI,[EDI+0x8]` / 06d960b5 CALL FUN_06d96e60, its lower_bound; the head node is
// [serializer+0xc], 06d960de). The mapped value is a POINTER to a 0x14-byte record
// (06d960f0 `PUSH 0x14` / operator_new) that holds the factory at +0x00 (06d9612b) and
// a MSVCP60 std::string with the name at +0x04 (06d96140 assign). There is no size and
// no counter in it: the counters live in GRpcPacketStats (src/rpclocal/rpc_transport.h).
// ===========================================================================
struct FPacketTypeInfo {
    FPacketFactoryFn Factory;    // +0x00
    std::string Name;            // +0x04
};

// The object itself is an FRpcRefObject: FUN_06d95e50 allocates 0x1c bytes (06d95e79),
// stores the use count 1 at +0x04 (06d95e92) and the root vptr 06db3c54 (06d95e99), builds
// the map at +0x08 and finally installs its own vptr 06db3e18 (06d95f01), whose one slot
// is the scalar deleting destructor FUN_06d964c0 (CALL FUN_06d95f30 / TEST flag,1 /
// operator delete / RET 4). The only way that slot is reached is FRpcRefObject::Release
// (06d8f4b1 PUSH 1 / CALL [EAX]) from IServerImpl::Shutdown (06d8f360).
class FPacketSerializer : public FRpcRefObject {
public:
    FPacketSerializer();
    ~FPacketSerializer() override;                  // FUN_06d95f30 / scalar FUN_06d964c0

    // Retail FUN_06d960a0, THREE stack arguments (both returns are `RET 0xc`, 06d960ed
    // and 06d961a2) and no size among them: 0x42 for an id already in the map (06d960e4),
    // otherwise a fresh record inserted and 0 (06d9619c).
    int RegisterType(unsigned int PacketId, const char* Name, FPacketFactoryFn Factory);

    // Retail FUN_06d96300(Serializer, Channel, Opcode, &OutPacket): 4 for a null out
    // pointer, 0x19 for an id not in the map, otherwise whatever the factory returns.
    int Allocate(unsigned int Channel, unsigned int Opcode, FPacketBase** OutPacket);

    // Retail FUN_06d961b0, reached from IServerImpl::DumpPacketStats and IClient slot 125.
    void DumpStats(const char* Name) const;

private:
    std::map<unsigned int, FPacketTypeInfo*> Types;   // serializer+0x08
};

// Compiled into each Remote DLL: raw lazy cache, no registration or AddRef.
FPacketSerializer* RpcGetRemotePacketSerializer();
