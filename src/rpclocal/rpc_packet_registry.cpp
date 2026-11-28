// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "credits.h"
// rpc_packet_registry.cpp -- the 162 retail packet classes and the three registrators.
//
// GENERATED from EXE/Disasm/rpclocal.dll.txt; every number below is an instruction
// operand, quoted with its address. Regenerate rather than hand-edit.
//
// THE HIERARCHY (measured 2026-09-24 on the listing and the .rdata vtables):
//   * the refcounted root, vtable 06db3c54 = { LAB_06d8f4d0 }       -> FRpcRefObject
//   * CDAPacket, vtable 06db4fbc = { 06d9c5d0, 06da13d0, 06da1470,
//     no-op dump }                                                  -> FPacketBase
//   * an abstract create-object class, vtable 06db3fb4, slot 0 the purecall stub
//     LAB_06db1dd0; its dtor part is inlined into CREATESHIP's and CREATESOLAR's
//                                                                   -> FRpcCreateObjectPacket
//   * an equipment-list class, vtable 06db5e54, dtor FUN_06da21d0, under the five
//     classes whose own dtor is `vptr store ; JMP FUN_06da21d0`     -> FRpcEquipListPacket
//   * the 162 concrete classes, one vtable each                     -> FPacket_<name>
//
// FACTORIES. All 162 have the same 19-instruction body, e.g. FUN_06d9af70:
//   06d9af77 MOV [ESI],0 ; 06d9af75 PUSH 0x40 ; CALL operator_new ; 06d9af87 JZ -> MOV EAX,5 ;
//   06d9af8b CALL ctor ; 06d9af94 MOV [ESI],EAX ; 06d9af96 XOR EAX,EAX ; RET
// -- __cdecl, one argument, no null test on it. RpcPacketFactory<T> below is that body.
//
// CONSTRUCTORS store exactly what the retail ctor stores and nothing else: retail's
// operator new does not zero, so neither does the port. The CDAPacket stores (+0x04 = 1,
// +0x08, +0x10, +0x1c = 0, +0x0c = id) are FRpcRefObject's and FPacketBase's; the rest
// is listed per class in the order the listing makes them. A byte the listing copies out
// of an uninitialised stack slot -- the empty allocator object of an MSVCP60 container,
// or the top byte of a pushed register -- is stored as 0; nothing ever reads it.
//
// DESTRUCTORS are the retail bodies, [ESI+n] for [ESI+n]; the implicit call to
// ~FPacketBase at the end is retail's closing `JMP FUN_06da1370`. A class without one
// shares retail's scalar dtor 06d9af50, whose dtor is the thunk 06da11e0 -> 06da1370.
//
// ENCODE / DECODE / DUMP are the class's own vtable slots, forwarding to the codec bodies
// in rpc_wire_*.cpp / rpc_containers.cpp / rpc_packet_dump.cpp. Five classes keep
// CDAPacket's own 06da13d0 / 06da1470, and 150 keep the no-op dump.

#include "retail_layout.h"

#include "rpc_transport.h"
#include "rpc_containers.h"
#include "rpc_payloads.h"
#include "common_misc.h"        // SUBOBJ_ID_NONE, the default of three word fields

#include <cstdlib>
#include <new>
#include <ostream>
#include <type_traits>
#include <cstring>
#include <cassert>

namespace {

// Initialize the recovered scalar bit pattern through a named member. A zero pointer
// store initializes the whole native pointer; scalar vector words remain 32-bit.
template<typename T> void RpcInitializeField(T& Field, unsigned int Bits) {
    if constexpr (std::is_pointer_v<T>) { assert(Bits == 0); Field = nullptr; }
    else if constexpr (std::is_floating_point_v<T>) { static_assert(sizeof(T) == sizeof(Bits)); std::memcpy(&Field, &Bits, sizeof(Field)); }
    else { Field = static_cast<T>(Bits); }
}
template<typename List> void RpcBuildListSentinel(List& Header) {
    using Node = std::remove_pointer_t<decltype(Header.Head)>;
    auto* Sentinel = static_cast<Node*>(::operator new(sizeof(Node)));
    Sentinel->Next = Sentinel; Sentinel->Prev = Sentinel;
    Header.Allocator = 0; Header.Size = 0; Header.Head = Sentinel;
}
template<typename List> void RpcDestroyEmbeddedList(List& Header) {
    auto* Sentinel = Header.Head;
    auto* Node = Sentinel->Next;
    while (Node != Sentinel) {
        auto* Erased = Node; Node = Node->Next;
        Erased->Prev->Next = Erased->Next; Erased->Next->Prev = Erased->Prev;
        ::operator delete(Erased); --Header.Size;
    }
    ::operator delete(Header.Head); Header.Head = nullptr; Header.Size = 0;
}


// The 19-instruction factory every class registers; see the header comment.
template<typename T>
int RpcPacketFactory(FPacketBase** OutPacket) {
    *OutPacket = nullptr;                               // MOV dword ptr [ESI],0x0
    T* Packet = new (std::nothrow) T;                   // PUSH size ; CALL operator_new
    if (Packet == nullptr) {
        return kPacketFactoryNoMemory;                  // MOV EAX,0x5
    }
    *OutPacket = Packet;                                // MOV dword ptr [ESI],EAX
    return kPacketFactoryOk;                            // XOR EAX,EAX
}

// Vtable 06db3fb4, slot 0 the purecall stub LAB_06db1dd0: abstract. CREATESHIP and
// CREATESOLAR derive from it. Its constructor and destructor parts are inlined into both
// concrete ones; what they build and tear down is the create-object header at +0x20,
// which the port holds as the first member of each class's payload,
// FRpcCreateObjectWire (rpc_containers.h). That type's constructor and destructor ARE
// this class's parts: the head stores 06d9cca2..06d9ccd2, the COMMON.DLL list ctor
// 06d9cce2 and DamageList ctor 06d9ccf3, and -- after 06d97bf9 / 06d9e78a store this
// vptr -- the DamageList (06d97bff), the list (06d97c54), the handle (06d97c94) and the
// id block (06d97ca7). Held as a real member, the compiler also emits the EH unwind retail
// has for it (FuncInfo_06db70a4, states 1..3). The destruction order is unchanged:
// derived body, then the payload member (header last), then FPacketBase.
class FRpcCreateObjectPacket : public FPacketBase {
protected:
    explicit FRpcCreateObjectPacket(unsigned int InPacketId) : FPacketBase(InPacketId) {}
public:
    ~FRpcCreateObjectPacket() override = 0;
};

// 06d97bf9 / 06d9e78a: the vptr store is all that is left of this part; the members it
// destroys belong to FRpcCreateObjectWire and are gone by the time this body runs.
FRpcCreateObjectPacket::~FRpcCreateObjectPacket() {
}




// ===========================================================================
// Channel 1 -- the classes registered by FUN_06d9ace0, in its registration order.
// ===========================================================================

// FLPACKET_COMMON_FIREWEAPON -- id 0x10002, registered at 06d9aced.
// Factory FUN_06d9af70: operator new(0x40) + ctor FUN_06d9afb0. Vtable .rdata:06db4388 =
// { 06d9b000, 06da4f60, 06da5550, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_FIREWEAPON : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_FIREWEAPON() : FPacketBase(0x10002u) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06d9afc5
        RpcInitializeField(Data.TargetPos.x, 0x7f7fffffu);   // 06d9afcd
        RpcInitializeField(Data.TargetPos.y, 0x7f7fffffu);   // 06d9afd0
        RpcInitializeField(Data.TargetPos.z, 0x7f7fffffu);   // 06d9afd3
        RpcInitializeField(Data.Hardpoints.AllocPad, 0u);   // allocator padding
        RpcInitializeField(Data.Hardpoints.Begin, 0u);   // 06d9afdd
        RpcInitializeField(Data.Hardpoints.End, 0u);   // 06d9afe0
        RpcInitializeField(Data.Hardpoints.Cap, 0u);   // 06d9afe3
    }
    // FUN_06d9b020
    ~FPacket_FLPACKET_COMMON_FIREWEAPON() override {
        // No test: 06d9b023 MOV EAX,[ESI+0x34] / 06d9b027 CALL free, then the three
        // dwords of the hardpoint vector cleared (06d9b031..06d9b037).
        ::operator delete(Data.Hardpoints.Begin);
        Data.Hardpoints.Begin = 0;
        Data.Hardpoints.End = 0;
        Data.Hardpoints.Cap = 0;
    }
    FPayloadCommonFireWeapon Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_UPDATEOBJECT -- id 0x10001, registered at 06d9ad03.
// Factory FUN_06d9aed0: operator new(0x4c) + ctor FUN_06d9af10. Vtable .rdata:06db4378 =
// { 06d9af50, 06da49e0, 06da4ca0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_UPDATEOBJECT : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_UPDATEOBJECT() : FPacketBase(0x10001u) {
        RpcInitializeField(Data.Position.x, 0u);   // 06d9af24
        RpcInitializeField(Data.Position.y, 0u);   // 06d9af27
        RpcInitializeField(Data.Position.z, 0u);   // 06d9af2a
        RpcInitializeField(Data.Orientation.w, 0x3f800000u);   // 06d9af2d
        RpcInitializeField(Data.Orientation.x, 0u);   // 06d9af34
        RpcInitializeField(Data.Orientation.y, 0u);   // 06d9af37
        RpcInitializeField(Data.Orientation.z, 0u);   // 06d9af3a
    }
    FPayloadCommonUpdateObject Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_CHATMSG -- id 0x10005, registered at 06d9ad19.
// Factory FUN_06d9b730: operator new(0x30) + ctor FUN_06d9b770. Vtable .rdata:06db4428 =
// { 06d9b7a0, 06da6420, 06da65d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_CHATMSG : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_CHATMSG() : FPacketBase(0x10005u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b791
        RpcInitializeField(Data.Size, 0u);   // 06d9b794
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9b797
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9b79a
    }
    // FUN_06d9b7c0
    ~FPacket_FLPACKET_COMMON_CHATMSG() override {
        if (Data.Buffer != nullptr) {   // 06d9b7c3..06d9b7d1
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadCommonChatMsg Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_ACTIVATEEQUIP -- id 0x10008, registered at 06d9ad2f.
// Factory FUN_06d9b7f0: operator new(0x28) + ctor FUN_06d9b830. Vtable .rdata:06db4438 =
// { 06d9af50, 06da67a0, 06da68f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_ACTIVATEEQUIP : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_ACTIVATEEQUIP() : FPacketBase(0x10008u) {
        RpcInitializeField(Data.EquipId, 0u);   // 06d9b844
    }
    FPayloadCommonActivateEquip Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_SETTARGET -- id 0x10004, registered at 06d9ad45.
// Factory FUN_06d9ba20: operator new(0x2c) + ctor FUN_06d9ba60. Vtable .rdata:06db4488 =
// { 06d9af50, 06da8b50, 06da8cd0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_SETTARGET : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_SETTARGET() : FPacketBase(0x10004u) {
        RpcInitializeField(Data.SubObjId, 0u);   // 06d9ba74
        RpcInitializeField(Data.TargetSubObjId, 0u);   // 06d9ba78
    }
    FPayloadCommonSetTarget Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_ACTIVATECRUISE -- id 0x1000e, registered at 06d9ad5b.
// Factory FUN_06d9b860: operator new(0x28) + ctor FUN_06d9b8a0. Vtable .rdata:06db4448 =
// { 06d9af50, 06db1b60, 06da6a50, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_ACTIVATECRUISE : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_ACTIVATECRUISE() : FPacketBase(0x1000eu) {
    }
    FPayloadCommonActivateCruise Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_ACTIVATETHRUSTERS -- id 0x10015, registered at 06d9ad71.
// Factory FUN_06d9b8d0: operator new(0x28) + ctor FUN_06d9b910. Vtable .rdata:06db4458 =
// { 06d9af50, 06dab0e0, 06daf230, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_ACTIVATETHRUSTERS : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_ACTIVATETHRUSTERS() : FPacketBase(0x10015u) {
    }
    FPayloadCommonActivateThrusters Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_GOTRADELANE -- id 0x1000f, registered at 06d9ad87.
// Factory FUN_06d9b940: operator new(0x30) + ctor FUN_06d9b980. Vtable .rdata:06db4468 =
// { 06d9af50, 06da6b80, 06da6cf0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_GOTRADELANE : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_GOTRADELANE() : FPacketBase(0x1000fu) {
    }
    FPayloadCommonGoTradelane Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_STOPTRADELANE -- id 0x10010, registered at 06d9ad9d.
// Factory FUN_06d9b9b0: operator new(0x2c) + ctor FUN_06d9b9f0. Vtable .rdata:06db4478 =
// { 06d9af50, 06db0160, 06da6e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_STOPTRADELANE : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_STOPTRADELANE() : FPacketBase(0x10010u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9ba11
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9ba14
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9ba17
    }
    FPayloadCommonStopTradelane Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_SET_WEAPON_GROUP -- id 0x10011, registered at 06d9adb3.
// Factory FUN_06d9b050: operator new(0x2c) + ctor FUN_06d9b090. Vtable .rdata:06db4398 =
// { 06d9b0c0, 06da6190, 06da5bc0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_SET_WEAPON_GROUP : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_SET_WEAPON_GROUP() : FPacketBase(0x10011u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b0b1
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b0b4
    }
    // FUN_06d9b0e0
    ~FPacket_FLPACKET_COMMON_SET_WEAPON_GROUP() override {
        // 06d9b0e3: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b0f0
            ::operator delete(Data.Buffer);   // 06d9b0f8
            Data.Buffer = nullptr;            // 06d9b100
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_PLAYER_TRADE -- id 0x10012, registered at 06d9adc9.
// Factory FUN_06d9ba90: operator new(0x44) + ctor FUN_06d9bad0. Vtable .rdata:06db4498 =
// { 06d9af50, 06da7030, 06da7430, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_PLAYER_TRADE : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_PLAYER_TRADE() : FPacketBase(0x10012u) {
        RpcInitializeField(Data.SubType, 0u);   // 06d9baf1
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9baf4
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9baf7
        RpcInitializeField(Data.EquipArchId, 0xffffffffu);   // 06d9bafa
        RpcInitializeField(Data.EquipCount, 0u);   // 06d9bb01
        RpcInitializeField(Data.EquipStatus, 0u);   // 06d9bb04
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06d9bb07
        RpcInitializeField(Data.Field_0x10, 0u);   // 06d9bb0a
    }
    FPayloadCommonPlayerTrade Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_SET_VISITED_STATE -- id 0x10013, registered at 06d9addf.
// Factory FUN_06d9b110: operator new(0x2c) + ctor FUN_06d9b150. Vtable .rdata:06db43a8 =
// { 06d9b180, 06da6190, 06da62d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_SET_VISITED_STATE : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_SET_VISITED_STATE() : FPacketBase(0x10013u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b171
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b174
    }
    // FUN_06d9b1a0
    ~FPacket_FLPACKET_COMMON_SET_VISITED_STATE() override {
        // 06d9b1a3: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b1b0
            ::operator delete(Data.Buffer);   // 06d9b1b8
            Data.Buffer = nullptr;            // 06d9b1c0
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_JETTISONCARGO -- id 0x10014, registered at 06d9adf5.
// Factory FUN_06d9bb10: operator new(0x2c) + ctor FUN_06d9bb50. Vtable .rdata:06db44a8 =
// { 06d9af50, 06dae620, 06da78d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_JETTISONCARGO : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_JETTISONCARGO() : FPacketBase(0x10014u) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06d9bb64
        RpcInitializeField(Data.ItemId, 0u);   // 06d9bb67
        RpcInitializeField(Data.Count, 0u);   // 06d9bb6b
    }
    FPayloadCommonJettisonCargo Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_REQUEST_BEST_PATH -- id 0x10016, registered at 06d9ae0b.
// Factory FUN_06d9b1d0: operator new(0x2c) + ctor FUN_06d9b210. Vtable .rdata:06db43b8 =
// { 06d9b240, 06da6190, 06da62d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_REQUEST_BEST_PATH : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_REQUEST_BEST_PATH() : FPacketBase(0x10016u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b231
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b234
    }
    // FUN_06d9b260
    ~FPacket_FLPACKET_COMMON_REQUEST_BEST_PATH() override {
        // 06d9b263: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b270
            ::operator delete(Data.Buffer);   // 06d9b278
            Data.Buffer = nullptr;            // 06d9b280
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_REQUEST_PLAYER_STATS -- id 0x10018, registered at 06d9ae21.
// Factory FUN_06d9b290: operator new(0x2c) + ctor FUN_06d9b2d0. Vtable .rdata:06db43c8 =
// { 06d9b300, 06da6190, 06da62d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_REQUEST_PLAYER_STATS : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_REQUEST_PLAYER_STATS() : FPacketBase(0x10018u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b2f1
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b2f4
    }
    // FUN_06d9b320
    ~FPacket_FLPACKET_COMMON_REQUEST_PLAYER_STATS() override {
        // 06d9b323: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b330
            ::operator delete(Data.Buffer);   // 06d9b338
            Data.Buffer = nullptr;            // 06d9b340
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_POP_UP_DIALOG -- id 0x1001b, registered at 06d9ae37.
// Factory FUN_06d9b350: operator new(0x34) + ctor FUN_06d9b390. Vtable .rdata:06db43d8 =
// { 06d9b3d0, 06da5de0, 06da5fe0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_POP_UP_DIALOG : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_POP_UP_DIALOG() : FPacketBase(0x1001bu) {
        RpcInitializeField(Data.SizeA, 0u);   // 06d9b3a4
        RpcInitializeField(Data.BufferA, 0u);   // 06d9b3a7
        RpcInitializeField(Data.SizeB, 0u);   // 06d9b3aa
        RpcInitializeField(Data.BufferB, 0u);   // 06d9b3ad
        RpcInitializeField(Data.Field_0x10, 0u);   // 06d9b3bd
    }
    // FUN_06d9b3f0
    ~FPacket_FLPACKET_COMMON_POP_UP_DIALOG() override {
        // Retail frees +0x2c FIRST and +0x24 second.
        if (Data.BufferB != nullptr) {   // 06d9b3f9..06d9b403
            ::operator delete(Data.BufferB);
        }
        if (Data.BufferA != nullptr) {   // 06d9b409..06d9b413
            ::operator delete(Data.BufferA);
        }
    }
    FPayloadCommonPopUpDialog Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_REQUEST_GROUP_POSITIONS -- id 0x10017, registered at 06d9ae4d.
// Factory FUN_06d9b430: operator new(0x2c) + ctor FUN_06d9b470. Vtable .rdata:06db43e8 =
// { 06d9b4a0, 06da6190, 06da62d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_REQUEST_GROUP_POSITIONS : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_REQUEST_GROUP_POSITIONS() : FPacketBase(0x10017u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b491
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b494
    }
    // FUN_06d9b4c0
    ~FPacket_FLPACKET_COMMON_REQUEST_GROUP_POSITIONS() override {
        // 06d9b4c3: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b4d0
            ::operator delete(Data.Buffer);   // 06d9b4d8
            Data.Buffer = nullptr;            // 06d9b4e0
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_SET_MISSION_LOG -- id 0x10019, registered at 06d9ae63.
// Factory FUN_06d9b4f0: operator new(0x2c) + ctor FUN_06d9b530. Vtable .rdata:06db43f8 =
// { 06d9b560, 06da6190, 06da62d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_SET_MISSION_LOG : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_SET_MISSION_LOG() : FPacketBase(0x10019u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b551
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b554
    }
    // FUN_06d9b580
    ~FPacket_FLPACKET_COMMON_SET_MISSION_LOG() override {
        // 06d9b583: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b590
            ::operator delete(Data.Buffer);   // 06d9b598
            Data.Buffer = nullptr;            // 06d9b5a0
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_REQUEST_RANK_LEVEL -- id 0x1001a, registered at 06d9ae79.
// Factory FUN_06d9b670: operator new(0x2c) + ctor FUN_06d9b6b0. Vtable .rdata:06db4418 =
// { 06d9b6e0, 06da6190, 06da62d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_REQUEST_RANK_LEVEL : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_REQUEST_RANK_LEVEL() : FPacketBase(0x1001au) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b6d1
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b6d4
    }
    // FUN_06d9b700
    ~FPacket_FLPACKET_COMMON_REQUEST_RANK_LEVEL() override {
        // 06d9b703: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b710
            ::operator delete(Data.Buffer);   // 06d9b718
            Data.Buffer = nullptr;            // 06d9b720
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_SET_INTERFACE_STATE -- id 0x1001c, registered at 06d9ae8f.
// Factory FUN_06d9b5b0: operator new(0x2c) + ctor FUN_06d9b5f0. Vtable .rdata:06db4408 =
// { 06d9b620, 06da6190, 06da62d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_SET_INTERFACE_STATE : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_SET_INTERFACE_STATE() : FPacketBase(0x1001cu) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9b611
        RpcInitializeField(Data.bOwnsBuffer, 0u);   // 06d9b614
    }
    // FUN_06d9b640
    ~FPacket_FLPACKET_COMMON_SET_INTERFACE_STATE() override {
        // 06d9b643: the byte at +0x28 says whether the packet owns the block at +0x20 -- the
        // IClient-side sender sets it on the CALLER's pointer, the IServerImpl-side one on
        // its own copy, the wire decoder on its own allocation.
        if (Data.bOwnsBuffer != 0 &&
            Data.Buffer != nullptr) {   // 06d9b650
            ::operator delete(Data.Buffer);   // 06d9b658
            Data.Buffer = nullptr;            // 06d9b660
        }
    }
    FPayloadCommonBuffer Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_COMMON_TRACTOROBJECTS -- id 0x1001d, registered at 06d9aea5.
// Factory FUN_06d9bb80: operator new(0x38) + ctor FUN_06d9bbc0. Vtable .rdata:06db44b8 =
// { 06d9bc00, 06da7a00, 06da7b90, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_COMMON_TRACTOROBJECTS : public FPacketBase {
public:
    FPacket_FLPACKET_COMMON_TRACTOROBJECTS() : FPacketBase(0x1001du) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06d9bbd9
        RpcInitializeField(Data.TractorEquipId, 0u);   // 06d9bbdc
        RpcInitializeField(Data.TargetIds.AllocPad, 0u);   // allocator padding
        RpcInitializeField(Data.TargetIds.Begin, 0u);   // 06d9bbe3
        RpcInitializeField(Data.TargetIds.End, 0u);   // 06d9bbe6
        RpcInitializeField(Data.TargetIds.Cap, 0u);   // 06d9bbe9
    }
    // FUN_06d9bc20
    ~FPacket_FLPACKET_COMMON_TRACTOROBJECTS() override {
        // No test: 06d9bc23 / 06d9bc27 CALL free, then the three vector dwords cleared.
        ::operator delete(Data.TargetIds.Begin);
        Data.TargetIds.Begin = 0;
        Data.TargetIds.End = 0;
        Data.TargetIds.Cap = 0;
    }
    FPayloadCommonTractorObjects Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// ===========================================================================
// Channel 2 -- the classes registered by FUN_06d9bc80, in its registration order.
// ===========================================================================

// FLPACKET_SERVER_CONNECTRESPONSE -- id 0x20001, registered at 06d9bc8d.
// Factory FUN_06d9c7b0: operator new(0x24) + ctor FUN_06d9c7f0. Vtable .rdata:06db4fec =
// { 06d9af50, 06db0310, 06db03f0, 06da8240 }.
class FPacket_FLPACKET_SERVER_CONNECTRESPONSE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CONNECTRESPONSE() : FPacketBase(0x20001u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9c804
    }
    void Dump(std::ostream& Out) const override {   // 06da8240
        RpcDumpServerConnectResponse(*this, Out);
    }
    FPayloadServerConnectResponse Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_LOGINRESPONSE -- id 0x20002, registered at 06d9bca3.
// Factory FUN_06d9c820: operator new(0x24) + ctor FUN_06d9c860. Vtable .rdata:06db4ffc =
// { 06d9af50, 06da82e0, 06da83c0, 06da84a0 }.
class FPacket_FLPACKET_SERVER_LOGINRESPONSE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_LOGINRESPONSE() : FPacketBase(0x20002u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9c874
    }
    void Dump(std::ostream& Out) const override {   // 06da84a0
        RpcDumpServerLoginResponse(*this, Out);
    }
    FPayloadServerByte Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_DAMAGEOBJECT -- id 0x20005, registered at 06d9bcb9.
// Factory FUN_06d9c890: operator new(0x40) + ctor FUN_06d9c8d0. Vtable .rdata:06db3cb0 =
// { 06d909b0, 06d90480, 06d906c0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_DAMAGEOBJECT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_DAMAGEOBJECT() : FPacketBase(0x20005u) {
    }
    // FUN_06d90230
    ~FPacket_FLPACKET_SERVER_DAMAGEOBJECT() override {
        // 06d9023b..06d9027c is the DamageList destructor inlined: every node erased with
        // --Size, the sentinel freed, Head and Size cleared. The payload holds Common.dll's
        // DamageList itself, whose destructor runs after this body.
    }
    FPayloadServerDamageObject Data;   // +0x20; Field_0x00 is left alone, as retail's ctor does
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_DESTROYOBJECT -- id 0x20006, registered at 06d9bccf.
// Factory FUN_06d9cac0: operator new(0x28) + ctor FUN_06d9cb00. Vtable .rdata:06db503c =
// { 06d9af50, 06dab0e0, 06daf230, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_DESTROYOBJECT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_DESTROYOBJECT() : FPacketBase(0x20006u) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06d9cb14
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9cb17
    }
    FPayloadServerDestroyObject Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CREATESHIP -- id 0x20004, registered at 06d9bce5.
// Factory FUN_06d9cc20: operator new(0xec) + ctor FUN_06d9cc60. Vtable .rdata:06db3fc4 =
// { 06d98640, 06d97d20, 06d98250, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CREATESHIP : public FRpcCreateObjectPacket {
public:
    // FUN_06d9cc60. Data.Common is built first, by FRpcCreateObjectWire's constructors
    // (06d9cca2..06d9ccf3: the head, then COMMON.DLL's std::list<CollisionGroupDesc> ctor
    // at +0x74 and DamageList ctor at +0x80); the body is the tail, 06d9ccfd..06d9cd77.
    FPacket_FLPACKET_SERVER_CREATESHIP() : FRpcCreateObjectPacket(0x20004u) {
        Data.Field_0x7c = 0;              // 06d9ccfd  byte +0x9c
        Data.Field_0x80 = 0;              // 06d9cd03  +0xa0
        Data.Field_0x84 = 0.0f;           // 06d9cd09  +0xa4 (integer 0 == +0.0f)
        Data.Field_0x88 = 0.0f;           // 06d9cd0f  +0xa8
        Data.Field_0x8c = 0;              // 06d9cd15  +0xac
        Data.Field_0x90 = 0.0f;           // 06d9cd1b  +0xb0
        Data.Field_0x94 = 0.0f;           // 06d9cd21  +0xb4
        Data.Field_0x98 = 0.0f;           // 06d9cd27  +0xb8
        Data.Field_0x9c = 0;              // 06d9cd2d  +0xbc
        Data.Field_0xa0 = 0;              // 06d9cd33  word +0xc0
        Data.Field_0xa2 = 0;              // 06d9cd3a  byte +0xc2
        Data.Field_0xa4 = 0;              // 06d9cd40  word +0xc4
        Data.NameASize = 0;               // 06d9cd47  +0xc8
        Data.NameABuffer = nullptr;       // 06d9cd4d  +0xcc
        Data.NameBSize = 0;               // 06d9cd53  +0xd0
        Data.NameBBuffer = nullptr;       // 06d9cd59  +0xd4
        Data.DisplayNameLength = 0;       // 06d9cd5f  +0xd8
        Data.DisplayName = nullptr;       // 06d9cd65  +0xdc
        Data.Affiliation = 0;             // 06d9cd6b  +0xe0
        Data.Attitude = 0.0f;             // 06d9cd71  +0xe4
        Data.Field_0xc8 = 0;              // 06d9cd77  byte +0xe8
    }
    // FUN_06d97b90
    ~FPacket_FLPACKET_SERVER_CREATESHIP() override {
        if (Data.DisplayName != nullptr) {                     // 06d97bab..06d97bc3 (+0xdc)
            ::operator delete(Data.DisplayName);
            Data.DisplayName = nullptr;
        }
        if (Data.NameBBuffer != nullptr) {                     // 06d97bd1..06d97bdc (+0xd4)
            ::operator delete(Data.NameBBuffer);
        }
        if (Data.NameABuffer != nullptr) {                     // 06d97be4..06d97bef (+0xcc)
            ::operator delete(Data.NameABuffer);
        }
        // 06d97bf9 stores the abstract base vptr 06db3fb4; Data.Common's destructor
        // (06d97bff..06d97cb1) and ~FPacketBase follow.
    }
    FPayloadServerCreateShip Data;   // +0x20; retail's class is operator new(0xec)
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_REQUEST_RETURNED -- id 0x20044, registered at 06d9bcfb.
// Factory FUN_06d9d3d0: operator new(0x28) + ctor FUN_06d9d410. Vtable .rdata:06db50cc =
// { 06d9af50, 06daa820, 06daa990, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_REQUEST_RETURNED : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_REQUEST_RETURNED() : FPacketBase(0x20044u) {
    }
    FPayloadServerRequestReturned Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CHARACTERINFO -- id 0x20003, registered at 06d9bd11.
// Factory FUN_06d9d4b0: operator new(0x30) + ctor FUN_06d9d4f0. Vtable .rdata:06db3dc4 =
// { 06d95b70, 06d949d0, 06d934d0, 06d93310 }.
class FPacket_FLPACKET_SERVER_CHARACTERINFO : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CHARACTERINFO() : FPacketBase(0x20003u) {
        RpcBuildListSentinel(Data.Records);   // 06d9d549 operator new(0xc), Head
    }
    // FUN_06d93350
    ~FPacket_FLPACKET_SERVER_CHARACTERINFO() override {
        // 06d9337c..06d9346c: every record first (two id blocks, the collision list, the
        // equipment handle, the two strings, the record), then 06d93472..06d934ab the
        // nodes through FUN_06d901f0 and the sentinel.
        RpcCharacterInfoWireListRelease(
            &Data.Records);
    }
    void Dump(std::ostream& Out) const override {   // 06d93310
        RpcDumpServerCharacterInfo(*this, Out);
    }
    FPayloadServerCharacterInfo Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_LAUNCH -- id 0x20007, registered at 06d9bd27.
// Factory FUN_06d9d570: operator new(0x48) + ctor FUN_06d9d5b0. Vtable .rdata:06db50ec =
// { 06d9af50, 06daab40, 06daad40, 06daaee0 }.
class FPacket_FLPACKET_SERVER_LAUNCH : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_LAUNCH() : FPacketBase(0x20007u) {
        RpcInitializeField(Data.Position.x, 0u);   // 06d9d5c4
        RpcInitializeField(Data.Position.y, 0u);   // 06d9d5c7
        RpcInitializeField(Data.Position.z, 0u);   // 06d9d5ca
        RpcInitializeField(Data.Orientation.w, 0x3f800000u);   // 06d9d5cd
        RpcInitializeField(Data.Orientation.x, 0u);   // 06d9d5d4
        RpcInitializeField(Data.Orientation.y, 0u);   // 06d9d5d7
        RpcInitializeField(Data.Orientation.z, 0u);   // 06d9d5da
    }
    void Dump(std::ostream& Out) const override {   // 06daaee0
        RpcDumpServerLaunch(*this, Out);
    }
    FPayloadServerLaunch Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CHARSELECTVERIFIED -- id 0x20008, registered at 06d9bd3d.
// Factory FUN_06d9db50: operator new(0x30) + ctor FUN_06d9db90. Vtable .rdata:06db517c =
// { 06d9af50, 06dabdf0, 06dabf10, 06dac020 }.
class FPacket_FLPACKET_SERVER_CHARSELECTVERIFIED : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CHARSELECTVERIFIED() : FPacketBase(0x20008u) {
    }
    void Dump(std::ostream& Out) const override {   // 06dac020
        RpcDumpServerCharSelectVerified(*this, Out);
    }
    FPayloadServerCharSelectVerified Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_ACTIVATEOBJECT -- id 0x2000a, registered at 06d9bd53.
// Factory FUN_06d9ca50: operator new(0x2c) + ctor FUN_06d9ca90. Vtable .rdata:06db502c =
// { 06d9af50, 06da8e30, 06da8f80, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_ACTIVATEOBJECT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_ACTIVATEOBJECT() : FPacketBase(0x2000au) {
    }
    FPayloadServerActivateObject Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_LAND -- id 0x2000b, registered at 06d9bd69.
// Factory FUN_06d9d440: operator new(0x2c) + ctor FUN_06d9d480. Vtable .rdata:06db50dc =
// { 06d9af50, 06db0160, 06da6e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_LAND : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_LAND() : FPacketBase(0x2000bu) {
    }
    FPayloadServerThreeDwords Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFCOMPLETENEWSBROADCASTLIST -- id 0x2000e, registered at 06d9bd7f.
// Factory FUN_06d9dd10: operator new(0x24) + ctor FUN_06d9dd50. Vtable .rdata:06db51ac =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFCOMPLETENEWSBROADCASTLIST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFCOMPLETENEWSBROADCASTLIST() : FPacketBase(0x2000eu) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFCOMPLETEMISSIONCOMPUTERLIST -- id 0x20010, registered at 06d9bd95.
// Factory FUN_06d9dca0: operator new(0x24) + ctor FUN_06d9dce0. Vtable .rdata:06db519c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFCOMPLETEMISSIONCOMPUTERLIST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFCOMPLETEMISSIONCOMPUTERLIST() : FPacketBase(0x20010u) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFCOMPLETECHARLIST -- id 0x2000f, registered at 06d9bdab.
// Factory FUN_06d9dc30: operator new(0x24) + ctor FUN_06d9dc70. Vtable .rdata:06db518c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFCOMPLETECHARLIST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFCOMPLETECHARLIST() : FPacketBase(0x2000fu) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFCOMPLETESCRIPTBEHAVIORLIST -- id 0x20011, registered at 06d9bdc1.
// Factory FUN_06d9dd80: operator new(0x24) + ctor FUN_06d9ddc0. Vtable .rdata:06db51bc =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFCOMPLETESCRIPTBEHAVIORLIST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFCOMPLETESCRIPTBEHAVIORLIST() : FPacketBase(0x20011u) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFCOMPLETEAMBIENTSCRIPTLIST -- id 0x20013, registered at 06d9bdd7.
// Factory FUN_06d9ddf0: operator new(0x24) + ctor FUN_06d9de30. Vtable .rdata:06db51cc =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFCOMPLETEAMBIENTSCRIPTLIST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFCOMPLETEAMBIENTSCRIPTLIST() : FPacketBase(0x20013u) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SYSTEM_SWITCH_OUT -- id 0x20021, registered at 06d9bded.
// Factory FUN_06d9cb30: operator new(0x28) + ctor FUN_06d9cb70. Vtable .rdata:06db504c =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SYSTEM_SWITCH_OUT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SYSTEM_SWITCH_OUT() : FPacketBase(0x20021u) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SYSTEM_SWITCH_IN -- id 0x20022, registered at 06d9be03.
// Factory FUN_06d9cba0: operator new(0x44) + ctor FUN_06d9cbe0. Vtable .rdata:06db505c =
// { 06d9af50, 06da9260, 06da9430, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SYSTEM_SWITCH_IN : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SYSTEM_SWITCH_IN() : FPacketBase(0x20022u) {
        RpcInitializeField(Data.Position.x, 0u);   // 06d9cbf4
        RpcInitializeField(Data.Position.y, 0u);   // 06d9cbf7
        RpcInitializeField(Data.Position.z, 0u);   // 06d9cbfa
        RpcInitializeField(Data.Orientation.w, 0x3f800000u);   // 06d9cbfd
        RpcInitializeField(Data.Orientation.x, 0u);   // 06d9cc04
        RpcInitializeField(Data.Orientation.y, 0u);   // 06d9cc07
        RpcInitializeField(Data.Orientation.z, 0u);   // 06d9cc0a
    }
    FPayloadServerSystemSwitchIn Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETSHIPARCH -- id 0x20023, registered at 06d9be19.
// Factory FUN_06d9c740: operator new(0x24) + ctor FUN_06d9c780. Vtable .rdata:06db4fdc =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETSHIPARCH : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETSHIPARCH() : FPacketBase(0x20023u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9c794
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETEQUIPMENT -- id 0x20024, registered at 06d9be2f.
// Factory FUN_06d9c660: operator new(0x24) + ctor FUN_06d9c6a0. Vtable .rdata:06db3cf0 =
// { 06d91320, 06d916a0, 06d95bf0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETEQUIPMENT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETEQUIPMENT() : FPacketBase(0x20024u) {
        RpcInitializeField(Data, 0u);   // 06d9c6b4
    }
    // FUN_06d91310
    ~FPacket_FLPACKET_SERVER_SETEQUIPMENT() override {
        if (Data != nullptr) { RpcEquipHandleDestroy(Data); ::operator delete(Data); }
    }
    FRpcEquipWireHandle* Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETCARGO -- id 0x20025, registered at 06d9be45.
// Factory FUN_06d9c6d0: operator new(0x24) + ctor FUN_06d9c710. Vtable .rdata:06db3d10 =
// { 06d91680, 06d916a0, 06d95bf0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETCARGO : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETCARGO() : FPacketBase(0x20025u) {
        RpcInitializeField(Data, 0u);   // 06d9c724
    }
    // FUN_06d91670
    ~FPacket_FLPACKET_SERVER_SETCARGO() override {
        if (Data != nullptr) { RpcEquipHandleDestroy(Data); ::operator delete(Data); }
    }
    FRpcEquipWireHandle* Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_REQUESTCREATESHIPRESP -- id 0x20027, registered at 06d9be5b.
// Factory FUN_06d9c5f0: operator new(0x28) + ctor FUN_06d9c630. Vtable .rdata:06db4fcc =
// { 06d9af50, 06da7fe0, 06da8100, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_REQUESTCREATESHIPRESP : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_REQUESTCREATESHIPRESP() : FPacketBase(0x20027u) {
    }
    FPayloadServerRequestCreateShipResp Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETSTARTROOM -- id 0x2000d, registered at 06d9be71.
// Factory FUN_06d9de60: operator new(0x28) + ctor FUN_06d9dea0. Vtable .rdata:06db51dc =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETSTARTROOM : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETSTARTROOM() : FPacketBase(0x2000du) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFDESTROYCHARACTER -- id 0x20015, registered at 06d9be87.
// Factory FUN_06d9ded0: operator new(0x28) + ctor FUN_06d9df10. Vtable .rdata:06db51ec =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFDESTROYCHARACTER : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFDESTROYCHARACTER() : FPacketBase(0x20015u) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFDESTROYNEWSBROADCAST -- id 0x20014, registered at 06d9be9d.
// Factory FUN_06d9dfb0: operator new(0x28) + ctor FUN_06d9dff0. Vtable .rdata:06db520c =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFDESTROYNEWSBROADCAST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFDESTROYNEWSBROADCAST() : FPacketBase(0x20014u) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFDESTROYMISSIONCOMPUTER -- id 0x20016, registered at 06d9beb3.
// Factory FUN_06d9df40: operator new(0x28) + ctor FUN_06d9df80. Vtable .rdata:06db51fc =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFDESTROYMISSIONCOMPUTER : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFDESTROYMISSIONCOMPUTER() : FPacketBase(0x20016u) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFDESTROYSCRIPTBEHAVIOR -- id 0x20017, registered at 06d9bec9.
// Factory FUN_06d9e020: operator new(0x28) + ctor FUN_06d9e060. Vtable .rdata:06db521c =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFDESTROYSCRIPTBEHAVIOR : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFDESTROYSCRIPTBEHAVIOR() : FPacketBase(0x20017u) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFDESTROYAMBIENTSCRIPT -- id 0x20019, registered at 06d9bedf.
// Factory FUN_06d9e090: operator new(0x28) + ctor FUN_06d9e0d0. Vtable .rdata:06db522c =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFDESTROYAMBIENTSCRIPT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFDESTROYAMBIENTSCRIPT() : FPacketBase(0x20019u) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFSCRIPTBEHAVIOR -- id 0x2001a, registered at 06d9bef5.
// Factory FUN_06d9e100: operator new(0x28) + ctor FUN_06d9e140. Vtable .rdata:06db3f24 =
// { 06d976e0, 06d97570, 06d978f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFSCRIPTBEHAVIOR : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFSCRIPTBEHAVIOR() : FPacketBase(0x2001au) {
        RpcInitializeField(Data.Size, 0u);   // 06d9e154
        RpcInitializeField(Data.Buffer, 0u);   // 06d9e157
    }
    // FUN_06d97540
    ~FPacket_FLPACKET_SERVER_GFSCRIPTBEHAVIOR() override {
        if (Data.Buffer != nullptr) {   // 06d97543..06d97551
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadServerBlob Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFUPDATEAMBIENTSCRIPT -- id 0x2001f, registered at 06d9bf0b.
// Factory FUN_06d9e250: operator new(0x28) + ctor FUN_06d9e290. Vtable .rdata:06db3f44 =
// { 06d978a0, 06da6190, 06d97730, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFUPDATEAMBIENTSCRIPT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFUPDATEAMBIENTSCRIPT() : FPacketBase(0x2001fu) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9e2a4
        RpcInitializeField(Data.Size, 0u);   // 06d9e2a7
    }
    // FUN_06d97700
    ~FPacket_FLPACKET_SERVER_GFUPDATEAMBIENTSCRIPT() override {
        if (Data.Buffer != nullptr) {   // 06d97703..06d97711
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadServerBlobReversed Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_MISSIONSAVEA -- id 0x2005b, registered at 06d9bf21.
// Factory FUN_06d9f090: operator new(0x24) + ctor FUN_06d9f0d0. Vtable .rdata:06db536c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_MISSIONSAVEA : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_MISSIONSAVEA() : FPacketBase(0x2005bu) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFUPDATEMISSIONCOMPUTER -- id 0x2001d, registered at 06d9bf37.
// Factory FUN_06d9e170: operator new(0x28) + ctor FUN_06d9e1b0. Vtable .rdata:06db3f64 =
// { 06d97a90, 06d97570, 06d978f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFUPDATEMISSIONCOMPUTER : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFUPDATEMISSIONCOMPUTER() : FPacketBase(0x2001du) {
        RpcInitializeField(Data.Size, 0u);   // 06d9e1c4
        RpcInitializeField(Data.Buffer, 0u);   // 06d9e1c7
    }
    // FUN_06d978c0
    ~FPacket_FLPACKET_SERVER_GFUPDATEMISSIONCOMPUTER() override {
        if (Data.Buffer != nullptr) {   // 06d978c3..06d978d1
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadServerBlob Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFUPDATENEWSBROADCAST -- id 0x2001e, registered at 06d9bf4d.
// Factory FUN_06d9e1e0: operator new(0x28) + ctor FUN_06d9e220. Vtable .rdata:06db3f94 =
// { 06d97b70, 06d97570, 06d978f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFUPDATENEWSBROADCAST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFUPDATENEWSBROADCAST() : FPacketBase(0x2001eu) {
        RpcInitializeField(Data.Size, 0u);   // 06d9e234
        RpcInitializeField(Data.Buffer, 0u);   // 06d9e237
    }
    // FUN_06d97ad0
    ~FPacket_FLPACKET_SERVER_GFUPDATENEWSBROADCAST() override {
        if (Data.Buffer != nullptr) {   // 06d97ad3..06d97ae1
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadServerBlob Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFMISSIONVENDORACCEPTANCE -- id 0x20020, registered at 06d9bf63.
// Factory FUN_06d9e2c0: operator new(0x28) + ctor FUN_06d9e300. Vtable .rdata:06db3f74 =
// { 06d97ab0, 06d97570, 06d978f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFMISSIONVENDORACCEPTANCE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFMISSIONVENDORACCEPTANCE() : FPacketBase(0x20020u) {
        RpcInitializeField(Data.Size, 0u);   // 06d9e31a
        RpcInitializeField(Data.Buffer, 0u);   // 06d9e31d
    }
    // FUN_06d97a30
    ~FPacket_FLPACKET_SERVER_GFMISSIONVENDORACCEPTANCE() override {
        if (Data.Buffer != nullptr) {   // 06d97a33..06d97a41
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadServerBlob Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFMISSIONVENDORWHYEMPTY -- id 0x2005a, registered at 06d9bf79.
// Factory FUN_06d9e330: operator new(0x24) + ctor FUN_06d9e370. Vtable .rdata:06db523c =
// { 06d9af50, 06da82e0, 06da83c0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFMISSIONVENDORWHYEMPTY : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFMISSIONVENDORWHYEMPTY() : FPacketBase(0x2005au) {
    }
    FPayloadServerByte Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_GFUPDATECHAR -- id 0x20026, registered at 06d9bf8f.
// Factory FUN_06d9dbc0: operator new(0x28) + ctor FUN_06d9dc00. Vtable .rdata:06db3f04 =
// { 06d97520, 06d97570, 06d978f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_GFUPDATECHAR : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_GFUPDATECHAR() : FPacketBase(0x20026u) {
        RpcInitializeField(Data.Size, 0u);   // 06d9dc14
        RpcInitializeField(Data.Buffer, 0u);   // 06d9dc17
    }
    // FUN_06d974c0
    ~FPacket_FLPACKET_SERVER_GFUPDATECHAR() override {
        if (Data.Buffer != nullptr) {   // 06d974c3..06d974d1
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadServerBlob Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CREATELOOT -- id 0x20028, registered at 06d9bfa5.
// Factory FUN_06d9d100: operator new(0x34) + ctor FUN_06d9d140. Vtable .rdata:06db50ac =
// { 06d9d1d0, 06d928c0, 06d92d20, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CREATELOOT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CREATELOOT() : FPacketBase(0x20028u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9d17f
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9d182
        RpcBuildListSentinel(Data.Items);   // 06d9d19c operator new(0x50), Head
    }
    // FUN_06d9d1f0
    ~FPacket_FLPACKET_SERVER_CREATELOOT() override {
        // 06d9d1f5..06d9d238: the list at +0x28 (Head +0x2c, Size +0x30).
        RpcDestroyEmbeddedList(Data.Items);
    }
    FPayloadServerCreateLoot Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETREPUTATION -- id 0x20029, registered at 06d9bfbb.
// Factory FUN_06d9d250: operator new(0x68) + ctor FUN_06d9d290. Vtable .rdata:06db3d50 =
// { 06d91eb0, 06d91ed0, 06d92350, 06d92860 }.
class FPacket_FLPACKET_SERVER_SETREPUTATION : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETREPUTATION() : FPacketBase(0x20029u) {
        RpcInitializeField(Data.NameASize, 0u);   // 06d9d2d0
        RpcInitializeField(Data.NameABuffer, 0u);   // 06d9d2d3
        RpcInitializeField(Data.NameBSize, 0u);   // 06d9d2d6
        RpcInitializeField(Data.NameBBuffer, 0u);   // 06d9d2d9
        RpcInitializeField(Data.Field_0x18, 0x00000002u);   // 06d9d2e1
        RpcInitializeField(Data.Attitude, 0u);   // 06d9d2ec
        RpcInitializeField(Data.Field_0x14, 0x00000001u);   // 06d9d2ef
        RpcInitializeField(Data.Field_0x1c, 0x00000004u);   // 06d9d2f2
        RpcInitializeField(Data.Field_0x20, 0x00000008u);   // 06d9d2f9
        RpcInitializeField(Data.Field_0x24, 0x00000010u);   // 06d9d300
        RpcBuildListSentinel(Data.Relations);   // 06d9d31a operator new(0xc), Head
        RpcInitializeField(Data.Field_0x34, 0u);   // 06d9d323
        RpcInitializeField(Data.VibeHandle, 0u);   // 06d9d326
        RpcInitializeField(Data.DisplayNameLength, 0u);   // 06d9d329
        RpcInitializeField(Data.DisplayName, 0u);   // 06d9d32c
        RpcInitializeField(Data.Field_0x3c, 0xffffffffu);   // 06d9d32f
    }
    // FUN_06d91dd0
    ~FPacket_FLPACKET_SERVER_SETREPUTATION() override {
        // 06d91df6..06d91e1c: free every node's value first, testing each for null.
        auto* Sentinel = Data.Relations.Head;
        for (auto* Node = Sentinel->Next; Node != Sentinel; Node = Node->Next) {
            if (Node->Value != nullptr) {
                ::operator delete(Node->Value);
            }
        }
        if (Data.DisplayName != nullptr) {   // 06d91e1e..06d91e26
            ::operator delete(Data.DisplayName);
        }
        RpcDestroyEmbeddedList(Data.Relations);   // 06d91e2f..06d91e66, FUN_06d901f0
        if (Data.NameBBuffer != nullptr) {   // 06d91e69..06d91e73
            ::operator delete(Data.NameBBuffer);
        }
        if (Data.NameABuffer != nullptr) {   // 06d91e7b..06d91e83
            ::operator delete(Data.NameABuffer);
        }
    }
    void Dump(std::ostream& Out) const override {   // 06d92860
        RpcDumpServerSetReputation(*this, Out);
    }
    FPayloadServerSetReputation Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_ADJUSTATTITUDE -- id 0x2002a, registered at 06d9bfd1.
// Factory FUN_06d9d360: operator new(0x28) + ctor FUN_06d9d3a0. Vtable .rdata:06db50bc =
// { 06d9af50, 06daa0c0, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_ADJUSTATTITUDE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_ADJUSTATTITUDE() : FPacketBase(0x2002au) {
    }
    FPayloadServerAdjustAttitude Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETGROUPFEELINGS -- id 0x2002b, registered at 06d9bfe7.
// Factory FUN_06d9c500: operator new(0x34) + ctor FUN_06d9c540. Vtable .rdata:06db3d30 =
// { 06d91830, 06d91890, 06d91a40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETGROUPFEELINGS : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETGROUPFEELINGS() : FPacketBase(0x2002bu) {
        RpcInitializeField(Data.Name, 0u);   // 06d9c57f
        RpcInitializeField(Data.NameSize, 0u);   // 06d9c582
        RpcBuildListSentinel(Data.Relations);   // 06d9c59f operator new(0xc), Head
    }
    // FUN_06d917a0
    ~FPacket_FLPACKET_SERVER_SETGROUPFEELINGS() override {
        // 06d917a4..06d917c9: free every node's value first, testing each for null.
        auto* Sentinel = Data.Relations.Head;
        for (auto* Node = Sentinel->Next; Node != Sentinel; Node = Node->Next) {
            if (Node->Value != nullptr) {
                ::operator delete(Node->Value);
            }
        }
        if (Data.Name != nullptr) {   // 06d917cb..06d917d3
            ::operator delete(Data.Name);
        }
        RpcDestroyEmbeddedList(Data.Relations);   // 06d917db..06d9181f
    }
    FPayloadServerSetGroupFeelings Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CREATEMINE -- id 0x2002c, registered at 06d9bffd.
// Factory FUN_06d9cdc0: operator new(0x68) + ctor FUN_06d9ce00. Vtable .rdata:06db506c =
// { 06d9af50, 06da95d0, 06da98d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CREATEMINE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CREATEMINE() : FPacketBase(0x2002cu) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9ce14
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9ce17
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9ce1a
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06d9ce1d
        RpcInitializeField(Data.Field_0x10, 0x3f800000u);   // 06d9ce21
        RpcInitializeField(Data.Field_0x14, 0u);   // 06d9ce28
        RpcInitializeField(Data.Field_0x18, 0u);   // 06d9ce2b
        RpcInitializeField(Data.Field_0x1c, 0u);   // 06d9ce2e
        RpcInitializeField(Data.Field_0x20, 0u);   // 06d9ce31
        RpcInitializeField(Data.Field_0x24, 0u);   // 06d9ce34
        RpcInitializeField(Data.Field_0x28, 0u);   // 06d9ce37
        RpcInitializeField(Data.Field_0x2c, 0u);   // 06d9ce3a
        RpcInitializeField(Data.Field_0x30, 0u);   // 06d9ce3d
        RpcInitializeField(Data.Field_0x34, 0u);   // 06d9ce40
        RpcInitializeField(Data.Field_0x38, 0u);   // 06d9ce43
        RpcInitializeField(Data.Field_0x3c, 0u);   // 06d9ce46
        RpcInitializeField(Data.Field_0x40, 0u);   // 06d9ce49
        RpcInitializeField(Data.Field_0x44, 0u);   // 06d9ce4c
    }
    FPayloadServerCreateMine Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CREATECOUNTER -- id 0x2002d, registered at 06d9c013.
// Factory FUN_06d9ce60: operator new(0x68) + ctor FUN_06d9cea0. Vtable .rdata:06db507c =
// { 06d9af50, 06da9b50, 06da9e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CREATECOUNTER : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CREATECOUNTER() : FPacketBase(0x2002du) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9cebd
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9cec0
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9cec3
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06d9cec6
        RpcInitializeField(Data.Field_0x10, SUBOBJ_ID_NONE);   // 06d9ced2 COMMON.DLL SUBOBJ_ID_NONE
        RpcInitializeField(Data.Field_0x14, 0x3f800000u);   // 06d9ced6
        RpcInitializeField(Data.Field_0x18, 0u);   // 06d9cedd
        RpcInitializeField(Data.Field_0x1c, 0u);   // 06d9cee0
        RpcInitializeField(Data.Field_0x20, 0u);   // 06d9cee3
        RpcInitializeField(Data.Field_0x24, 0u);   // 06d9cee6
        RpcInitializeField(Data.Field_0x28, 0u);   // 06d9cee9
        RpcInitializeField(Data.Field_0x2c, 0u);   // 06d9ceec
        RpcInitializeField(Data.Field_0x30, 0u);   // 06d9ceef
        RpcInitializeField(Data.Field_0x34, 0u);   // 06d9cef2
        RpcInitializeField(Data.Field_0x38, 0u);   // 06d9cef5
        RpcInitializeField(Data.Field_0x3c, 0u);   // 06d9cef8
        RpcInitializeField(Data.Field_0x40, 0u);   // 06d9cefb
        RpcInitializeField(Data.Field_0x44, 0u);   // 06d9cefe
    }
    FPayloadServerCreateCounter Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_EXPLODEASTEROIDMINE -- id 0x20031, registered at 06d9c029.
// Factory FUN_06d9cf10: operator new(0x30) + ctor FUN_06d9cf50. Vtable .rdata:06db508c =
// { 06d9af50, 06db14f0, 06dad820, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_EXPLODEASTEROIDMINE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_EXPLODEASTEROIDMINE() : FPacketBase(0x20031u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9cf64
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9cf67
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9cf6a
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06d9cf6d
    }
    FPayloadServerFourDwords Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_LOADHINT -- id 0x2004d, registered at 06d9c03f.
// Factory FUN_06d9cf80: operator new(0x2c) + ctor FUN_06d9cfc0. Vtable .rdata:06db3cd0 =
// { 06d912c0, 06d90a50, 06d90ba0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_LOADHINT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_LOADHINT() : FPacketBase(0x2004du) {
        RpcInitializeField(Data.Buffer, 0u);   // 06d9cfe1
        RpcInitializeField(Data.Size, 0u);   // 06d9cfe4
        RpcInitializeField(Data.Kind, 0u);   // 06d9cfe7
    }
    // FUN_06d909d0
    ~FPacket_FLPACKET_SERVER_LOADHINT() override {
        if (Data.Buffer != nullptr) {   // 06d909d3..06d909e9
            ::operator delete(Data.Buffer);
            Data.Buffer = nullptr;
        }
    }
    FPayloadServerLoadHint Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETDIRECTIVE -- id 0x2004e, registered at 06d9c055.
// Factory FUN_06d9cff0: operator new(0xb4) + ctor FUN_06d9d030. Vtable .rdata:06db509c =
// { 06d9af50, 06d90d10, 06d90f70, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETDIRECTIVE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETDIRECTIVE() : FPacketBase(0x2004eu) {
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9d044
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9d047
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06d9d04a
        RpcInitializeField(Data.Field_0x10, 0u);   // 06d9d04d
        RpcInitializeField(Data.Field_0x14, 0u);   // 06d9d050
        RpcInitializeField(Data.Field_0x18, 0xffffffffu);   // 06d9d053
        RpcInitializeField(Data.Field_0x1c, 0u);   // 06d9d05a
        RpcInitializeField(Data.Field_0x20, 0u);   // 06d9d05d
        RpcInitializeField(Data.Field_0x24, 0u);   // 06d9d060
        RpcInitializeField(Data.Field_0x28, 0u);   // 06d9d063
        RpcInitializeField(Data.Field_0x2c, 0u);   // 06d9d066
        RpcInitializeField(Data.Field_0x30.x, 0u);   // 06d9d069
        RpcInitializeField(Data.Field_0x30.y, 0u);   // 06d9d06c
        RpcInitializeField(Data.Field_0x30.z, 0u);   // 06d9d06f
        RpcInitializeField(Data.Field_0x3c, 0u);   // 06d9d072
        RpcInitializeField(Data.Field_0x40, 0x00000003u);   // 06d9d075
        RpcInitializeField(Data.Field_0x44.x, 0u);   // 06d9d07c
        RpcInitializeField(Data.Field_0x44.y, 0u);   // 06d9d07f
        RpcInitializeField(Data.Field_0x44.z, 0u);   // 06d9d082
        RpcInitializeField(Data.Field_0x50, 0u);   // 06d9d085
        RpcInitializeField(Data.Block_0x54.Field_0x00, 0u);   // 06d9d088
        RpcInitializeField(Data.Block_0x54.Field_0x04, 0u);   // 06d9d08b
        RpcInitializeField(Data.Block_0x54.Field_0x08, 0u);   // 06d9d08e
        RpcInitializeField(Data.Block_0x60.Field_0x00, 0u);   // 06d9d091
        RpcInitializeField(Data.Block_0x60.Field_0x04, 0u);   // 06d9d097
        RpcInitializeField(Data.Block_0x60.Field_0x08, 0u);   // 06d9d09d
        RpcInitializeField(Data.Block_0x6c.Field_0x00, 0u);   // 06d9d0a3
        RpcInitializeField(Data.Block_0x6c.Field_0x04, 0u);   // 06d9d0a9
        RpcInitializeField(Data.Block_0x6c.Field_0x08, 0u);   // 06d9d0af
        RpcInitializeField(Data.Block_0x78.Field_0x00, 0u);   // 06d9d0b5
        RpcInitializeField(Data.Block_0x78.Field_0x04, 0u);   // 06d9d0bb
        RpcInitializeField(Data.Block_0x78.Field_0x08, 0u);   // 06d9d0c1
        RpcInitializeField(Data.Field_0x84, 0u);   // 06d9d0c7
        RpcInitializeField(Data.Field_0x88, 0u);   // 06d9d0cd
        RpcInitializeField(Data.Field_0x8c, 0u);   // 06d9d0d3
        RpcInitializeField(Data.Field_0x8d, 0u);   // 06d9d0d9
        RpcInitializeField(Data.Field_0x8e, 0u);   // 06d9d0df
        RpcInitializeField(Data.Field_0x8f, 0u);   // 06d9d0e5
        RpcInitializeField(Data.Field_0x90, 0u);   // 06d9d0eb
    }
    FPayloadServerSetDirective Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CREATEGUIDED -- id 0x20037, registered at 06d9c06b.
// Factory FUN_06d9c960: operator new(0x58) + ctor FUN_06d9c9a0. Vtable .rdata:06db500c =
// { 06d9af50, 06da84e0, 06da8810, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CREATEGUIDED : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CREATEGUIDED() : FPacketBase(0x20037u) {
        RpcInitializeField(Data.Field_0x1c, 0u);   // 06d9c9b4
        RpcInitializeField(Data.Field_0x20, 0u);   // 06d9c9b7
        RpcInitializeField(Data.Field_0x24, 0u);   // 06d9c9ba
        RpcInitializeField(Data.Field_0x28, 0x3f800000u);   // 06d9c9bd
        RpcInitializeField(Data.Field_0x2c, 0u);   // 06d9c9c4
        RpcInitializeField(Data.Field_0x30, 0u);   // 06d9c9c7
        RpcInitializeField(Data.Field_0x34, 0u);   // 06d9c9ca
    }
    FPayloadServerCreateGuided Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_ITEMTRACTORED -- id 0x20038, registered at 06d9c081.
// Factory FUN_06d9c9e0: operator new(0x2c) + ctor FUN_06d9ca20. Vtable .rdata:06db501c =
// { 06d9af50, 06da8b50, 06da8cd0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_ITEMTRACTORED : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_ITEMTRACTORED() : FPacketBase(0x20038u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9ca34
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9ca37
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9ca3a
        RpcInitializeField(Data.Field_0x0a, 0u);   // 06d9ca3e
    }
    FPayloadServerItemTractored Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETREMOVEITEM -- id 0x2002f, registered at 06d9c097.
// Factory FUN_06d9c470: operator new(0x2c) + ctor FUN_06d9c4b0. Vtable .rdata:06db4fac =
// { 06d9c4e0, 06db0160, 06da6e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETREMOVEITEM : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETREMOVEITEM() : FPacketBase(0x2002fu) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9c4c4
        RpcInitializeField(Data.Field_0x04, 0xffffffffu);   // 06d9c4ca
        RpcInitializeField(Data.Field_0x08, 0xffffffffu);   // 06d9c4cd
    }
    // FUN_06da7fa0
    ~FPacket_FLPACKET_SERVER_SETREMOVEITEM() override {
        // Own vptr store, then straight into CDAPacket's dtor: nothing to free.
    }
    FPayloadServerSetRemoveItem Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETADDITEM -- id 0x2002e, registered at 06d9c0ad.
// Factory FUN_06d9c400: operator new(0x40) + ctor FUN_06d9c440. Vtable .rdata:06db3ee4 =
// { 06d96f70, 06d96f90, 06d97210, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETADDITEM : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETADDITEM() : FPacketBase(0x2002eu) {
        RpcInitializeField(Data.HardpointSize, 0u);   // 06d9c454
        RpcInitializeField(Data.bMission, 0u);   // 06d9c457
        RpcInitializeField(Data.Hardpoint, 0u);   // 06d9c45a
    }
    // FUN_06d96f40
    ~FPacket_FLPACKET_SERVER_SETADDITEM() override {
        if (Data.Hardpoint != nullptr) {   // 06d96f43..06d96f51
            ::operator delete(Data.Hardpoint);
        }
    }
    FPayloadServerSetAddItem Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETCASH -- id 0x20030, registered at 06d9c0c3.
// Factory FUN_06d9c390: operator new(0x24) + ctor FUN_06d9c3d0. Vtable .rdata:06db4f9c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETCASH : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETCASH() : FPacketBase(0x20030u) {
    }
    Credits Data{};
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_REQUESTSPACESCRIPT -- id 0x20032, registered at 06d9c0d9.
// Factory FUN_06d9dad0: operator new(0x3c) + ctor FUN_06d9db10. Vtable .rdata:06db3ff8 =
// { 06d986c0, 06d986e0, 06d98850, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_REQUESTSPACESCRIPT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_REQUESTSPACESCRIPT() : FPacketBase(0x20032u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9db25
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9db28
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06d9db2b
        RpcInitializeField(Data.Field_0x10, 0u);   // 06d9db2e
        RpcInitializeField(Data.Field_0x14, 0x00000001u);   // 06d9db31
        RpcInitializeField(Data.Name, 0u);   // 06d9db34
    }
    // FUN_06d98690
    ~FPacket_FLPACKET_SERVER_REQUESTSPACESCRIPT() override {
        if (Data.Name != nullptr) {   // 06d98693..06d986a1
            ::operator delete(Data.Name);
        }
    }
    FPayloadServerRequestSpaceScript Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETMISSIONOBJECTIVESTATE -- id 0x20033, registered at 06d9c0ef.
// Factory FUN_06d9d5f0: operator new(0x2c) + ctor FUN_06d9d630. Vtable .rdata:06db50fc =
// { 06d9af50, 06daaf90, 06dacea0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETMISSIONOBJECTIVESTATE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETMISSIONOBJECTIVESTATE() : FPacketBase(0x20033u) {
    }
    FPayloadServerSetMissionObjectiveState Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CFGINTERFACENOTIFICATION -- id 0x20047, registered at 06d9c105.
// Factory FUN_06d9d6d0: operator new(0x2c) + ctor FUN_06d9d710. Vtable .rdata:06db511c =
// { 06d9af50, 06dab200, 06dab350, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CFGINTERFACENOTIFICATION : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CFGINTERFACENOTIFICATION() : FPacketBase(0x20047u) {
    }
    FPayloadServerCfgInterfaceNotification Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_MARKOBJ -- id 0x20046, registered at 06d9c11b.
// Factory FUN_06d9d660: operator new(0x28) + ctor FUN_06d9d6a0. Vtable .rdata:06db510c =
// { 06d9af50, 06dab0e0, 06daf230, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_MARKOBJ : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_MARKOBJ() : FPacketBase(0x20046u) {
    }
    FPayloadServerDwordByte Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETMISSIONOBJECTIVES -- id 0x20035, registered at 06d9c131.
// Factory FUN_06d9da00: operator new(0x48) + ctor FUN_06d9da40. Vtable .rdata:06db3c90 =
// { 06d8fbf0, 06d8fc90, 06d8ffd0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETMISSIONOBJECTIVES : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETMISSIONOBJECTIVES() : FPacketBase(0x20035u) {
        RpcInitializeField(Data.TextASize, 0u);   // 06d9da7f
        RpcInitializeField(Data.TextABuffer, 0u);   // 06d9da82
        RpcInitializeField(Data.TextBSize, 0u);   // 06d9da85
        RpcInitializeField(Data.TextBBuffer, 0u);   // 06d9da88
        RpcInitializeField(Data.Count, 0u);   // 06d9da8f
        RpcBuildListSentinel(Data.Objectives);   // 06d9daad operator new(0xc), Head
    }
    // FUN_06d8fb00
    ~FPacket_FLPACKET_SERVER_SETMISSIONOBJECTIVES() override {
        // 06d8fb28..06d8fb65: every record, then its text block before the record itself.
        auto* Sentinel = Data.Objectives.Head;
        for (auto* Node = Sentinel->Next; Node != Sentinel; Node = Node->Next) {
            auto* Record = Node->Value;
            if (Record != nullptr) {                                   // 06d8fb43
                void* Text = Record->TextBuffer;
                if (Text != nullptr) {
                    ::operator delete(Text);                           // 06d8fb4f
                }
                ::operator delete(Record);                             // 06d8fb58
            }
        }
        RpcDestroyEmbeddedList(Data.Objectives);   // 06d8fb67..06d8fb97, FUN_06d901f0
        if (Data.TextBBuffer != nullptr) {   // 06d8fb9a..06d8fba6
            ::operator delete(Data.TextBBuffer);
        }
        if (Data.TextABuffer != nullptr) {   // 06d8fbae..06d8fbb6
            ::operator delete(Data.TextABuffer);
        }
    }
    FPayloadServerSetMissionObjectives Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_REPLACEMISSIONOBJECTIVE -- id 0x20034, registered at 06d9c147.
// Factory FUN_06d9d740: operator new(0x30) + ctor FUN_06d9d780. Vtable .rdata:06db512c =
// { 06d9d7b0, 06dab4b0, 06dab630, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_REPLACEMISSIONOBJECTIVE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_REPLACEMISSIONOBJECTIVE() : FPacketBase(0x20034u) {
        RpcInitializeField(Data.TextSize, 0u);   // 06d9d794
        RpcInitializeField(Data.TextBuffer, 0u);   // 06d9d797
    }
    // FUN_06d9d7d0
    ~FPacket_FLPACKET_SERVER_REPLACEMISSIONOBJECTIVE() override {
        if (Data.TextBuffer != nullptr) {   // 06d9d7d3..06d9d7db
            ::operator delete(Data.TextBuffer);
        }
    }
    FPayloadServerReplaceMissionObjective Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SET_STORY_CUE -- id 0x20043, registered at 06d9c15d.
// Factory FUN_06d9d7f0: operator new(0x24) + ctor FUN_06d9d830. Vtable .rdata:06db513c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SET_STORY_CUE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SET_STORY_CUE() : FPacketBase(0x20043u) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SET_CAMERA -- id 0x2004b, registered at 06d9c173.
// Factory FUN_06d9d860: operator new(0x44) + ctor FUN_06d9d8a0. Vtable .rdata:06db514c =
// { 06d9af50, 06dab780, 06dab960, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SET_CAMERA : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SET_CAMERA() : FPacketBase(0x2004bu) {
        RpcInitializeField(Data.Position.x, 0u);   // 06d9d8b4
        RpcInitializeField(Data.Position.y, 0u);   // 06d9d8b7
        RpcInitializeField(Data.Position.z, 0u);   // 06d9d8ba
        RpcInitializeField(Data.Orient.w, 0x3f800000u);   // 06d9d8bd
        RpcInitializeField(Data.Orient.x, 0u);   // 06d9d8c4
        RpcInitializeField(Data.Orient.y, 0u);   // 06d9d8c7
        RpcInitializeField(Data.Orient.z, 0u);   // 06d9d8ca
    }
    FPayloadServerSetCamera Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_REVERT_CAMERA -- id 0x2004c, registered at 06d9c189.
// Factory FUN_06d9d8e0: operator new(0x20) + ctor FUN_06d9d920. Vtable .rdata:06db515c =
// { 06d9af50, 06dae0d0, 06dabad0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_REVERT_CAMERA : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_REVERT_CAMERA() : FPacketBase(0x2004cu) {
    }
};


// FLPACKET_SERVER_SET_MISSION_MESSAGE -- id 0x20045, registered at 06d9c19f.
// Factory FUN_06d9d950: operator new(0x2c) + ctor FUN_06d9d990. Vtable .rdata:06db516c =
// { 06d9d9c0, 06dabbb0, 06dabd00, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SET_MISSION_MESSAGE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SET_MISSION_MESSAGE() : FPacketBase(0x20045u) {
        RpcInitializeField(Data.TextSize, 0u);   // 06d9d9a4
        RpcInitializeField(Data.TextBuffer, 0u);   // 06d9d9a7
    }
    // FUN_06d9d9e0
    ~FPacket_FLPACKET_SERVER_SET_MISSION_MESSAGE() override {
        if (Data.TextBuffer != nullptr) {   // 06d9d9e3..06d9d9eb
            ::operator delete(Data.TextBuffer);
        }
    }
    FPayloadServerSetMissionMessage Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_REPAIROBJECT -- id 0x2003c, registered at 06d9c1b5.
// Factory FUN_06d9e3a0: operator new(0x2c) + ctor FUN_06d9e3e0. Vtable .rdata:06db524c =
// { 06d9af50, 06db0160, 06da6e40, 06dac2b0 }.
class FPacket_FLPACKET_SERVER_REPAIROBJECT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_REPAIROBJECT() : FPacketBase(0x2003cu) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9e3f4
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9e3f7
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9e3fa
    }
    void Dump(std::ostream& Out) const override {   // 06dac2b0
        RpcDumpServerRepairObject(*this, Out);
    }
    FPayloadServerRepairObject Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETNUMKILLS -- id 0x2003e, registered at 06d9c1cb.
// Factory FUN_06d9e410: operator new(0x24) + ctor FUN_06d9e450. Vtable .rdata:06db525c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETNUMKILLS : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETNUMKILLS() : FPacketBase(0x2003eu) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETMISSIONSUCCESSES -- id 0x2003f, registered at 06d9c1e1.
// Factory FUN_06d9e480: operator new(0x24) + ctor FUN_06d9e4c0. Vtable .rdata:06db526c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETMISSIONSUCCESSES : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETMISSIONSUCCESSES() : FPacketBase(0x2003fu) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETMISSIONFAILURES -- id 0x20040, registered at 06d9c1f7.
// Factory FUN_06d9e4f0: operator new(0x24) + ctor FUN_06d9e530. Vtable .rdata:06db527c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETMISSIONFAILURES : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETMISSIONFAILURES() : FPacketBase(0x20040u) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_BURNFUSE -- id 0x20041, registered at 06d9c20d.
// Factory FUN_06d9e560: operator new(0x3c) + ctor FUN_06d9e5a0. Vtable .rdata:06db528c =
// { 06d9af50, 06dac3c0, 06dac5c0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_BURNFUSE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_BURNFUSE() : FPacketBase(0x20041u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9e5bd
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9e5c0
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9e5c3
        RpcInitializeField(Data.Field_0x0c, SUBOBJ_ID_NONE);   // 06d9e5cf COMMON.DLL SUBOBJ_ID_NONE
        RpcInitializeField(Data.Field_0x10, 0u);   // 06d9e5d3
        RpcInitializeField(Data.Field_0x14, 0xbf800000u);   // 06d9e5d6
        RpcInitializeField(Data.Field_0x18, 0u);   // 06d9e5dd
    }
    FPayloadServerBurnFuse Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CREATESOLAR -- id 0x20042, registered at 06d9c223.
// Factory FUN_06d9e5f0: operator new(0xb8) + ctor FUN_06d9e630. Vtable .rdata:06db529c =
// { 06d9e720, 06dac7c0, 06daca80, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CREATESOLAR : public FRpcCreateObjectPacket {
public:
    // FUN_06d9e630. Data.Common is built first, by FRpcCreateObjectWire's constructors
    // (06d9e66b..06d9e6c8: the head -- 06d9e67b..06d9e68a is FUN_06d9cda0 inlined -- then
    // COMMON.DLL's list ctor at +0x74 and DamageList ctor at +0x80); the body is the tail,
    // 06d9e6d2..06d9e6f0. +0x9e/+0x9f and Affiliation / Attitude (+0xb0 / +0xb4) are not
    // stored by retail's constructor and are not stored here.
    FPacket_FLPACKET_SERVER_CREATESOLAR() : FRpcCreateObjectPacket(0x20042u) {
        Data.NameASize = 0;               // 06d9e6d2  +0xa0
        Data.NameABuffer = nullptr;       // 06d9e6d8  +0xa4
        Data.NameBSize = 0;               // 06d9e6de  +0xa8
        Data.NameBBuffer = nullptr;       // 06d9e6e4  +0xac
        Data.Field_0x7c = 0;              // 06d9e6ea  byte +0x9c
        Data.Field_0x7d = 0;              // 06d9e6f0  byte +0x9d
    }
    // FUN_06d9e740
    ~FPacket_FLPACKET_SERVER_CREATESOLAR() override {
        if (Data.NameBBuffer != nullptr) {                     // 06d9e75c..06d9e76f (+0xac)
            ::operator delete(Data.NameBBuffer);
        }
        if (Data.NameABuffer != nullptr) {                     // 06d9e777..06d9e782 (+0xa4)
            ::operator delete(Data.NameABuffer);
        }
        // 06d9e78a stores the abstract base vptr 06db3fb4; Data.Common's destructor
        // (06d9e791..06d9e83c) and ~FPacketBase follow.
    }
    FPayloadServerCreateSolar Data;   // +0x20; retail's class is operator new(0xb8)
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETCOLLISIONGROUPS -- id 0x20048, registered at 06d9c239.
// Factory FUN_06d9e870: operator new(0x2c) + ctor FUN_06d9e8b0. Vtable .rdata:06db52ac =
// { 06da1130, 06dacca0, 06dacd70, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETCOLLISIONGROUPS : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETCOLLISIONGROUPS() : FPacketBase(0x20048u) {
        RpcBuildListSentinel(Data);   // 06d9e909 operator new(0x10), Head
    }
    // FUN_06d9e930
    ~FPacket_FLPACKET_SERVER_SETCOLLISIONGROUPS() override {
        // 06d9e935..06d9e978 (one body, shared with the other collision-group class):
        // the list at +0x20 (Head +0x24, Size +0x28).
        RpcDestroyEmbeddedList(Data);
    }
    FRpcCollisionGroupList Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETHULLSTATUS -- id 0x20049, registered at 06d9c24f.
// Factory FUN_06d9e990: operator new(0x24) + ctor FUN_06d9e9d0. Vtable .rdata:06db52bc =
// { 06d9af50, 06db1cd0, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETHULLSTATUS : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETHULLSTATUS() : FPacketBase(0x20049u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9e9e4
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SETGUIDEDTARGET -- id 0x2004a, registered at 06d9c265.
// Factory FUN_06d9ea00: operator new(0x2c) + ctor FUN_06d9ea40. Vtable .rdata:06db52cc =
// { 06d9af50, 06daaf90, 06dacea0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SETGUIDEDTARGET : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SETGUIDEDTARGET() : FPacketBase(0x2004au) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9ea54
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9ea57
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9ea5a
    }
    FPayloadServerSetGuidedTarget Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SENDCOMM -- id 0x2004f, registered at 06d9c27b.
// Factory FUN_06d9ea70: operator new(0x78) + ctor FUN_06d9eab0. Vtable .rdata:06db52dc =
// { 06d9eaf0, 06dad000, 06dad320, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SENDCOMM : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SENDCOMM() : FPacketBase(0x2004fu) {
        RpcInitializeField(Data.Body.Field_0x00, 0u);   // 06d9eac5
        RpcInitializeField(Data.Body.Field_0x04, 0u);   // 06d9eac8
        RpcInitializeField(Data.Body.Field_0x08, 0u);   // 06d9eacb
        RpcInitializeField(Data.Body.Field_0x0c, 0u);   // 06d9eace
        RpcInitializeField(Data.Body.Count, 0u);   // 06d9ead1
        RpcInitializeField(Data.Buffer, 0u);   // 06d9eae1
        RpcInitializeField(Data.Field_0x54, 0x00000001u);   // 06d9eae4
    }
    // FUN_06d9eb10
    ~FPacket_FLPACKET_SERVER_SENDCOMM() override {
        if (Data.Buffer != nullptr) {   // 06d9eb13..06d9eb21
            ::operator delete(Data.Buffer);
        }
        Data.Buffer = nullptr;           // 06d9eb29, unconditional
    }
    FPayloadServerSendComm Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_USE_ITEM -- id 0x20051, registered at 06d9c291.
// Factory FUN_06d9eb40: operator new(0x28) + ctor FUN_06d9eb80. Vtable .rdata:06db52ec =
// { 06d9af50, 06db19b0, 06dad690, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_USE_ITEM : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_USE_ITEM() : FPacketBase(0x20051u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9eb94
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9eb97
        RpcInitializeField(Data.Field_0x06, 0u);   // 06d9eb9b
    }
    FPayloadServerUseItem Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SCANNOTIFY -- id 0x20039, registered at 06d9c2a7.
// Factory FUN_06d9ebb0: operator new(0x28) + ctor FUN_06d9ebf0. Vtable .rdata:06db52fc =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SCANNOTIFY : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SCANNOTIFY() : FPacketBase(0x20039u) {
    }
    FPayloadServerDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_PLAYERLIST -- id 0x20052, registered at 06d9c2bd.
// Factory FUN_06d9ec20: operator new(0x30) + ctor FUN_06d9ec60. Vtable .rdata:06db4038 =
// { 06d99930, 06d99990, 06d99b60, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_PLAYERLIST : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_PLAYERLIST() : FPacketBase(0x20052u) {
        RpcInitializeField(Data.Kind, 0x00000003u);   // 06d9ec81
        RpcInitializeField(Data.Name, 0u);   // 06d9ec88
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9ec8b
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06d9ec8e
    }
    // FUN_06d99900
    ~FPacket_FLPACKET_SERVER_PLAYERLIST() override {
        Data.Field_0x08 = 0;          // 06d9990e, before the test
        if (Data.Name != nullptr) {   // 06d99903..06d99915
            ::free(Data.Name);          // 06d99918 MSVCRT free, not delete
            Data.Name = nullptr;        // 06d99921
        }
    }
    FPayloadServerPlayerList Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_REMOTEOBJECTCARGOUPDATE -- id 0x2003d, registered at 06d9c2d3.
// Factory FUN_06d9eca0: operator new(0x2c) + ctor FUN_06d9ece0. Vtable .rdata:06db3c70 =
// { 06d8f820, 06d8f840, 06d8f970, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_REMOTEOBJECTCARGOUPDATE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_REMOTEOBJECTCARGOUPDATE() : FPacketBase(0x2003du) {
        RpcInitializeField(Data.EquipHandle, 0u);   // 06d9ecf4
        RpcInitializeField(Data.Field_0x04, 0u);   // 06d9ecf7
        RpcInitializeField(Data.Field_0x08, 0u);   // 06d9ecfa
    }
    // FUN_06d8f810
    ~FPacket_FLPACKET_SERVER_REMOTEOBJECTCARGOUPDATE() override {
        if (Data.EquipHandle != nullptr) { RpcEquipHandleDestroy(Data.EquipHandle); ::operator delete(Data.EquipHandle); }
    }
    FPayloadServerRemoteObjectCargoUpdate Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_MISCOBJUPDATE -- id 0x20054, registered at 06d9c2e9.
// Factory FUN_06d9ed80: operator new(0x6c) + ctor FUN_06d9edc0. Vtable .rdata:06db4018 =
// { 06d98aa0, 06d98d30, 06d990d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_MISCOBJUPDATE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_MISCOBJUPDATE() : FPacketBase(0x20054u) {
        Data.Field_0x08 = 0;   // 06d9ee02
        Data.Field_0x14 = 0;   // 06d9ee05
        Data.Flags = 0;   // 06d9ee08
        Data.Field_0x04 = 0;   // 06d9ee0c
        Data.Field_0x18 = 0;   // 06d9ee0f
        Data.Field_0x1c = 0;   // 06d9ee12
        Data.Field_0x30 = 0;   // 06d9ee15
        Data.Field_0x34 = 0xffffffffu;   // 06d9ee18
        Data.Field_0x0c = 0;   // 06d9ee1f
        Data.Field_0x10 = 0;   // 06d9ee23
        Data.Field_0x48 = 0;   // 06d9ee26
    }
    // FUN_06d98a30
    ~FPacket_FLPACKET_SERVER_MISCOBJUPDATE() override {
        // 06d98a3a..06d98a4b frees the vector at +0x5c first, 06d98a4e..06d98a8d then the
        // string at +0x44. Both are real std members here (see the class), destroyed in
        // reverse declaration order: Ids, then Text -- the same order.
    }
    FPayloadServerMiscObjUpdate Data;   // +0x20
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_FORMATION_UPDATE -- id 0x20053, registered at 06d9c2ff.
// Factory FUN_06d9ed10: operator new(0x30) + ctor FUN_06d9ed50. Vtable .rdata:06db530c =
// { 06d9af50, 06db14f0, 06dad820, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_FORMATION_UPDATE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_FORMATION_UPDATE() : FPacketBase(0x20053u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9ed64
        RpcInitializeField(Data.Offset.x, 0u);   // 06d9ed67
        RpcInitializeField(Data.Offset.y, 0u);   // 06d9ed6a
        RpcInitializeField(Data.Offset.z, 0u);   // 06d9ed6d
    }
    FPayloadServerFormationUpdate Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_OBJECTCARGOUPDATE -- id 0x20055, registered at 06d9c315.
// Factory FUN_06d9ee30: operator new(0x34) + ctor FUN_06d9ee70. Vtable .rdata:06db531c =
// { 06d9eeb0, 06dad9b0, 06dadb80, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_OBJECTCARGOUPDATE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_OBJECTCARGOUPDATE() : FPacketBase(0x20055u) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06d9ee85
        RpcInitializeField(Data.ArchId, 0u);   // 06d9ee88
        RpcInitializeField(Data.EquipId, 0u);   // 06d9ee8b
        RpcInitializeField(Data.Count, 0x00000001u);   // 06d9ee8f
        RpcInitializeField(Data.Status, 0x3f800000u);   // 06d9ee93
        RpcInitializeField(Data.bMission, 0u);   // 06d9ee9a
    }
    // FUN_06dad9a0
    ~FPacket_FLPACKET_SERVER_OBJECTCARGOUPDATE() override {
        // Own vptr store, then straight into CDAPacket's dtor: nothing to free.
    }
    FPayloadServerObjectCargoUpdate Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SENDNNMESSAGE -- id 0x20056, registered at 06d9c32b.
// Factory FUN_06d9eed0: operator new(0x24) + ctor FUN_06d9ef10. Vtable .rdata:06db532c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SENDNNMESSAGE : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SENDNNMESSAGE() : FPacketBase(0x20056u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06d9ef24
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_SET_MUSIC -- id 0x20057, registered at 06d9c341.
// Factory FUN_06d9ef40: operator new(0x38) + ctor FUN_06d9ef80. Vtable .rdata:06db533c =
// { 06d9af50, 06dadd60, 06dadf30, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_SET_MUSIC : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_SET_MUSIC() : FPacketBase(0x20057u) {
    }
    FPayloadServerSetMusic Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_SERVER_CANCEL_MUSIC -- id 0x20058, registered at 06d9c357.
// Factory FUN_06d9efb0: operator new(0x20) + ctor FUN_06d9eff0. Vtable .rdata:06db534c =
// { 06d9af50, 06dae0d0, 06dabad0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_CANCEL_MUSIC : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_CANCEL_MUSIC() : FPacketBase(0x20058u) {
    }
};


// FLPACKET_SERVER_PLAY_SOUND_EFFECT -- id 0x20059, registered at 06d9c36d.
// Factory FUN_06d9f020: operator new(0x24) + ctor FUN_06d9f060. Vtable .rdata:06db535c =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_SERVER_PLAY_SOUND_EFFECT : public FPacketBase {
public:
    FPacket_FLPACKET_SERVER_PLAY_SOUND_EFFECT() : FPacketBase(0x20059u) {
    }
    FPayloadServerDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// ===========================================================================
// Channel 3 -- the classes registered by FUN_06d9f100, in its registration order.
// ===========================================================================

// FLPACKET_CLIENT_REQCHANGECASH -- id 0x3001c, registered at 06d9f10d.
// Factory FUN_06d9f640: operator new(0x24) + ctor FUN_06da0570. Vtable .rdata:06db5af4 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQCHANGECASH : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQCHANGECASH() : FPacketBase(0x3001cu) {
    }
    Credits Data{};
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQSETCASH -- id 0x3001b, registered at 06d9f123.
// Factory FUN_06d9f840: operator new(0x24) + ctor FUN_06da05a0. Vtable .rdata:06db5b04 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQSETCASH : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQSETCASH() : FPacketBase(0x3001bu) {
    }
    Credits Data{};
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQREMOVEITEM -- id 0x30019, registered at 06d9f139.
// Factory FUN_06d9f880: operator new(0x28) + ctor FUN_06da05d0. Vtable .rdata:06db5b14 =
// { 06da0600, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQREMOVEITEM : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQREMOVEITEM() : FPacketBase(0x30019u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da05e4
        RpcInitializeField(Data.Field_0x04, 0xffffffffu);   // 06da05e7
    }
    // FUN_06dae240
    ~FPacket_FLPACKET_CLIENT_REQREMOVEITEM() override {
        // Own vptr store, then straight into CDAPacket's dtor: nothing to free.
    }
    FPayloadClientDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQMODIFYITEM -- id 0x3001a, registered at 06d9f14f.
// Factory FUN_06d9f900: operator new(0x38) + ctor FUN_06da0660. Vtable .rdata:06db4070 =
// { 06d9a200, 06d9a220, 06d9a410, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQMODIFYITEM : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQMODIFYITEM() : FPacketBase(0x3001au) {
        RpcInitializeField(Data.Count, 0u);   // 06da0674
        RpcInitializeField(Data.HardpointSize, 0u);   // 06da0677
        RpcInitializeField(Data.EquipId, 0u);   // 06da067a
        RpcInitializeField(Data.Health, 0u);   // 06da067d
        RpcInitializeField(Data.bMounted, 0u);   // 06da0680
        RpcInitializeField(Data.Hardpoint, 0u);   // 06da0683
    }
    // FUN_06d9a1d0
    ~FPacket_FLPACKET_CLIENT_REQMODIFYITEM() override {
        if (Data.Hardpoint != nullptr) {   // 06d9a1d3..06d9a1e1
            ::operator delete(Data.Hardpoint);
        }
    }
    FPayloadClientReqModifyItem Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQCARGO -- id 0x30017, registered at 06d9f165.
// Factory FUN_06d9f940: operator new(0x24) + ctor FUN_06da06a0. Vtable .rdata:06db3dfc =
// { 06d95d00, 06d916a0, 06d95bf0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQCARGO : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQCARGO() : FPacketBase(0x30017u) {
        RpcInitializeField(Data, 0u);   // 06da06b4
    }
    // FUN_06d95cf0
    ~FPacket_FLPACKET_CLIENT_REQCARGO() override {
        if (Data != nullptr) { RpcEquipHandleDestroy(Data); ::operator delete(Data); }
    }
    FRpcEquipWireHandle* Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQADDITEM -- id 0x30018, registered at 06d9f17b.
// Factory FUN_06d9f8c0: operator new(0x38) + ctor FUN_06da0620. Vtable .rdata:06db4054 =
// { 06d99d70, 06d99d90, 06d99f80, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQADDITEM : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQADDITEM() : FPacketBase(0x30018u) {
        RpcInitializeField(Data.ArchId, 0u);   // 06da0634
        RpcInitializeField(Data.Count, 0u);   // 06da0637
        RpcInitializeField(Data.HardpointSize, 0u);   // 06da063a
        RpcInitializeField(Data.Health, 0u);   // 06da063d
        RpcInitializeField(Data.bMounted, 0u);   // 06da0640
        RpcInitializeField(Data.Hardpoint, 0u);   // 06da0643
    }
    // FUN_06d99d40
    ~FPacket_FLPACKET_CLIENT_REQADDITEM() override {
        if (Data.Hardpoint != nullptr) {   // 06d99d43..06d99d51
            ::operator delete(Data.Hardpoint);
        }
    }
    FPayloadClientReqAddItem Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQSHIPARCH -- id 0x30015, registered at 06d9f191.
// Factory FUN_06d9f9c0: operator new(0x24) + ctor FUN_06da0730. Vtable .rdata:06db5b34 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQSHIPARCH : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQSHIPARCH() : FPacketBase(0x30015u) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQEQUIPMENT -- id 0x30016, registered at 06d9f1a7.
// Factory FUN_06d9f980: operator new(0x24) + ctor FUN_06da0700. Vtable .rdata:06db3de0 =
// { 06d95bd0, 06d916a0, 06d95bf0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQEQUIPMENT : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQEQUIPMENT() : FPacketBase(0x30016u) {
        RpcInitializeField(Data, 0u);   // 06da0714
    }
    // FUN_06d95bc0
    ~FPacket_FLPACKET_CLIENT_REQEQUIPMENT() override {
        if (Data != nullptr) { RpcEquipHandleDestroy(Data); ::operator delete(Data); }
    }
    FRpcEquipWireHandle* Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_MUNCOLLISION -- id 0x30003, registered at 06d9f1bd.
// Factory FUN_06d9fbc0: operator new(0x3c) + ctor FUN_06da0790. Vtable .rdata:06db5b54 =
// { 06d9af50, 06dae280, 06dae430, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_MUNCOLLISION : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_MUNCOLLISION() : FPacketBase(0x30003u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da07ad
        RpcInitializeField(Data.Field_0x04, 0u);   // 06da07b0
        RpcInitializeField(Data.ObjectId, 0u);   // 06da07b3
        RpcInitializeField(Data.Field_0x0c, SUBOBJ_ID_NONE);   // 06da07bf COMMON.DLL SUBOBJ_ID_NONE
        RpcInitializeField(Data.Field_0x10, 0u);   // 06da07c3
        RpcInitializeField(Data.Field_0x14, 0u);   // 06da07c6
        RpcInitializeField(Data.Field_0x18, 0u);   // 06da07c9
    }
    FPayloadClientMunCollision Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_BADLANDSOBJCOLLISION -- id 0x3003d, registered at 06d9f1d3.
// Factory FUN_06d9fc00: operator new(0x2c) + ctor FUN_06da07e0. Vtable .rdata:06db5b64 =
// { 06d9af50, 06dae620, 06da78d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_BADLANDSOBJCOLLISION : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_BADLANDSOBJCOLLISION() : FPacketBase(0x3003du) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06da07f4
        RpcInitializeField(Data.Field_0x04, 0u);   // 06da07f7
        RpcInitializeField(Data.Field_0x08, 0u);   // 06da07fb
    }
    FPayloadClientBadLandsObjCollision Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_OBJCOLLISION -- id 0x3000c, registered at 06d9f1e9.
// Factory FUN_06d9fc40: operator new(0x34) + ctor FUN_06da0810. Vtable .rdata:06db5b74 =
// { 06d9af50, 06dae770, 06dae910, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_OBJCOLLISION : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_OBJCOLLISION() : FPacketBase(0x3000cu) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06da0824
        RpcInitializeField(Data.SubObjId, 0u);   // 06da0827
        RpcInitializeField(Data.TargetObjectId, 0u);   // 06da082b
        RpcInitializeField(Data.TargetSubObjId, 0u);   // 06da082e
        RpcInitializeField(Data.Field_0x10, 0u);   // 06da0832
    }
    FPayloadClientObjCollision Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUEST_EVENT -- id 0x30031, registered at 06d9f1ff.
// Factory FUN_06d9fc80: operator new(0x34) + ctor FUN_06da1050. Vtable .rdata:06db5dd4 =
// { 06d9af50, 06daa240, 06daa3e0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUEST_EVENT : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUEST_EVENT() : FPacketBase(0x30031u) {
    }
    FPayloadClientRequestEvent Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUEST_CANCEL -- id 0x30032, registered at 06d9f215.
// Factory FUN_06d9fcc0: operator new(0x30) + ctor FUN_06da1080. Vtable .rdata:06db5de4 =
// { 06d9af50, 06daa560, 06daa6d0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUEST_CANCEL : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUEST_CANCEL() : FPacketBase(0x30032u) {
    }
    FPayloadClientRequestCancel Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_CARGOSCAN -- id 0x3002b, registered at 06d9f22b.
// Factory FUN_06d9fd00: operator new(0x28) + ctor FUN_06da06d0. Vtable .rdata:06db5b24 =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_CARGOSCAN : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_CARGOSCAN() : FPacketBase(0x3002bu) {
    }
    FPayloadClientDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUESTLAUNCH -- id 0x30004, registered at 06d9f241.
// Factory FUN_06d9ffc0: operator new(0x24) + ctor FUN_06da0a30. Vtable .rdata:06db5c14 =
// { 06d9af50, 06db0310, 06db03f0, 06daf370 }.
class FPacket_FLPACKET_CLIENT_REQUESTLAUNCH : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUESTLAUNCH() : FPacketBase(0x30004u) {
    }
    void Dump(std::ostream& Out) const override {   // 06daf370
        RpcDumpClientRequestLaunch(*this, Out);
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUESTCHARINFO -- id 0x30005, registered at 06d9f257.
// Factory FUN_06da0040: operator new(0x20) + ctor FUN_06da0af0. Vtable .rdata:06db5c44 =
// { 06d9af50, 06da13d0, 06da1470, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUESTCHARINFO : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUESTCHARINFO() : FPacketBase(0x30005u) {
    }
};


// FLPACKET_CLIENT_SKIP_AUTOSAVE -- id 0x30042, registered at 06d9f26d.
// Factory FUN_06da0080: operator new(0x20) + ctor FUN_06da0b20. Vtable .rdata:06db5c54 =
// { 06d9af50, 06da13d0, 06da1470, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_SKIP_AUTOSAVE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_SKIP_AUTOSAVE() : FPacketBase(0x30042u) {
    }
};


// FLPACKET_CLIENT_SELECTCHARACTER -- id 0x30006, registered at 06d9f283.
// Factory FUN_06da00c0: operator new(0x220) + ctor FUN_06da0be0. Vtable .rdata:06db5c94 =
// { 06d9af50, 06daf830, 06daf970, 06dafab0 }.
class FPacket_FLPACKET_CLIENT_SELECTCHARACTER : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_SELECTCHARACTER() : FPacketBase(0x30006u) {
        RpcInitializeField(Data.Buffer[0], 0u);   // 06da0bf4
    }
    void Dump(std::ostream& Out) const override {   // 06dafab0
        RpcDumpWireCharacterIdDump(*this, Out);
    }
    CHARACTER_ID Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_COMMCOMPLETE -- id 0x30037, registered at 06d9f299.
// Factory FUN_06da0100: operator new(0x30) + ctor FUN_06da0a90. Vtable .rdata:06db5c24 =
// { 06d9af50, 06daffc0, 06d9ab00, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_COMMCOMPLETE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_COMMCOMPLETE() : FPacketBase(0x30037u) {
    }
    FPayloadClientDwordQuad Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUESTNEWCHARINFO -- id 0x30038, registered at 06d9f2af.
// Factory FUN_06da0140: operator new(0x20) + ctor FUN_06da0b50. Vtable .rdata:06db5c64 =
// { 06d9af50, 06da13d0, 06da1470, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUESTNEWCHARINFO : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUESTNEWCHARINFO() : FPacketBase(0x30038u) {
    }
};


// FLPACKET_CLIENT_CREATENEWCHAR -- id 0x30039, registered at 06d9f2c5.
// Factory FUN_06da0180: operator new(0xb0) + ctor FUN_06da0b80. Vtable .rdata:06db5c74 =
// { 06d9af50, 06daf410, 06daf5b0, 06daf760 }.
class FPacket_FLPACKET_CLIENT_CREATENEWCHAR : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_CREATENEWCHAR() : FPacketBase(0x30039u) {
    }
    void Dump(std::ostream& Out) const override {   // 06daf760
        RpcDumpClientCreateNewChar(*this, Out);
    }
    FPayloadClientCreateNewChar Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_DESTROYCHAR -- id 0x3003a, registered at 06d9f2db.
// Factory FUN_06da01c0: operator new(0x220) + ctor FUN_06da0bb0. Vtable .rdata:06db5c84 =
// { 06d9af50, 06daf830, 06daf970, 06dafab0 }.
class FPacket_FLPACKET_CLIENT_DESTROYCHAR : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DESTROYCHAR() : FPacketBase(0x3003au) {
        RpcInitializeField(Data.Buffer[0], 0u);   // 06da0bc4
    }
    void Dump(std::ostream& Out) const override {   // 06dafab0
        RpcDumpWireCharacterIdDump(*this, Out);
    }
    CHARACTER_ID Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_LOGIN -- id 0x30001, registered at 06d9f2f1.
// Factory FUN_06da0200: operator new(0x424) + ctor FUN_06da0c10. Vtable .rdata:06db5ca4 =
// { 06d9af50, 06dafb10, 06dafd40, 06daff50 }.
class FPacket_FLPACKET_CLIENT_LOGIN : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_LOGIN() : FPacketBase(0x30001u) {
    }
    void Dump(std::ostream& Out) const override {   // 06daff50
        RpcDumpClientLogin(*this, Out);
    }
    FPayloadClientLogin Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_ENTERBASE -- id 0x30007, registered at 06d9f307.
// Factory FUN_06d9fec0: operator new(0x24) + ctor FUN_06da0970. Vtable .rdata:06db5bd4 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_ENTERBASE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_ENTERBASE() : FPacketBase(0x30007u) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUESTBASEINFO -- id 0x30008, registered at 06d9f31d.
// Factory FUN_06d9ff40: operator new(0x28) + ctor FUN_06da09d0. Vtable .rdata:06db5bf4 =
// { 06d9af50, 06dab0e0, 06daf230, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUESTBASEINFO : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUESTBASEINFO() : FPacketBase(0x30008u) {
    }
    FPayloadClientInfoRequest Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUESTLOCATIONINFO -- id 0x30009, registered at 06d9f333.
// Factory FUN_06d9ff80: operator new(0x28) + ctor FUN_06da0a00. Vtable .rdata:06db5c04 =
// { 06d9af50, 06dab0e0, 06daf230, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUESTLOCATIONINFO : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUESTLOCATIONINFO() : FPacketBase(0x30009u) {
    }
    FPayloadClientInfoRequest Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_GFREQUESTSHIPINFO -- id 0x3000a, registered at 06d9f349.
// Factory FUN_06da0240: operator new(0x20) + ctor FUN_06da0c40. Vtable .rdata:06db5cb4 =
// { 06d9af50, 06da13d0, 06da1470, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_GFREQUESTSHIPINFO : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_GFREQUESTSHIPINFO() : FPacketBase(0x3000au) {
    }
};


// FLPACKET_CLIENT_SYSTEM_SWITCH_OUT_COMPLETE -- id 0x3000b, registered at 06d9f35f.
// Factory FUN_06d9fd80: operator new(0x24) + ctor FUN_06da0880. Vtable .rdata:06db5b94 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_SYSTEM_SWITCH_OUT_COMPLETE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_SYSTEM_SWITCH_OUT_COMPLETE() : FPacketBase(0x3000bu) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_EXITBASE -- id 0x3000d, registered at 06d9f375.
// Factory FUN_06d9ff00: operator new(0x24) + ctor FUN_06da09a0. Vtable .rdata:06db5be4 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_EXITBASE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_EXITBASE() : FPacketBase(0x3000du) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_ENTERLOCATION -- id 0x3000e, registered at 06d9f38b.
// Factory FUN_06d9fe40: operator new(0x24) + ctor FUN_06da0910. Vtable .rdata:06db5bb4 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_ENTERLOCATION : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_ENTERLOCATION() : FPacketBase(0x3000eu) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_EXITLOCATION -- id 0x3000f, registered at 06d9f3a1.
// Factory FUN_06d9fe80: operator new(0x24) + ctor FUN_06da0940. Vtable .rdata:06db5bc4 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_EXITLOCATION : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_EXITLOCATION() : FPacketBase(0x3000fu) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUESTCREATESHIP -- id 0x30010, registered at 06d9f3b7.
// Factory FUN_06d9fa00: operator new(0x20) + ctor FUN_06da0760. Vtable .rdata:06db5b44 =
// { 06d9af50, 06da13d0, 06da1470, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUESTCREATESHIP : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUESTCREATESHIP() : FPacketBase(0x30010u) {
    }
};


// FLPACKET_CLIENT_INTERFACEITEMUSED -- id 0x30035, registered at 06d9f3cd.
// Factory FUN_06d9fa40: operator new(0x24) + ctor FUN_06da0cd0. Vtable .rdata:06db5ce4 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_INTERFACEITEMUSED : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_INTERFACEITEMUSED() : FPacketBase(0x30035u) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_RTCDONE -- id 0x30047, registered at 06d9f3e3.
// Factory FUN_06d9fa80: operator new(0x24) + ctor FUN_06da0d00. Vtable .rdata:06db5cf4 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_RTCDONE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_RTCDONE() : FPacketBase(0x30047u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da0d21
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_ABORT_MISSION -- id 0x30041, registered at 06d9f3f9.
// Factory FUN_06d9fac0: operator new(0x24) + ctor FUN_06da0d30. Vtable .rdata:06db5d04 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_ABORT_MISSION : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_ABORT_MISSION() : FPacketBase(0x30041u) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_LAUNCHCOMPLETE -- id 0x3003e, registered at 06d9f40f.
// Factory FUN_06d9fb00: operator new(0x28) + ctor FUN_06da0d60. Vtable .rdata:06db5d14 =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_LAUNCHCOMPLETE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_LAUNCHCOMPLETE() : FPacketBase(0x3003eu) {
    }
    FPayloadClientDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_JUMPINCOMPLETE -- id 0x30043, registered at 06d9f425.
// Factory FUN_06d9fb40: operator new(0x28) + ctor FUN_06da0d90. Vtable .rdata:06db5d24 =
// { 06d9af50, 06da9110, 06d95d40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_JUMPINCOMPLETE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_JUMPINCOMPLETE() : FPacketBase(0x30043u) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da0db1
        RpcInitializeField(Data.Field_0x04, 0u);   // 06da0db4
    }
    FPayloadClientDwordPair Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_HAIL -- id 0x3003f, registered at 06d9f43b.
// Factory FUN_06d9fb80: operator new(0x2c) + ctor FUN_06da1180. Vtable .rdata:06db5e14 =
// { 06d9af50, 06db0160, 06da6e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_HAIL : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_HAIL() : FPacketBase(0x3003fu) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da1194
        RpcInitializeField(Data.Field_0x04, 0u);   // 06da1197
        RpcInitializeField(Data.Field_0x08, 0u);   // 06da119a
    }
    FPayloadClientDwordTriple Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_GFGOODBUY -- id 0x30012, registered at 06d9f451.
// Factory FUN_06da0280: operator new(0x30) + ctor FUN_06da0c70. Vtable .rdata:06db5cc4 =
// { 06d9af50, 06daffc0, 06d9ab00, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_GFGOODBUY : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_GFGOODBUY() : FPacketBase(0x30012u) {
    }
    FPayloadClientDwordQuad Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_GFGOODSELL -- id 0x30011, registered at 06d9f467.
// Factory FUN_06da02c0: operator new(0x2c) + ctor FUN_06da0ca0. Vtable .rdata:06db5cd4 =
// { 06d9af50, 06db0160, 06da6e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_GFGOODSELL : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_GFGOODSELL() : FPacketBase(0x30011u) {
    }
    FPayloadClientDwordTriple Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_GFGOODVAPORIZED -- id 0x3003c, registered at 06d9f47d.
// Factory FUN_06da0300: operator new(0x2c) + ctor FUN_06da0dc0. Vtable .rdata:06db5d34 =
// { 06d9af50, 06db0160, 06da6e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_GFGOODVAPORIZED : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_GFGOODVAPORIZED() : FPacketBase(0x3003cu) {
    }
    FPayloadClientDwordTriple Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_GFSELECTOBJECT -- id 0x30013, registered at 06d9f493.
// Factory FUN_06da0340: operator new(0x24) + ctor FUN_06da0df0. Vtable .rdata:06db5d44 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_GFSELECTOBJECT : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_GFSELECTOBJECT() : FPacketBase(0x30013u) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_SAVEGAME -- id 0x3001e, registered at 06d9f4a9.
// Factory FUN_06da0000: operator new(0x228) + ctor FUN_06da0a60. Vtable .rdata:06db40a8 =
// { 06d9ac90, 06d9a800, 06d9a950, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_SAVEGAME : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_SAVEGAME() : FPacketBase(0x3001eu) {
        RpcInitializeField(Data.CharId[0], 0u);   // 06da0a74
        // A packet can be released before marshalling succeeds; own no string yet.
        Data.Description = nullptr;
    }
    // FUN_06d9a7d0
    ~FPacket_FLPACKET_CLIENT_SAVEGAME() override {
        if (Data.Description != nullptr) {   // 06d9a7d3..06d9a7e4
            ::operator delete(Data.Description);
        }
    }
    FPayloadClientSaveGame Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_MINEASTEROID -- id 0x30020, registered at 06d9f4bf.
// Factory FUN_06d9fd40: operator new(0x3c) + ctor FUN_06da0850. Vtable .rdata:06db5b84 =
// { 06d9af50, 06daeac0, 06daeca0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_MINEASTEROID : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_MINEASTEROID() : FPacketBase(0x30020u) {
        RpcInitializeField(Data.PositionX, 0u);   // 06da0864
        RpcInitializeField(Data.PositionY, 0u);   // 06da0867
        RpcInitializeField(Data.PositionZ, 0u);   // 06da086a
    }
    FPayloadClientMineAsteroid Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_MISSIONRESPONSE -- id 0x30014, registered at 06d9f4d5.
// Factory FUN_06d9fdc0: operator new(0x2c) + ctor FUN_06da08b0. Vtable .rdata:06db5ba4 =
// { 06d9af50, 06daeec0, 06daf010, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_MISSIONRESPONSE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_MISSIONRESPONSE() : FPacketBase(0x30014u) {
    }
    FPayloadClientMissionResponse Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_TRADERESPONSE -- id 0x30027, registered at 06d9f4eb.
// Factory FUN_06d9fe00: operator new(0x28) + ctor FUN_06da08e0. Vtable .rdata:06db408c =
// { 06d9a7b0, 06da9110, 06d9a660, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_TRADERESPONSE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_TRADERESPONSE() : FPacketBase(0x30027u) {
        RpcInitializeField(Data.Size, 0u);   // 06da0901
        RpcInitializeField(Data.Buffer, 0u);   // 06da0904
    }
    // FUN_06d9a630
    ~FPacket_FLPACKET_CLIENT_TRADERESPONSE() override {
        ::operator delete(Data.Buffer);   // 06d9a633..06d9a63d, no test
        Data.Buffer = nullptr;            // 06d9a645
    }
    FPayloadClientBlob Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_DBGCREATESHIP -- id 0x30022, registered at 06d9f501.
// Factory FUN_06d9f680: operator new(0x90) + ctor FUN_06da0e20. Vtable .rdata:06db5d54 =
// { 06da0ea0, 06db0560, 06db0b30, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_DBGCREATESHIP : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DBGCREATESHIP() : FPacketBase(0x30022u) {
        RpcInitializeField(Data.Field_0x14.x, 0u);   // 06da0e34
        RpcInitializeField(Data.Field_0x14.y, 0u);   // 06da0e37
        RpcInitializeField(Data.Field_0x14.z, 0u);   // 06da0e3a
        RpcInitializeField(Data.Field_0x20.x, 0u);   // 06da0e3d
        RpcInitializeField(Data.Field_0x20.y, 0u);   // 06da0e40
        RpcInitializeField(Data.Field_0x20.z, 0u);   // 06da0e43
        RpcInitializeField(Data.Orientation.w, 0x3f800000u);   // 06da0e46
        RpcInitializeField(Data.Orientation.x, 0u);   // 06da0e4d
        RpcInitializeField(Data.Orientation.y, 0u);   // 06da0e50
        RpcInitializeField(Data.Orientation.z, 0u);   // 06da0e53
        RpcInitializeField(Data.Field_0x3c, 0u);   // 06da0e56
        RpcInitializeField(Data.NameChars, 0u);   // 06da0e59
        RpcInitializeField(Data.NameCharCount, 0u);   // 06da0e5c
        RpcInitializeField(Data.BlockASize, 0u);   // 06da0e5f
        RpcInitializeField(Data.BlockBSize, 0u);   // 06da0e62
        RpcInitializeField(Data.DwordArray, 0u);   // 06da0e65
        RpcInitializeField(Data.DwordArrayCount, 0u);   // 06da0e6b
        RpcInitializeField(Data.Field_0x5c, 0u);   // 06da0e71
        RpcInitializeField(Data.Field_0x58, 0u);   // 06da0e74
        RpcInitializeField(Data.Field_0x54, 0u);   // 06da0e77
        RpcInitializeField(Data.Field_0x50, 0u);   // 06da0e7a
        RpcInitializeField(Data.BlockA, 0u);   // 06da0e7d
        RpcInitializeField(Data.BlockB, 0u);   // 06da0e83
    }
    // FUN_06db0500
    ~FPacket_FLPACKET_CLIENT_DBGCREATESHIP() override {
        if (Data.NameChars != nullptr) {   // 06db0503..06db0511
            ::operator delete(Data.NameChars);
        }
        if (Data.BlockA != nullptr) {   // 06db0519..06db0524
            ::operator delete(Data.BlockA);
        }
        if (Data.BlockB != nullptr) {   // 06db052c..06db0537
            ::operator delete(Data.BlockB);
        }
        if (Data.DwordArray != nullptr) {   // 06db053f..06db054a
            ::operator delete(Data.DwordArray);
        }
    }
    FPayloadClientDbgCreateShip Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_DBGLOADSYSTEM -- id 0x30023, registered at 06d9f517.
// Factory FUN_06d9f6c0: operator new(0x28) + ctor FUN_06da0ec0. Vtable .rdata:06db5d64 =
// { 06da0ef0, 06da6190, 06db10e0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_DBGLOADSYSTEM : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DBGLOADSYSTEM() : FPacketBase(0x30023u) {
        RpcInitializeField(Data.Buffer, 0u);   // 06da0ed4
        RpcInitializeField(Data.Size, 0u);   // 06da0ed7
    }
    // FUN_06db10b0
    ~FPacket_FLPACKET_CLIENT_DBGLOADSYSTEM() override {
        if (Data.Buffer != nullptr) {   // 06db10b3..06db10c1
            ::operator delete(Data.Buffer);
        }
    }
    FPayloadServerBlobReversed Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_DBGFREESYSTEM -- id 0x3002e, registered at 06d9f52d.
// Factory FUN_06d9f700: operator new(0x20) + ctor FUN_06da0f10. Vtable .rdata:06db5d74 =
// { 06da0f40, 06dae0d0, 06dabad0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_DBGFREESYSTEM : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DBGFREESYSTEM() : FPacketBase(0x3002eu) {
    }
    // FUN_06db1250
    ~FPacket_FLPACKET_CLIENT_DBGFREESYSTEM() override {
        // Own vptr store, then straight into CDAPacket's dtor: nothing to free.
    }
};


// FLPACKET_CLIENT_DOCK -- id 0x30024, registered at 06d9f543.
// Factory FUN_06d9f740: operator new(0x24) + ctor FUN_06da0f60. Vtable .rdata:06db5d84 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_DOCK : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DOCK() : FPacketBase(0x30024u) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_DBGCONSOLE -- id 0x3002d, registered at 06d9f559.
// Factory FUN_06d9f780: operator new(0xa4) + ctor FUN_06da0ff0. Vtable .rdata:06db5db4 =
// { 06d9af50, 06db1670, 06db17a0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_DBGCONSOLE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DBGCONSOLE() : FPacketBase(0x3002du) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da1004
    }
    FPayloadClientDbgConsole Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_DBGDESTROYOBJECT -- id 0x30025, registered at 06d9f56f.
// Factory FUN_06d9f7c0: operator new(0x28) + ctor FUN_06da0f90. Vtable .rdata:06db5d94 =
// { 06d9af50, 06db12c0, 06db13e0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_DBGDESTROYOBJECT : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DBGDESTROYOBJECT() : FPacketBase(0x30025u) {
    }
    FPayloadClientDbgDestroyObject Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_DBGRELOCATE_SHIP -- id 0x30030, registered at 06d9f585.
// Factory FUN_06d9f800: operator new(0x30) + ctor FUN_06da0fc0. Vtable .rdata:06db5da4 =
// { 06d9af50, 06db14f0, 06dad820, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_DBGRELOCATE_SHIP : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_DBGRELOCATE_SHIP() : FPacketBase(0x30030u) {
        RpcInitializeField(Data.Field_0x04, 0u);   // 06da0fd4
        RpcInitializeField(Data.Field_0x08, 0u);   // 06da0fd7
        RpcInitializeField(Data.Field_0x0c, 0u);   // 06da0fda
    }
    FPayloadClientDwordQuad Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_SETMANEUVER -- id 0x3002f, registered at 06d9f59b.
// Factory FUN_06da0380: operator new(0x2c) + ctor FUN_06da1020. Vtable .rdata:06db5dc4 =
// { 06d9af50, 06db0160, 06da6e40, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_SETMANEUVER : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_SETMANEUVER() : FPacketBase(0x3002fu) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da1034
        RpcInitializeField(Data.Field_0x04, 0u);   // 06da1037
        RpcInitializeField(Data.Field_0x08, 0u);   // 06da103a
    }
    FPayloadClientDwordTriple Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQCOLLISIONGROUPS -- id 0x30036, registered at 06d9f5b1.
// Factory FUN_06da03c0: operator new(0x2c) + ctor FUN_06da10b0. Vtable .rdata:06db5df4 =
// { 06da1130, 06dacca0, 06dacd70, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQCOLLISIONGROUPS : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQCOLLISIONGROUPS() : FPacketBase(0x30036u) {
        RpcBuildListSentinel(Data);   // 06da1109 operator new(0x10), Head
    }
    // FUN_06d9e930
    ~FPacket_FLPACKET_CLIENT_REQCOLLISIONGROUPS() override {
        // 06d9e935..06d9e978 (one body, shared with the other collision-group class):
        // the list at +0x20 (Head +0x24, Size +0x28).
        RpcDestroyEmbeddedList(Data);
    }
    FRpcCollisionGroupList Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQHULLSTATUS -- id 0x3003b, registered at 06d9f5c7.
// Factory FUN_06da0400: operator new(0x24) + ctor FUN_06da1150. Vtable .rdata:06db5e04 =
// { 06d9af50, 06db1cd0, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQHULLSTATUS : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQHULLSTATUS() : FPacketBase(0x3003bu) {
        RpcInitializeField(Data.Field_0x00, 0u);   // 06da1164
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQUEST_USE_ITEM -- id 0x30040, registered at 06d9f5dd.
// Factory FUN_06da0440: operator new(0x28) + ctor FUN_06da11b0. Vtable .rdata:06db5e24 =
// { 06d9af50, 06db19b0, 06dad690, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQUEST_USE_ITEM : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQUEST_USE_ITEM() : FPacketBase(0x30040u) {
        RpcInitializeField(Data.ObjectId, 0u);   // 06da11c4
        RpcInitializeField(Data.ItemId, 0u);   // 06da11c7
        RpcInitializeField(Data.Count, 0u);   // 06da11cb
    }
    FPayloadClientUseItem Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQINVINCIBILITY -- id 0x30044, registered at 06d9f5f3.
// Factory FUN_06da0480: operator new(0x28) + ctor FUN_06da11f0. Vtable .rdata:06db5e34 =
// { 06d9af50, 06db1b60, 06da6a50, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQINVINCIBILITY : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQINVINCIBILITY() : FPacketBase(0x30044u) {
        RpcInitializeField(Data.ShipId, 0u);   // 06da1204
        RpcInitializeField(Data.Reason, 0u);   // 06da1207
        RpcInitializeField(Data.bInvincible, 0u);   // 06da120a
    }
    FPayloadClientInvincibility Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_MISSIONSAVEB -- id 0x30045, registered at 06d9f609.
// Factory FUN_06da04c0: operator new(0x24) + ctor FUN_06da0ac0. Vtable .rdata:06db5c34 =
// { 06d9af50, 06db0310, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_MISSIONSAVEB : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_MISSIONSAVEB() : FPacketBase(0x30045u) {
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


// FLPACKET_CLIENT_REQDIFFICULTYSCALE -- id 0x30046, registered at 06d9f61f.
// Factory FUN_06da0500: operator new(0x24) + ctor FUN_06da1220. Vtable .rdata:06db5e44 =
// { 06d9af50, 06db1cd0, 06db03f0, no-op dump (ICF'd onto IServerImpl::GetServerStats) }.
class FPacket_FLPACKET_CLIENT_REQDIFFICULTYSCALE : public FPacketBase {
public:
    FPacket_FLPACKET_CLIENT_REQDIFFICULTYSCALE() : FPacketBase(0x30046u) {
        RpcInitializeField(Data.Field_0x00, 0x3f800000u);   // 06da1234
    }
    FPayloadClientDword Data;
    unsigned char* Payload() override { return reinterpret_cast<unsigned char*>(&Data); }
    const unsigned char* Payload() const override { return reinterpret_cast<const unsigned char*>(&Data); }
};


}  // namespace

// Retail FUN_06d9ace0, __cdecl, one argument. 0x06d9ace5 TEST ESI,ESI / JZ -> MOV EAX,0x4;
// otherwise every RegisterType result is ignored and the function returns 0.
int RpcRegisterChannel1Types(FPacketSerializer* Serializer) {
    if (Serializer == nullptr) {
        return 4;
    }
    Serializer->RegisterType(0x10002u, "FLPACKET_COMMON_FIREWEAPON",   // 06d9aced
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_FIREWEAPON>);
    Serializer->RegisterType(0x10001u, "FLPACKET_COMMON_UPDATEOBJECT",   // 06d9ad03
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_UPDATEOBJECT>);
    Serializer->RegisterType(0x10005u, "FLPACKET_COMMON_CHATMSG",   // 06d9ad19
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_CHATMSG>);
    Serializer->RegisterType(0x10008u, "FLPACKET_COMMON_ACTIVATEEQUIP",   // 06d9ad2f
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_ACTIVATEEQUIP>);
    Serializer->RegisterType(0x10004u, "FLPACKET_COMMON_SETTARGET",   // 06d9ad45
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_SETTARGET>);
    Serializer->RegisterType(0x1000eu, "FLPACKET_COMMON_ACTIVATECRUISE",   // 06d9ad5b
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_ACTIVATECRUISE>);
    Serializer->RegisterType(0x10015u, "FLPACKET_COMMON_ACTIVATETHRUSTERS",   // 06d9ad71
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_ACTIVATETHRUSTERS>);
    Serializer->RegisterType(0x1000fu, "FLPACKET_COMMON_GOTRADELANE",   // 06d9ad87
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_GOTRADELANE>);
    Serializer->RegisterType(0x10010u, "FLPACKET_COMMON_STOPTRADELANE",   // 06d9ad9d
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_STOPTRADELANE>);
    Serializer->RegisterType(0x10011u, "FLPACKET_COMMON_SET_WEAPON_GROUP",   // 06d9adb3
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_SET_WEAPON_GROUP>);
    Serializer->RegisterType(0x10012u, "FLPACKET_COMMON_PLAYER_TRADE",   // 06d9adc9
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_PLAYER_TRADE>);
    Serializer->RegisterType(0x10013u, "FLPACKET_COMMON_SET_VISITED_STATE",   // 06d9addf
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_SET_VISITED_STATE>);
    Serializer->RegisterType(0x10014u, "FLPACKET_COMMON_JETTISONCARGO",   // 06d9adf5
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_JETTISONCARGO>);
    Serializer->RegisterType(0x10016u, "FLPACKET_COMMON_REQUEST_BEST_PATH",   // 06d9ae0b
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_REQUEST_BEST_PATH>);
    Serializer->RegisterType(0x10018u, "FLPACKET_COMMON_REQUEST_PLAYER_STATS",   // 06d9ae21
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_REQUEST_PLAYER_STATS>);
    Serializer->RegisterType(0x1001bu, "FLPACKET_COMMON_POP_UP_DIALOG",   // 06d9ae37
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_POP_UP_DIALOG>);
    Serializer->RegisterType(0x10017u, "FLPACKET_COMMON_REQUEST_GROUP_POSITIONS",   // 06d9ae4d
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_REQUEST_GROUP_POSITIONS>);
    Serializer->RegisterType(0x10019u, "FLPACKET_COMMON_SET_MISSION_LOG",   // 06d9ae63
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_SET_MISSION_LOG>);
    Serializer->RegisterType(0x1001au, "FLPACKET_COMMON_REQUEST_RANK_LEVEL",   // 06d9ae79
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_REQUEST_RANK_LEVEL>);
    Serializer->RegisterType(0x1001cu, "FLPACKET_COMMON_SET_INTERFACE_STATE",   // 06d9ae8f
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_SET_INTERFACE_STATE>);
    Serializer->RegisterType(0x1001du, "FLPACKET_COMMON_TRACTOROBJECTS",   // 06d9aea5
                             &RpcPacketFactory<FPacket_FLPACKET_COMMON_TRACTOROBJECTS>);
    return 0;
}

// Retail FUN_06d9bc80, __cdecl, one argument. 0x06d9bc85 TEST ESI,ESI / JZ -> MOV EAX,0x4;
// otherwise every RegisterType result is ignored and the function returns 0.
int RpcRegisterChannel2Types(FPacketSerializer* Serializer) {
    if (Serializer == nullptr) {
        return 4;
    }
    Serializer->RegisterType(0x20001u, "FLPACKET_SERVER_CONNECTRESPONSE",   // 06d9bc8d
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CONNECTRESPONSE>);
    Serializer->RegisterType(0x20002u, "FLPACKET_SERVER_LOGINRESPONSE",   // 06d9bca3
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_LOGINRESPONSE>);
    Serializer->RegisterType(0x20005u, "FLPACKET_SERVER_DAMAGEOBJECT",   // 06d9bcb9
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_DAMAGEOBJECT>);
    Serializer->RegisterType(0x20006u, "FLPACKET_SERVER_DESTROYOBJECT",   // 06d9bccf
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_DESTROYOBJECT>);
    Serializer->RegisterType(0x20004u, "FLPACKET_SERVER_CREATESHIP",   // 06d9bce5
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CREATESHIP>);
    Serializer->RegisterType(0x20044u, "FLPACKET_SERVER_REQUEST_RETURNED",   // 06d9bcfb
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_REQUEST_RETURNED>);
    Serializer->RegisterType(0x20003u, "FLPACKET_SERVER_CHARACTERINFO",   // 06d9bd11
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CHARACTERINFO>);
    Serializer->RegisterType(0x20007u, "FLPACKET_SERVER_LAUNCH",   // 06d9bd27
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_LAUNCH>);
    Serializer->RegisterType(0x20008u, "FLPACKET_SERVER_CHARSELECTVERIFIED",   // 06d9bd3d
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CHARSELECTVERIFIED>);
    Serializer->RegisterType(0x2000au, "FLPACKET_SERVER_ACTIVATEOBJECT",   // 06d9bd53
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_ACTIVATEOBJECT>);
    Serializer->RegisterType(0x2000bu, "FLPACKET_SERVER_LAND",   // 06d9bd69
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_LAND>);
    Serializer->RegisterType(0x2000eu, "FLPACKET_SERVER_GFCOMPLETENEWSBROADCASTLIST",   // 06d9bd7f
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFCOMPLETENEWSBROADCASTLIST>);
    Serializer->RegisterType(0x20010u, "FLPACKET_SERVER_GFCOMPLETEMISSIONCOMPUTERLIST",   // 06d9bd95
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFCOMPLETEMISSIONCOMPUTERLIST>);
    Serializer->RegisterType(0x2000fu, "FLPACKET_SERVER_GFCOMPLETECHARLIST",   // 06d9bdab
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFCOMPLETECHARLIST>);
    Serializer->RegisterType(0x20011u, "FLPACKET_SERVER_GFCOMPLETESCRIPTBEHAVIORLIST",   // 06d9bdc1
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFCOMPLETESCRIPTBEHAVIORLIST>);
    Serializer->RegisterType(0x20013u, "FLPACKET_SERVER_GFCOMPLETEAMBIENTSCRIPTLIST",   // 06d9bdd7
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFCOMPLETEAMBIENTSCRIPTLIST>);
    Serializer->RegisterType(0x20021u, "FLPACKET_SERVER_SYSTEM_SWITCH_OUT",   // 06d9bded
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SYSTEM_SWITCH_OUT>);
    Serializer->RegisterType(0x20022u, "FLPACKET_SERVER_SYSTEM_SWITCH_IN",   // 06d9be03
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SYSTEM_SWITCH_IN>);
    Serializer->RegisterType(0x20023u, "FLPACKET_SERVER_SETSHIPARCH",   // 06d9be19
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETSHIPARCH>);
    Serializer->RegisterType(0x20024u, "FLPACKET_SERVER_SETEQUIPMENT",   // 06d9be2f
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETEQUIPMENT>);
    Serializer->RegisterType(0x20025u, "FLPACKET_SERVER_SETCARGO",   // 06d9be45
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETCARGO>);
    Serializer->RegisterType(0x20027u, "FLPACKET_SERVER_REQUESTCREATESHIPRESP",   // 06d9be5b
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_REQUESTCREATESHIPRESP>);
    Serializer->RegisterType(0x2000du, "FLPACKET_SERVER_SETSTARTROOM",   // 06d9be71
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETSTARTROOM>);
    Serializer->RegisterType(0x20015u, "FLPACKET_SERVER_GFDESTROYCHARACTER",   // 06d9be87
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFDESTROYCHARACTER>);
    Serializer->RegisterType(0x20014u, "FLPACKET_SERVER_GFDESTROYNEWSBROADCAST",   // 06d9be9d
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFDESTROYNEWSBROADCAST>);
    Serializer->RegisterType(0x20016u, "FLPACKET_SERVER_GFDESTROYMISSIONCOMPUTER",   // 06d9beb3
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFDESTROYMISSIONCOMPUTER>);
    Serializer->RegisterType(0x20017u, "FLPACKET_SERVER_GFDESTROYSCRIPTBEHAVIOR",   // 06d9bec9
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFDESTROYSCRIPTBEHAVIOR>);
    Serializer->RegisterType(0x20019u, "FLPACKET_SERVER_GFDESTROYAMBIENTSCRIPT",   // 06d9bedf
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFDESTROYAMBIENTSCRIPT>);
    Serializer->RegisterType(0x2001au, "FLPACKET_SERVER_GFSCRIPTBEHAVIOR",   // 06d9bef5
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFSCRIPTBEHAVIOR>);
    Serializer->RegisterType(0x2001fu, "FLPACKET_SERVER_GFUPDATEAMBIENTSCRIPT",   // 06d9bf0b
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFUPDATEAMBIENTSCRIPT>);
    Serializer->RegisterType(0x2005bu, "FLPACKET_SERVER_MISSIONSAVEA",   // 06d9bf21
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_MISSIONSAVEA>);
    Serializer->RegisterType(0x2001du, "FLPACKET_SERVER_GFUPDATEMISSIONCOMPUTER",   // 06d9bf37
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFUPDATEMISSIONCOMPUTER>);
    Serializer->RegisterType(0x2001eu, "FLPACKET_SERVER_GFUPDATENEWSBROADCAST",   // 06d9bf4d
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFUPDATENEWSBROADCAST>);
    Serializer->RegisterType(0x20020u, "FLPACKET_SERVER_GFMISSIONVENDORACCEPTANCE",   // 06d9bf63
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFMISSIONVENDORACCEPTANCE>);
    Serializer->RegisterType(0x2005au, "FLPACKET_SERVER_GFMISSIONVENDORWHYEMPTY",   // 06d9bf79
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFMISSIONVENDORWHYEMPTY>);
    Serializer->RegisterType(0x20026u, "FLPACKET_SERVER_GFUPDATECHAR",   // 06d9bf8f
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_GFUPDATECHAR>);
    Serializer->RegisterType(0x20028u, "FLPACKET_SERVER_CREATELOOT",   // 06d9bfa5
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CREATELOOT>);
    Serializer->RegisterType(0x20029u, "FLPACKET_SERVER_SETREPUTATION",   // 06d9bfbb
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETREPUTATION>);
    Serializer->RegisterType(0x2002au, "FLPACKET_SERVER_ADJUSTATTITUDE",   // 06d9bfd1
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_ADJUSTATTITUDE>);
    Serializer->RegisterType(0x2002bu, "FLPACKET_SERVER_SETGROUPFEELINGS",   // 06d9bfe7
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETGROUPFEELINGS>);
    Serializer->RegisterType(0x2002cu, "FLPACKET_SERVER_CREATEMINE",   // 06d9bffd
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CREATEMINE>);
    Serializer->RegisterType(0x2002du, "FLPACKET_SERVER_CREATECOUNTER",   // 06d9c013
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CREATECOUNTER>);
    Serializer->RegisterType(0x20031u, "FLPACKET_SERVER_EXPLODEASTEROIDMINE",   // 06d9c029
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_EXPLODEASTEROIDMINE>);
    Serializer->RegisterType(0x2004du, "FLPACKET_SERVER_LOADHINT",   // 06d9c03f
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_LOADHINT>);
    Serializer->RegisterType(0x2004eu, "FLPACKET_SERVER_SETDIRECTIVE",   // 06d9c055
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETDIRECTIVE>);
    Serializer->RegisterType(0x20037u, "FLPACKET_SERVER_CREATEGUIDED",   // 06d9c06b
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CREATEGUIDED>);
    Serializer->RegisterType(0x20038u, "FLPACKET_SERVER_ITEMTRACTORED",   // 06d9c081
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_ITEMTRACTORED>);
    Serializer->RegisterType(0x2002fu, "FLPACKET_SERVER_SETREMOVEITEM",   // 06d9c097
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETREMOVEITEM>);
    Serializer->RegisterType(0x2002eu, "FLPACKET_SERVER_SETADDITEM",   // 06d9c0ad
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETADDITEM>);
    Serializer->RegisterType(0x20030u, "FLPACKET_SERVER_SETCASH",   // 06d9c0c3
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETCASH>);
    Serializer->RegisterType(0x20032u, "FLPACKET_SERVER_REQUESTSPACESCRIPT",   // 06d9c0d9
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_REQUESTSPACESCRIPT>);
    Serializer->RegisterType(0x20033u, "FLPACKET_SERVER_SETMISSIONOBJECTIVESTATE",   // 06d9c0ef
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETMISSIONOBJECTIVESTATE>);
    Serializer->RegisterType(0x20047u, "FLPACKET_SERVER_CFGINTERFACENOTIFICATION",   // 06d9c105
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CFGINTERFACENOTIFICATION>);
    Serializer->RegisterType(0x20046u, "FLPACKET_SERVER_MARKOBJ",   // 06d9c11b
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_MARKOBJ>);
    Serializer->RegisterType(0x20035u, "FLPACKET_SERVER_SETMISSIONOBJECTIVES",   // 06d9c131
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETMISSIONOBJECTIVES>);
    Serializer->RegisterType(0x20034u, "FLPACKET_SERVER_REPLACEMISSIONOBJECTIVE",   // 06d9c147
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_REPLACEMISSIONOBJECTIVE>);
    Serializer->RegisterType(0x20043u, "FLPACKET_SERVER_SET_STORY_CUE",   // 06d9c15d
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SET_STORY_CUE>);
    Serializer->RegisterType(0x2004bu, "FLPACKET_SERVER_SET_CAMERA",   // 06d9c173
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SET_CAMERA>);
    Serializer->RegisterType(0x2004cu, "FLPACKET_SERVER_REVERT_CAMERA",   // 06d9c189
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_REVERT_CAMERA>);
    Serializer->RegisterType(0x20045u, "FLPACKET_SERVER_SET_MISSION_MESSAGE",   // 06d9c19f
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SET_MISSION_MESSAGE>);
    Serializer->RegisterType(0x2003cu, "FLPACKET_SERVER_REPAIROBJECT",   // 06d9c1b5
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_REPAIROBJECT>);
    Serializer->RegisterType(0x2003eu, "FLPACKET_SERVER_SETNUMKILLS",   // 06d9c1cb
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETNUMKILLS>);
    Serializer->RegisterType(0x2003fu, "FLPACKET_SERVER_SETMISSIONSUCCESSES",   // 06d9c1e1
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETMISSIONSUCCESSES>);
    Serializer->RegisterType(0x20040u, "FLPACKET_SERVER_SETMISSIONFAILURES",   // 06d9c1f7
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETMISSIONFAILURES>);
    Serializer->RegisterType(0x20041u, "FLPACKET_SERVER_BURNFUSE",   // 06d9c20d
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_BURNFUSE>);
    Serializer->RegisterType(0x20042u, "FLPACKET_SERVER_CREATESOLAR",   // 06d9c223
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CREATESOLAR>);
    Serializer->RegisterType(0x20048u, "FLPACKET_SERVER_SETCOLLISIONGROUPS",   // 06d9c239
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETCOLLISIONGROUPS>);
    Serializer->RegisterType(0x20049u, "FLPACKET_SERVER_SETHULLSTATUS",   // 06d9c24f
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETHULLSTATUS>);
    Serializer->RegisterType(0x2004au, "FLPACKET_SERVER_SETGUIDEDTARGET",   // 06d9c265
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SETGUIDEDTARGET>);
    Serializer->RegisterType(0x2004fu, "FLPACKET_SERVER_SENDCOMM",   // 06d9c27b
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SENDCOMM>);
    Serializer->RegisterType(0x20051u, "FLPACKET_SERVER_USE_ITEM",   // 06d9c291
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_USE_ITEM>);
    Serializer->RegisterType(0x20039u, "FLPACKET_SERVER_SCANNOTIFY",   // 06d9c2a7
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SCANNOTIFY>);
    Serializer->RegisterType(0x20052u, "FLPACKET_SERVER_PLAYERLIST",   // 06d9c2bd
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_PLAYERLIST>);
    Serializer->RegisterType(0x2003du, "FLPACKET_SERVER_REMOTEOBJECTCARGOUPDATE",   // 06d9c2d3
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_REMOTEOBJECTCARGOUPDATE>);
    Serializer->RegisterType(0x20054u, "FLPACKET_SERVER_MISCOBJUPDATE",   // 06d9c2e9
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_MISCOBJUPDATE>);
    Serializer->RegisterType(0x20053u, "FLPACKET_SERVER_FORMATION_UPDATE",   // 06d9c2ff
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_FORMATION_UPDATE>);
    Serializer->RegisterType(0x20055u, "FLPACKET_SERVER_OBJECTCARGOUPDATE",   // 06d9c315
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_OBJECTCARGOUPDATE>);
    Serializer->RegisterType(0x20056u, "FLPACKET_SERVER_SENDNNMESSAGE",   // 06d9c32b
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SENDNNMESSAGE>);
    Serializer->RegisterType(0x20057u, "FLPACKET_SERVER_SET_MUSIC",   // 06d9c341
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_SET_MUSIC>);
    Serializer->RegisterType(0x20058u, "FLPACKET_SERVER_CANCEL_MUSIC",   // 06d9c357
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_CANCEL_MUSIC>);
    Serializer->RegisterType(0x20059u, "FLPACKET_SERVER_PLAY_SOUND_EFFECT",   // 06d9c36d
                             &RpcPacketFactory<FPacket_FLPACKET_SERVER_PLAY_SOUND_EFFECT>);
    return 0;
}

// Retail FUN_06d9f100, __cdecl, one argument. 0x06d9f105 TEST ESI,ESI / JZ -> MOV EAX,0x4;
// otherwise every RegisterType result is ignored and the function returns 0.
int RpcRegisterChannel3Types(FPacketSerializer* Serializer) {
    if (Serializer == nullptr) {
        return 4;
    }
    Serializer->RegisterType(0x3001cu, "FLPACKET_CLIENT_REQCHANGECASH",   // 06d9f10d
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQCHANGECASH>);
    Serializer->RegisterType(0x3001bu, "FLPACKET_CLIENT_REQSETCASH",   // 06d9f123
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQSETCASH>);
    Serializer->RegisterType(0x30019u, "FLPACKET_CLIENT_REQREMOVEITEM",   // 06d9f139
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQREMOVEITEM>);
    Serializer->RegisterType(0x3001au, "FLPACKET_CLIENT_REQMODIFYITEM",   // 06d9f14f
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQMODIFYITEM>);
    Serializer->RegisterType(0x30017u, "FLPACKET_CLIENT_REQCARGO",   // 06d9f165
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQCARGO>);
    Serializer->RegisterType(0x30018u, "FLPACKET_CLIENT_REQADDITEM",   // 06d9f17b
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQADDITEM>);
    Serializer->RegisterType(0x30015u, "FLPACKET_CLIENT_REQSHIPARCH",   // 06d9f191
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQSHIPARCH>);
    Serializer->RegisterType(0x30016u, "FLPACKET_CLIENT_REQEQUIPMENT",   // 06d9f1a7
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQEQUIPMENT>);
    Serializer->RegisterType(0x30003u, "FLPACKET_CLIENT_MUNCOLLISION",   // 06d9f1bd
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_MUNCOLLISION>);
    Serializer->RegisterType(0x3003du, "FLPACKET_CLIENT_BADLANDSOBJCOLLISION",   // 06d9f1d3
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_BADLANDSOBJCOLLISION>);
    Serializer->RegisterType(0x3000cu, "FLPACKET_CLIENT_OBJCOLLISION",   // 06d9f1e9
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_OBJCOLLISION>);
    Serializer->RegisterType(0x30031u, "FLPACKET_CLIENT_REQUEST_EVENT",   // 06d9f1ff
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUEST_EVENT>);
    Serializer->RegisterType(0x30032u, "FLPACKET_CLIENT_REQUEST_CANCEL",   // 06d9f215
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUEST_CANCEL>);
    Serializer->RegisterType(0x3002bu, "FLPACKET_CLIENT_CARGOSCAN",   // 06d9f22b
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_CARGOSCAN>);
    Serializer->RegisterType(0x30004u, "FLPACKET_CLIENT_REQUESTLAUNCH",   // 06d9f241
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUESTLAUNCH>);
    Serializer->RegisterType(0x30005u, "FLPACKET_CLIENT_REQUESTCHARINFO",   // 06d9f257
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUESTCHARINFO>);
    Serializer->RegisterType(0x30042u, "FLPACKET_CLIENT_SKIP_AUTOSAVE",   // 06d9f26d
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_SKIP_AUTOSAVE>);
    Serializer->RegisterType(0x30006u, "FLPACKET_CLIENT_SELECTCHARACTER",   // 06d9f283
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_SELECTCHARACTER>);
    Serializer->RegisterType(0x30037u, "FLPACKET_CLIENT_COMMCOMPLETE",   // 06d9f299
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_COMMCOMPLETE>);
    Serializer->RegisterType(0x30038u, "FLPACKET_CLIENT_REQUESTNEWCHARINFO",   // 06d9f2af
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUESTNEWCHARINFO>);
    Serializer->RegisterType(0x30039u, "FLPACKET_CLIENT_CREATENEWCHAR",   // 06d9f2c5
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_CREATENEWCHAR>);
    Serializer->RegisterType(0x3003au, "FLPACKET_CLIENT_DESTROYCHAR",   // 06d9f2db
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DESTROYCHAR>);
    Serializer->RegisterType(0x30001u, "FLPACKET_CLIENT_LOGIN",   // 06d9f2f1
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_LOGIN>);
    Serializer->RegisterType(0x30007u, "FLPACKET_CLIENT_ENTERBASE",   // 06d9f307
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_ENTERBASE>);
    Serializer->RegisterType(0x30008u, "FLPACKET_CLIENT_REQUESTBASEINFO",   // 06d9f31d
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUESTBASEINFO>);
    Serializer->RegisterType(0x30009u, "FLPACKET_CLIENT_REQUESTLOCATIONINFO",   // 06d9f333
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUESTLOCATIONINFO>);
    Serializer->RegisterType(0x3000au, "FLPACKET_CLIENT_GFREQUESTSHIPINFO",   // 06d9f349
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_GFREQUESTSHIPINFO>);
    Serializer->RegisterType(0x3000bu, "FLPACKET_CLIENT_SYSTEM_SWITCH_OUT_COMPLETE",   // 06d9f35f
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_SYSTEM_SWITCH_OUT_COMPLETE>);
    Serializer->RegisterType(0x3000du, "FLPACKET_CLIENT_EXITBASE",   // 06d9f375
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_EXITBASE>);
    Serializer->RegisterType(0x3000eu, "FLPACKET_CLIENT_ENTERLOCATION",   // 06d9f38b
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_ENTERLOCATION>);
    Serializer->RegisterType(0x3000fu, "FLPACKET_CLIENT_EXITLOCATION",   // 06d9f3a1
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_EXITLOCATION>);
    Serializer->RegisterType(0x30010u, "FLPACKET_CLIENT_REQUESTCREATESHIP",   // 06d9f3b7
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUESTCREATESHIP>);
    Serializer->RegisterType(0x30035u, "FLPACKET_CLIENT_INTERFACEITEMUSED",   // 06d9f3cd
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_INTERFACEITEMUSED>);
    Serializer->RegisterType(0x30047u, "FLPACKET_CLIENT_RTCDONE",   // 06d9f3e3
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_RTCDONE>);
    Serializer->RegisterType(0x30041u, "FLPACKET_CLIENT_ABORT_MISSION",   // 06d9f3f9
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_ABORT_MISSION>);
    Serializer->RegisterType(0x3003eu, "FLPACKET_CLIENT_LAUNCHCOMPLETE",   // 06d9f40f
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_LAUNCHCOMPLETE>);
    Serializer->RegisterType(0x30043u, "FLPACKET_CLIENT_JUMPINCOMPLETE",   // 06d9f425
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_JUMPINCOMPLETE>);
    Serializer->RegisterType(0x3003fu, "FLPACKET_CLIENT_HAIL",   // 06d9f43b
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_HAIL>);
    Serializer->RegisterType(0x30012u, "FLPACKET_CLIENT_GFGOODBUY",   // 06d9f451
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_GFGOODBUY>);
    Serializer->RegisterType(0x30011u, "FLPACKET_CLIENT_GFGOODSELL",   // 06d9f467
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_GFGOODSELL>);
    Serializer->RegisterType(0x3003cu, "FLPACKET_CLIENT_GFGOODVAPORIZED",   // 06d9f47d
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_GFGOODVAPORIZED>);
    Serializer->RegisterType(0x30013u, "FLPACKET_CLIENT_GFSELECTOBJECT",   // 06d9f493
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_GFSELECTOBJECT>);
    Serializer->RegisterType(0x3001eu, "FLPACKET_CLIENT_SAVEGAME",   // 06d9f4a9
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_SAVEGAME>);
    Serializer->RegisterType(0x30020u, "FLPACKET_CLIENT_MINEASTEROID",   // 06d9f4bf
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_MINEASTEROID>);
    Serializer->RegisterType(0x30014u, "FLPACKET_CLIENT_MISSIONRESPONSE",   // 06d9f4d5
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_MISSIONRESPONSE>);
    Serializer->RegisterType(0x30027u, "FLPACKET_CLIENT_TRADERESPONSE",   // 06d9f4eb
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_TRADERESPONSE>);
    Serializer->RegisterType(0x30022u, "FLPACKET_CLIENT_DBGCREATESHIP",   // 06d9f501
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DBGCREATESHIP>);
    Serializer->RegisterType(0x30023u, "FLPACKET_CLIENT_DBGLOADSYSTEM",   // 06d9f517
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DBGLOADSYSTEM>);
    Serializer->RegisterType(0x3002eu, "FLPACKET_CLIENT_DBGFREESYSTEM",   // 06d9f52d
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DBGFREESYSTEM>);
    Serializer->RegisterType(0x30024u, "FLPACKET_CLIENT_DOCK",   // 06d9f543
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DOCK>);
    Serializer->RegisterType(0x3002du, "FLPACKET_CLIENT_DBGCONSOLE",   // 06d9f559
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DBGCONSOLE>);
    Serializer->RegisterType(0x30025u, "FLPACKET_CLIENT_DBGDESTROYOBJECT",   // 06d9f56f
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DBGDESTROYOBJECT>);
    Serializer->RegisterType(0x30030u, "FLPACKET_CLIENT_DBGRELOCATE_SHIP",   // 06d9f585
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_DBGRELOCATE_SHIP>);
    Serializer->RegisterType(0x3002fu, "FLPACKET_CLIENT_SETMANEUVER",   // 06d9f59b
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_SETMANEUVER>);
    Serializer->RegisterType(0x30036u, "FLPACKET_CLIENT_REQCOLLISIONGROUPS",   // 06d9f5b1
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQCOLLISIONGROUPS>);
    Serializer->RegisterType(0x3003bu, "FLPACKET_CLIENT_REQHULLSTATUS",   // 06d9f5c7
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQHULLSTATUS>);
    Serializer->RegisterType(0x30040u, "FLPACKET_CLIENT_REQUEST_USE_ITEM",   // 06d9f5dd
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQUEST_USE_ITEM>);
    Serializer->RegisterType(0x30044u, "FLPACKET_CLIENT_REQINVINCIBILITY",   // 06d9f5f3
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQINVINCIBILITY>);
    Serializer->RegisterType(0x30045u, "FLPACKET_CLIENT_MISSIONSAVEB",   // 06d9f609
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_MISSIONSAVEB>);
    Serializer->RegisterType(0x30046u, "FLPACKET_CLIENT_REQDIFFICULTYSCALE",   // 06d9f61f
                             &RpcPacketFactory<FPacket_FLPACKET_CLIENT_REQDIFFICULTYSCALE>);
    return 0;
}

// The callers, as in retail: IServerImpl::Startup runs FUN_06d9f100 (06d8f2cf) and
// FUN_06d9ace0 (06d8f2df), IClient slot 10 runs FUN_06d9bc80 (06d8ef4e) and FUN_06d9ace0
// (06d8ef5e), each on the serializer FUN_06d95e50 (RpcGetPacketSerializer) hands back.
// That is a singleton over .data:DAT_06dbbe38, so both halves fill ONE table and the
// second channel-1 registration answers 0x42 per id (06d960e4), which these registrators
// ignore.
