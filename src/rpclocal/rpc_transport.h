// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

// rpc_transport.h -- the rpclocal RPC transport foundation.
//
// Ground truth for everything below: docs/re/rpclocal.md (waves 1-2, verified
// against EXE/Disasm/rpclocal.dll.txt).
//
// Retail rpclocal.dll is a BIDIRECTIONAL proxy, not a wrapper:
//   * freelancer.exe asks it for IServer  -> IServerImpl serializes each call into a
//     CDAPacket (channel 1 or 3) and pushes it through PushToServer (vtable +0x170);
//   * Server.dll asks it for IClient      -> the .data:Client object serializes each
//     call into a CDAPacket (channel 1 or 2) and hands it to IClient slot 9 (+0x24).
// IServerImpl::Update drains the client-bound queue and IServerImpl::HandlePacket
// (0x06d81170) re-dispatches each packet into the REAL IClient inside freelancer.exe
// (.data:0x06dbbcd8) or the chat client (.data:0x06dbbcd4).
//
// Routing header: the dword at CDAPacket+0x0c.
//   Channel = header >> 16 ; Opcode = header & 0xfff ; payload starts at +0x20.
#pragma once

#include <windows.h>
#include <cstdio>
#include <deque>
#include <iosfwd>
#include <map>
#include <string>

class CDAPacket;
class IClient;
class IChatClient;

// FRpcRefObject, FPacketBase, FPacketFactoryFn, the factory / registry return codes,
// FPacketTypeInfo and FPacketSerializer are shared with remoteserver.dll (its
// IServerImpl allocates packets the same way) and live in src/include/rpc_packet.h.
#include "rpc_packet.h"

// Stores one field of 1, 2 or 4 bytes at a packet-relative Offset, unchecked -- one
// retail constructor store (e.g. 06d9afcd `MOV dword ptr [EAX + 0x24],EDX`).


// The two bytes every retail encoder puts first, from FUN_06da1380 (06da1383..06da13a2):
//     header = (word)(*(ushort*)(packet+0x0c) & 0xfff) | (*(uchar*)(packet+0x0e) << 8)
// It is a plain OR of two overlapping ranges, not a bitfield pack -- bits 8..11 come
// from both the opcode and the channel byte. Reproduced exactly.
unsigned short RpcPacketHeaderWord(unsigned int PacketId);

// ===========================================================================
// FPacketWireStats -- the per-packet-type byte counters every codec feeds.
//
// Recovered 2026-09-17 from the raw listing, and it is NOT a guess: retail's own CSV
// header names every column. FUN_06d961b0 (DumpPacketStats) fopen()s its argument and
// writes .rdata:06db3e40, which reads in full (from EXE\rpclocal.dll, .rdata file
// offset 0x33e40, 0x8b bytes):
//
//   "Packet Name,In Count,In Max Size,In Avg Size,In Total Bytes,Exec Time Total,
//    Exec Time Avg,Out Count,Out Max Size,Out Avg Size,Out Total Bytes\n\n"
//
// and then prints them with two fprintf calls whose argument order fixes the offsets:
//   06d9623f..06d96265  "%u,%u,%u,%u,%f,%f,"  <- +0x04, +0x14, +0x0c, +0x1c,
//                                                (double)+0x20, (double)+0x28
//   06d9626b..06d96286  "%u,%u,%u,%u"         <- +0x00, +0x10, +0x08, +0x18
// The 0x30-byte total agrees independently with the zeroed 12-dword temp FUN_06da1730
// copies into a fresh map entry (06da1792 `MOV ECX,0xc` + 06da179f `REP MOVSD`).
//
// Retail keeps these in a std::map<unsigned int, FPacketWireStats> at .data:06dbbf4c,
// reached through FUN_06da16b0(PacketId) -- a five-instruction thunk onto
// FUN_06da1730, which is the map's operator[]: an id it has never seen gets a zeroed
// record inserted. RpcFindWireStats is that pair; the map is GRpcPacketStats.
//
// ExecTimeTotal / ExecTimeAvg are the two doubles. NOTHING IN rpclocal.dll WRITES
// THEM -- all 151 codec tails touch only the six dwords below, and the dump is the
// only other reader of the record. They are carried so the CSV keeps retail's column
// count, and they stay zero, exactly as they do in retail unless some other module
// reaches into the map.
struct FPacketWireStats {
    unsigned int OutCount;        // +0x00  bumped by every encoder tail
    unsigned int InCount;         // +0x04  bumped by every decoder tail
    unsigned int OutAvgSize;      // +0x08  OutTotalBytes / OutCount, INTEGER division
    unsigned int InAvgSize;       // +0x0c  InTotalBytes / InCount
    unsigned int OutMaxSize;      // +0x10
    unsigned int InMaxSize;       // +0x14
    unsigned int OutTotalBytes;   // +0x18
    unsigned int InTotalBytes;    // +0x1c
    double ExecTimeTotal;         // +0x20  never written inside this module
    double ExecTimeAvg;           // +0x28  never written inside this module
};

// The tail every encoder and every decoder runs, transcribed instruction for
// instruction from 06da4c48..06da4c85 (encode) and 06da4edc..06da4f15 (decode).
//
// TWO ASYMMETRIES, both on bytes and both easy to get backwards:
//   * the ENCODER accounts the cursor as it stands, because its own length already
//     includes the two header bytes FUN_06da1380 wrote;
//   * the DECODER adds 2 to everything (06da4ef7 `ADD EDX,0x2` into the total,
//     06da4f01 `ADD EAX,0x2` onto the max before the compare, 06da4f08 `ADD ESI,0x2`
//     into the new max) because its length EXCLUDES the header the dispatcher ate.
//   * the max compare is `if (Length > Max)` written as `CMP ESI,EAX ; JBE skip`, so
//     an equal length does NOT rewrite the max.
// The average is recomputed after each packet as an unsigned integer DIV by the count
// that was just incremented (06da4c80 / 06da4f13), so it truncates. Reproduced.
void RpcRecordEncodedPacket(unsigned int PacketId, unsigned int Length);
void RpcRecordDecodedPacket(unsigned int PacketId, unsigned int Length);

// FUN_06da16b0 -> FUN_06da1730: the record for PacketId, inserted zeroed when missing.
FPacketWireStats* RpcFindWireStats(unsigned int PacketId);
// retail .data:06dbbf4c
extern std::map<unsigned int, FPacketWireStats> GRpcPacketStats;


// FUN_06da2820: builds the CREATESHIP / CREATESOLAR hardpoint-name dictionary
// (.data:06dbbf64 map, .data:06dbbf78 count). Retail's serializer construction calls it
// last (06d95f07); FPacketSerializer's constructor does the same. Defined in
// rpc_containers.cpp next to the table and the two lookups.
void RpcBuildHardpointDictionary();


// Retail FUN_06d95e50, `RET` with no argument: the serializer singleton over
// .data:DAT_06dbbe38. Returns the cached object when there is one (06d95e5e / 06d95e70
// JNZ 06d95f19 -- the use count is NOT incremented), otherwise builds a new one and
// publishes it (06d95f13), null included when operator new failed (06d95e8f JZ ->
// 06d95f0f XOR ESI,ESI). Nothing ever clears DAT_06dbbe38 -- its only xrefs are 06d95e5e
// (R) and 06d95f13 (W) -- so after IServerImpl::Shutdown has released the object the
// cache points at freed memory. Reproduced as is: freelancer.exe FreeLibrary()s the
// local-server module right after Shutdown (src/freelancer/Client/server_connect.cpp,
// ShutdownLocalServer), so the next load starts from a fresh .data.
// Callers: IServerImpl::Startup (06d8f2c2), IClient slot 10 (06d8ef41), both storing the
// result at this+0x08, and IServerImpl::DumpPacketStats / IClient slot 125 (06d8f485).
FPacketSerializer* RpcGetPacketSerializer();

// The three retail registrators, one translation unit of their own
// (src/rpclocal/rpc_packet_registry.cpp), 162 entries in total. __cdecl, one argument;
// 4 when it is null, 0 otherwise.
int RpcRegisterChannel1Types(FPacketSerializer* Serializer);   // retail FUN_06d9ace0
int RpcRegisterChannel2Types(FPacketSerializer* Serializer);   // retail FUN_06d9bc80
int RpcRegisterChannel3Types(FPacketSerializer* Serializer);   // retail FUN_06d9f100

// ===========================================================================
// FPacketQueue / FRpcConnection -- the retail CDAConnection.
//
// RE-MEASURED 2026-09-17 on EXE\Disasm\rpclocal.dll.txt. The earlier description in
// this header ("a 0x30-byte block allocator", "three queues", "the queue links the
// packet through CDAPacket+0x08", "server-bound is +0x04") was wrong on every point.
//
// The CONNECTION is the 0x30-byte object FUN_06d88280 allocates:
//     06d8828c  PUSH 0x30 / CALL operator_new
//     06d8829a..06d882a8  [EAX+0x00..0x10] = 0 ; [EAX+0x14] = 0 (byte)
//   +0x00  FPacketQueue*  server-bound READ  queue   (FUN_06d86580 pops from [conn+0x00],
//                                                     06d86584 `MOV ESI,[param_1]`)
//   +0x04  FPacketQueue*  server-bound WRITE queue   (FUN_06d86150 tries [conn+0x04] first,
//                                                     06d86155 `MOV ESI,[param_1+0x4]`,
//                                                     and falls back to [conn+0x00] at
//                                                     LAB_06d86302)
//   +0x08  FPacketQueue*  client-bound READ  queue   (FUN_06d864a0 pops from [conn+0x08],
//                                                     06d864a4 `MOV ESI,[param_1+0x8]`;
//                                                     IServerImpl::Update reads the same
//                                                     offset at 06d8f40f)
//   +0x0c  FPacketQueue*  client-bound WRITE queue   (FUN_06d85e00 tries [conn+0x0c] first,
//                                                     06d85e05 `MOV ESI,[param_1+0xc]`,
//                                                     falls back to [conn+0x08] at
//                                                     LAB_06d85fb2)
//   +0x10  unsigned int   the Start() mode           (06d85dc4 `MOV [EDI+0x10],ECX`)
//   +0x14  bool           started                    (06d85dc0 `MOV byte [EDI+0x14],0x1`)
//   +0x18  CRITICAL_SECTION                          (06d85db2 `LEA EAX,[EDI+0x18]` ->
//                                                     InitializeCriticalSection; 0x18 bytes,
//                                                     which is what makes the object 0x30)
//
// So there are FOUR queues, not three, and they are two READ/WRITE PAIRS. FUN_06d85b60
// (Start) allocates two of them for mode 1 and all four for mode 2:
//     06d85ba1  TEST AL,0x1 -> two queues: [conn+0x00] (06d85bf2) and [conn+0x08] (06d85c37)
//     06d85c5d  TEST AL,0x2 -> four:       [conn+0x00] (06d85cb2), [conn+0x08] (06d85cff),
//                                          [conn+0x0c] (06d85d4d), [conn+0x04] (06d85d8f)
// and returns 3 when already started (06d85b7b..06d85b86), 1 when the mode bit is neither
// (06d85de3), 2 when an allocation failed (06d85c46), 0 on success (06d85dc9).
// IServerImpl::Connect passes mode 1 (06d8f3a7 `PUSH 0x1`), so in our build the WRITE
// slots stay null and both directions push into the same queue they pop from.
//
// Each QUEUE is a separate operator_new(0x30) object -- and it is not a bespoke block
// allocator, it is a plain MSVC6 std::deque<CDAPacket*> with one leading byte:
//   +0x00  byte      the Start() mode, copied in (06d85bc8 `MOV [ESI],AL`)
//   +0x04  iterator  _First { _First, _Last, _Next, _Map } -- 4 dwords, FUN_06d86950
//                    is its default ctor (four zero stores, 06d86954..06d8695c)
//   +0x14  iterator  _Last
//   +0x24  T**       _Map        (FUN_06d868c0 allocates it, FUN_06d868e0 is _Growmap)
//   +0x28  int       _Mapsize
//   +0x2c  size_t    _Size
// FUN_06d86960 is the deque iterator ctor and settles the block size: it stores
// `*_Map + 0x1000` into _Last (06d8696c `ADD EDX,0x1000`), and push_back starts a fresh
// block in the MIDDLE of it (06d85e88 `ADD EDI,0x800`). FUN_06d8cb70 is _Construct:
// `if (dest) *dest = *src` (06d8cb74..06d8cb7e) -- the pointer is copied INTO the deque
// block, so CDAPacket+0x08 is never touched by the queue.
//
// The port therefore uses std::deque<FPacketBase*> directly. Retail's push/pop take no
// lock at all -- none of FUN_06d85e00, FUN_06d86150, FUN_06d864a0, FUN_06d86580 calls
// EnterCriticalSection -- and neither do ours. The CRITICAL_SECTION at conn+0x18 is only
// ever initialised (Start, 06d85db6) and deleted (FUN_06d857c0, 06d857d0).
// ===========================================================================
class FPacketQueue {
public:
    explicit FPacketQueue(unsigned char InMode);

    void Push(FPacketBase* Packet);     // retail deque::push_back
    FPacketBase* Pop();                 // retail front() + pop_front()
    void DestroyAll();                  // one arm of FUN_06d857c0
    unsigned int Num() const { return static_cast<unsigned int>(Packets.size()); }
    unsigned char GetMode() const { return Mode; }

private:
    unsigned char Mode;                 // +0x00
    std::deque<FPacketBase*> Packets;   // +0x04 .. +0x2f
};

class FRpcConnection {
public:
    // Retail FUN_06d85b60 return codes, used verbatim.
    enum EStartResult {
        kStartOk            = 0,    // 06d85dc9 XOR EAX,EAX
        kStartBadMode       = 1,    // 06d85de3 MOV EAX,0x1
        kStartAllocFailed   = 2,    // 06d85c46 MOV EAX,0x2
        kStartAlreadyOn     = 3     // 06d85b86 MOV EAX,0x3
    };
    // The two mode bits FUN_06d85b60 tests, at 06d85ba1 and 06d85c5d.
    enum EStartMode {
        kModeSingleBuffered = 1,    // two queues; what IServerImpl::Connect passes
        kModeDoubleBuffered = 2     // four queues, separate read and write sides
    };
    // FUN_06d85e00 / FUN_06d86150 return 4 when the target queue pointer is null
    // (06d86136 and 06d86488 both `MOV EAX,0x4`).
    enum EPushResult {
        kPushOk             = 0,
        kPushNoQueue        = 4
    };

    FRpcConnection();                   // the stores FUN_06d88280 makes (06d8829a..06d882a8)
    ~FRpcConnection();                  // retail FUN_06d857c0; `delete` adds the free after it

    unsigned int Start(unsigned int InMode);    // retail FUN_06d85b60
    unsigned int GetMode() const { return Mode; }

    unsigned int PushServerBound(FPacketBase* Packet);  // retail FUN_06d86150
    FPacketBase* PopServerBound();                      // retail FUN_06d86580
    unsigned int PushClientBound(FPacketBase* Packet);  // retail FUN_06d85e00
    FPacketBase* PopClientBound();                      // retail FUN_06d864a0

    unsigned int NumServerBound() const;
    unsigned int NumClientBound() const;

private:
    void DestroyQueue(FPacketQueue* Queue);             // one arm of FUN_06d857c0

    FPacketQueue* ServerBoundRead;      // +0x00
    FPacketQueue* ServerBoundWrite;     // +0x04  null in mode 1
    FPacketQueue* ClientBoundRead;      // +0x08
    FPacketQueue* ClientBoundWrite;     // +0x0c  null in mode 1
    unsigned int  Mode;                 // +0x10
    bool          bStarted;             // +0x14
    // +0x18. Initialised only on Start's success path (06d85db6) and deleted
    // unconditionally by the destructor (06d857d0); FUN_06d88280 leaves it as raw heap and
    // nothing ever enters it. A connection destroyed without a successful Start deletes
    // an uninitialised section -- retail's defect, reproduced: the only destroyer is
    // IServerImpl::Shutdown, and the only object it destroys is the one Connect started.
    CRITICAL_SECTION Lock;
};

// ===========================================================================
// Module-wide transport state (retail keeps the same things in .data)
// ===========================================================================
// The CDAConnection. Retail spreads it over THREE .data slots, not one:
//   .data:DAT_06dbbb5c  FUN_06d88280's own cache. Read at 06d88280, written at 06d882ab
//                       (success) and 06d882b4 (allocation failure).
//   .data:DAT_06dbbd58  the SERVER-side pointer. Only IServerImpl touches it: Connect
//                       stores FUN_06d88280's result at 06d8f3a0, Update loads it at
//                       06d8f409 and 06d8f42e, PushToServer at 06d8f460, Shutdown reads
//                       it at 06d8f300/06d8f337 and clears it at 06d8f357.
//   .data:DAT_06dbbd1c  the CLIENT-side pointer. Only the IClient proxy touches it: slot
//                       16 stores FUN_06d88280's result at 06d8efdf, then reads it at
//                       06d8f026 and 06d8f04c; slot 9 reads it at 06d8f080.
// All three hold the same object because FUN_06d88280 is a singleton factory. The
// port keeps the three slots apart as retail does: GRpcConnection here (DAT_06dbbb5c),
// GServerConnection in rpclocal.cpp (DAT_06dbbd58) and GClientConnection in
// rpc_client_proxy.cpp (DAT_06dbbd1c). The retail defect that follows is reproduced:
// IServerImpl::Shutdown frees the object and clears only DAT_06dbbd58, leaving
// DAT_06dbbb5c and DAT_06dbbd1c dangling, so a second Connect inside the same load of the
// DLL would get the freed pointer back from FUN_06d88280. freelancer.exe never does that:
// it FreeLibrary()s the local-server module right after Shutdown (ShutdownLocalServer,
// src/freelancer/Client/server_connect.cpp).
extern FRpcConnection* GRpcConnection;
// The packet-type registry is NOT a module global: IServerImpl and the IClient proxy each
// hold it at this+0x08 (IServerImpl::Serializer, FLocalClientProxy::Serializer), filled
// from RpcGetPacketSerializer() above.
// retail .data:0x06dbbcd8 / 0x06dbbcd4 -- the REAL client interfaces inside freelancer.exe
extern IClient* GRealClient;
extern IChatClient* GRealChatClient;
// retail .data:0x06dbbbc0 -- the caller's module path, saved by IServerImpl::Startup
extern char GCallerModulePath[260];
// retail .data:0x06dbbd19 -- the "connected" byte. IServerImpl::Connect sets it (06d8f3b4)
// once FUN_06d85b60 started the connection, IServerImpl::DisConnect (06d8f3e5),
// IServerImpl::Shutdown (06d8f365) and IClient slot 17 (06d8f077) clear it, and IClient
// slot 16 -- the pump -- reads it (06d8efcd, 06d8f01d). Defined in rpc_client_proxy.cpp.
extern bool GbRpcConnected;

// Retail FUN_06d88280 exactly: return the singleton, creating it on first call. It does
// NOT start it -- IServerImpl::Connect (06d8f399) starts it with FUN_06d85b60(conn, 1);
// IClient slot 16 (06d8efda) only fetches it, after Connect has set the connected byte.
// Nothing else creates or starts the connection: a packet pushed before Connect is
// dropped by PushToServer (06d8f468) or IClient slot 9 (06d8f088), exactly as in retail.
FRpcConnection* RpcCreateConnection();

// ===========================================================================
// Incoming dispatch -- retail IServerImpl::HandlePacket (0x06d81170)
// ===========================================================================
// Returns true when the packet was routed into a real IClient / IChatClient slot.
bool RpcHandleIncomingPacket(FPacketBase* Packet);

// ===========================================================================
// The IClient proxy rpclocal exports (retail .data:Client, 0x06dbbcdc).
// ===========================================================================
IClient* RpcGetClientProxy();
IChatClient* RpcGetChatClientProxy();
// retail IClient slot 16 (0x06d8efc0): the client-side pump IServerImpl::Update runs.
void RpcClientPump();

