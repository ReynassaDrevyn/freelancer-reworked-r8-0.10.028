// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#pragma once

// Single-player login and character selection over the local IServer interface.

#include "common_newchar.h"      // FNewCharFaction (Factions, +0x1d8)
#include <windows.h>
#include "server_characterset.h" // CCharacterSet::CharacterInfo, OwnerList<T>

#include <map>
#include <string>
#include <vector>

struct IServer;
class ServerFilter;
struct FServerInfo;

// The comparator GetFilteredServers sorts with (cdecl, "A before B"): one of the
// PageServerSelect column tables at .data:00614aa0 (ascending) / 00614ac0 (descending).
typedef bool (*FServerCompare)(FServerInfo const* A, FServerInfo const* B);

// FServerInfo -- one server entry, 0x9c bytes in retail. Built inline by the CLoginMgr
// constructor for +0x94 (.text:005a8c14-005a8ce2); copy constructor .text:005af3b0,
// operator= .text:005a9ea0 and destructor .text:005686b0 are memberwise, which is what the
// implicit special members of this struct do.
struct FServerInfo
{
    FServerInfo();

    std::wstring Address;           // +0x00 host/IP; L"localpass" in single player (005aa226)
    int IpAddress;                  // +0x10 IPv4 in host order, ntohl(inet_addr(host)) (005acf78,
                                    //       005ac8f3); -1 (INADDR_NONE) by default (005a8c3c,
                                    //       005aa282); PageServerSelect's address column key
    unsigned int Port;              // +0x14 0 = use Ports (005a9b3c)
    std::vector<unsigned int> Ports; // +0x18 ports joined with ',' by Connect (005a9b49..)
    int Field_0x28;                 // +0x28 0; 1 in single player (005aa28c). TODO: meaning
    int Ping;                       // +0x2c -2; 0 in single player; DirectPlay round-trip ms,
                                    //       kept as the unsigned minimum (OnAddHost 005ad301);
                                    //       ServerFilter range key
    int LastResponseTime;           // +0x30 timeGetTime of the last enum reply (005ace46)
    int Field_0x34;                 // +0x34
    int ResponseCount;              // +0x38 raised by every enum reply for a known server (005ad2f7)
    unsigned char Field_0x3c;       // +0x3c
    unsigned char Field_0x3d;       // +0x3d cleared on every copy into +0x160 (005abd81)
    unsigned char Field_0x3e;       // +0x3e ServerFilter key (562990)
    int Field_0x40;                 // +0x40
    std::wstring Name;              // +0x44 "MP Connect: Server %S" (005a9adc)
    std::wstring Field_0x54;        // +0x54 L"" in single player (005aa30b)
    std::string Field_0x64;         // +0x64
    std::string Field_0x74;         // +0x74 "" in single player (005aa35b)
    int PlayerCount;                // +0x84 0 in single player; dwCurrentPlayers - 1 (005ace1f)
    int MaxPlayers;                 // +0x88 1 in single player; dwMaxPlayers - 1 (005ace33)
    unsigned int Version;           // +0x8c DAT_0067ecb8 in single player (005aa2ae)
    unsigned int Id;                // +0x90 key of FindServer (005abdc4) / the login history
    unsigned char bPassword;        // +0x94 PageServerSelect asks for a password (00572184)
    unsigned char Field_0x95;       // +0x95 1
    unsigned char Field_0x96;       // +0x96 1
    int Field_0x98;                 // +0x98 2 in single player
};

class CLoginMgr
{
public:
    CLoginMgr();                                    // .text:005a8be0
    virtual ~CLoginMgr();

    int Connect(bool bDisconnectFirst);             // .text:005a9990
    void OnConnectResponse(unsigned int ClientId);  // .text:005a9c10 (IClient slot 11)
    bool SetupSinglePlayer();                       // .text:005aa210
    bool Logout();                                  // .text:005aa440
    int Login();                                    // .text:005aa510
    std::wstring GetLoginName() const;              // .text:005a96b0 -- a copy of +0x188
    std::wstring GetLoginPassword() const;          // .text:005a9800 -- a copy of +0x198
    FServerInfo GetCurrentServer() const;           // .text:005684a0 -- a copy of +0x94
    void OnLoginResponse(unsigned int Unused, unsigned char const* Status); // .text:005aa660
    int RequestCharacterInfo();                     // .text:005aa680
    // RequestCharacterInfo's shape around IServer::DestroyCharacter (+0x5c): no server -> 0;
    // otherwise the list is dropped and the answer awaited (1 = it came). Caller: NN_LoadSave's
    // delete confirmation (0x0048723e).
    int DestroyCharacter(CHARACTER_ID const& CharId); // .text:005aa8f0
    // .text:005aa750 (RET 4) -- DestroyCharacter's shape around IServer::CreateNewCharacter
    // (+0x58): no server -> 0; the list dropped, the request sent, the answer awaited. An answer
    // that came with a roster returns the wait's result; an answer with an empty roster asks for
    // the character info again (+0x4c) and turns that wait's 1 into 4. Caller: PageCharacterCreate
    // (0x005615d8), which reads 1 as created, 4 as refused (NN_Error 0x738).
    int CreateNewCharacter(SCreateCharacterInfo const& Info);
    // The record at Index in the +0x1b4 list, or null past the end. Caller: NN_LoadSave's
    // refresh (0x0048791a).
    CCharacterSet::CharacterInfo* CharacterAt(int Index); // .text:005aaca0
    void Reset();                                   // .text:005a9300
    void ResetServerLists();                        // .text:005abc80
    // .text:005ac710 (RET 4) -- WinMain's "-S host:port" (0x005b2d17): false for a null
    // argument or a failed strdup; with a ':' (the last one) a default FServerInfo whose Address
    // is the widened host, IpAddress ntohl(inet_addr(host)) and one port atoi(port) is appended
    // to DirectServers (+0x150); true otherwise.
    FServerInfo* FindServer(unsigned int Id);       // .text:005abdb0
    // .text:005a9c30 -- false unless Server +0x28 and +0x98 are both non-zero; otherwise
    // CurrentServer = Server (FServerInfo::operator= inline), true. Caller: PageServerSelect's
    // connect (0x00572123).
    bool SetCurrentServer(FServerInfo const& Server);
    // .text:005ab4c0 -- with the internet list picked (DAT_00615b10) and no Gun yet: a
    // Always true. Callers: IntroFocus EnterState case 5 (0x00574bbe), PageServerSelect's failed
    // connect (0x0057227e).
    // .text:005ac240 -- the Gun connected (status 2) with a browser: +0x240 = 0 and, the first
    // time only (+0x23c == 0), browser slot 5 (0x65, 0, 0, 0, 0) and +0x23c + 1 -> true.
    // Otherwise +0x240 = 1 (when there is no connected browser) and false.
    bool RequestServerList();
    // .text:005ac2b0 -- LAN enumeration, list-server entries aging out (+0x3e: ping -1 after 5 s,
    // dropped after 30 s), then the direct-server queue +0x160 / +0x170 pinged five at a time.
    // .text:005ac9d0 -- the Gun's queue and Update, DispatchMsgs(-1), PingServers; true once a
    // second at most while +0x238 (list changed) is set, which it then clears.
    bool PumpServerList();
    // .text:005aca40 (RET 0xc) -- Out = every server Filter (may be null) accepts, then sorted
    // with Compare when it is not null.
    void GetFilteredServers(std::vector<FServerInfo*>& Out, FServerCompare Compare,
                            ServerFilter const* Filter);
    // .text:005ac010 (RET 4) -- erase the first +0x160 entry with +0x3d set that matches Server
    // (same +0x64 and Id when +0x64 is not empty, else same Address and Port when Port is not
    // zero); +0x25c - 1.
    void RemovePendingDirect(FServerInfo const& Server);
    // .text:005abde0 (RET 4) -- the same match over +0x170, any entry, no count change.
    void RemoveRetryDirect(FServerInfo const& Server);
    bool IsKnownLogin(FServerInfo const& Server) const;  // .text:005a9950
    unsigned int GetLoginTime(FServerInfo const& Server); // .text:005a9970
    void SetSelectCharacterName(wchar_t const* Name);    // The character list (+0x1b4) walks. Each walks from the head and returns the record, or
    // null at the end of the list -- except FindCharacterByName, which has no end test.
    CCharacterSet::CharacterInfo* FindCharacterByName(wchar_t const* Name); // .text:005aad30
    CCharacterSet::CharacterInfo* FindCharacterById(CHARACTER_ID const& CharId); // .text:005aace0
    CCharacterSet::CharacterInfo* FindRestartCharacter();                   // .text:005aad80
    CCharacterSet::CharacterInfo* FindAutoSaveCharacter();                  // .text:005aadb0
    // .text:005aade0 -- Factions (+0x1d8) emptied, then refilled with a copy of every NewChar
    // [Faction] record (NewChar::TheDB slot 4 ForEachFaction, callback LAB_005aaee0). Always
    // true. Callers: PageCharacterSelect Create (0x0056829e) / delete failure (0x00569e33),
    // PageCharacterSelectSingle Create (0x0056b510) / delete failure (0x0056c643), the
    // single-player start (0x00573bce).
    bool ReloadFactions();
    // .text:005ab0e0 -- &Factions (+0x1d8). Caller: PageCharacterSelect Update (0x0056aaa2).
    std::vector<FNewCharFaction>& GetFactions();
    // The [Login] auto-login pick by SelectCharacterName (+0x1e8), then SelectCharacter.
    bool SelectAutoCharacter();                                             // .text:005ab0f0
    // The record whose Id == CharId (CHARACTER_ID operator==), then SelectCharacter; with no
    // match SelectCharacter(0), i.e. false.
    bool SelectCharacterById(CHARACTER_ID const& CharId);                  // .text:005ab1f0
    // IServer::CharacterSelect, wait for the answer (+0x21c), then copy the record into the
    // player globals (character_select_equip.cpp) and its name into DAT_006732f0.
    bool SelectCharacter(CCharacterSet::CharacterInfo* Info);               // .text:005ab250
    // IClient slot 14 (LAB_005a8240): the CharacterSelect answer -- +0x21c = 1 and the
    // response fields (character_select_equip.cpp NotifyCharacterSelectComplete).
    void OnCharacterSelectResponse(unsigned int const* Response);           // .text:005ab380
    void LoadConfig(char const* IniPath);           // .text:005a82d0

    FServerInfo CurrentServer;                      // +0x94
    std::wstring ServerPassword;                    // +0x130 handed to IServer::Connect
    std::vector<FServerInfo> Servers;               // +0x140 searched by FindServer
    std::vector<FServerInfo> DirectServers;         // +0x150 copied into +0x160 on reset
    std::vector<FServerInfo> Field_0x160;           // +0x160
    std::vector<FServerInfo> Field_0x170;           // +0x170
    float Field_0x180;                              // +0x180 90.0f (DAT_005e64c0)
    unsigned char bConnected;                       // +0x184 set by OnConnectResponse
    std::wstring LoginName;                         // +0x188 L"SinglePlayer"
    std::wstring LoginPassword;                     // +0x198
    unsigned char bCreateAccount;                   // +0x1a8 SLoginInfo+0xc0
    float Field_0x1ac;                              // +0x1ac 50000.0f (DAT_005e64c4)
    unsigned char bLoginResponse;                   // +0x1b0 set by OnLoginResponse
    unsigned char LoginStatus;                      // +0x1b1 5 at construction, 3 = accepted
    OwnerList<CCharacterSet::CharacterInfo> Characters; // +0x1b4 filled by FUN_005aa9c0
    unsigned int Field_0x1c8;                       // +0x1c8 never written by this class
    unsigned int SaveFailureCount;                  // +0x1cc FUN_005aa9c0 (.text:005aac82)
    float Field_0x1d0;                              // +0x1d0 3000.0f (DAT_005e64c8)
    unsigned char bCharacterInfoArrived;            // +0x1d4
    // +0x1d8 -- a copy of every NewChar [Faction] record (0x50 bytes each, FNewCharFaction,
    // common_newchar.h), rebuilt by ReloadFactions (FUN_005aade0); element copy FUN_005af120,
    // destructor FUN_005af7f0. (Earlier notes called these list-server records; the GUN
    // reader FUN_005ab590 never writes +0x1d8.)
    std::vector<FNewCharFaction> Factions;          // +0x1d8
    wchar_t SelectCharacterName[24];                // +0x1e8 [Login] char (FUN_005ab3e0)
    float Field_0x218;                              // +0x218 3000.0f (DAT_005e64cc)
    unsigned char Field_0x21c;                      // +0x21c CharacterSelect answered (005ab385)
    unsigned char Field_0x238;                      // +0x238
    unsigned int Field_0x23c;                       // +0x23c
    unsigned char Field_0x240;                      // +0x240
    unsigned int Field_0x25c;                       // +0x25c
};

// .data:0067e7b8
extern CLoginMgr G_LoginMgr;

// Connect-state globals next to the context in retail .data.
extern bool G_bServerDisconnected;   // DAT_0067ecbe
extern bool G_bServerConnected;      // DAT_0067ecbf
extern bool G_bCommandLineG;         // DAT_0067ecc0 ("+G", main.cpp)
extern IServer* G_Server;            // DAT_0067ecd0
extern void* G_ChatServer;           // DAT_0067ecd4
extern long G_ConnectResult;         // DAT_0067ea50 (HandleConnectError)
extern bool G_bWaitingForServer;     // DAT_0067ea54
extern char G_LocalServerDll[32];    // .data:00615aec "Server.dll", [Freelancer] local_server

// The LAN / INTERNET pick of TypeSelect's multiplayer prompt (0x00566d6b..0x00566d7a): the
// first is set to 1, the second to (choice == INTERNET). Readers, none ported yet:
// FUN_005ab4c0 and 0x0056ec35 (DAT_00615b10).
extern unsigned char G_bEnumerateLanHosts;  // DAT_00615b18, initially 1
extern unsigned char G_bInternetServerList; // DAT_00615b10, initially 1

// FUN_005a89b0 -- pump the server until *bResponse is set, the connection drops or the
// timeout (SpTimeout in single player, MpTimeout otherwise) runs out. 1 = response,
// 0 = timeout / no server / disconnected, 2 = the operation was cancelled (MP), 4 / 5 / 6 =
// Retained legacy argument position: MpTimeout is ignored by the local transport.
int WaitForServerResponse(unsigned char* bResponse, float MpTimeout, float SpTimeout);
