// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "login_mgr.h"
#include "playtest_trace.h"
#include "msvcrt_compat.h" // MsvcrtAtoi/MsvcrtWtoi: retail MSVCRT.DLL wraps mod 2^32, the UCRT saturates

#include "character_select_equip.h" // ApplyCharacterSelectEquipFields (FUN_005ab250 tail)
#include "common_ini.h"
#include "common_misc.h"   // ParseGUID
#include "common_server.h" // IServer
#include "dacom.h"         // FDUMP
#include "globals.h"       // g_client.packed_version (DAT_0067ecb8)
#include "perf_options.h"  // GetPerfOptionSlot (FUN_005b3510)
#include "player_spawn.h"  // DAT_00673344
#include "server_filter.h" // ServerFilter::Match (GetFilteredServers)
#include "vc6_sort.h"      // Vc6Sort::Sort (GetFilteredServers' inlined VC6 std::sort)

#include <algorithm>
#include <malloc.h>        // _alloca (ReadRegHexString)
#include <mmsystem.h>      // timeGetTime
#include <stdio.h>
#include <time.h>          // time (SaveLogin)
#include <stdlib.h>        // atoi, _wtoi, wcstombs (Read)
#include <string.h>
#include <wchar.h>

// .data:0067e7b8 -- constructed by the static initializer .text:005a81c0, destroyed through
// the atexit thunk LAB_005a81e0 (`MOV ECX,0067e7bc; JMP FUN_005a9040`).
CLoginMgr G_LoginMgr;

bool G_bServerDisconnected = false; // DAT_0067ecbe
bool G_bServerConnected = false;    // DAT_0067ecbf

// Retained for the unreachable server-browser page.
unsigned char G_bEnumerateLanHosts = 1;   // DAT_00615b18
unsigned char G_bInternetServerList = 1;  // DAT_00615b10

namespace
{
    char const kLoginMgrSource[] = "E:\\FL\\Scratch\\Source\\Client\\LoginMgr.cpp";

    // LAB_005aaee0 (cdecl) -- ForEachFaction's callback: the record pushed onto the vector the
    // context points at (the VC6 insert(end, 1, record) inline: grow to size + max(size, 1)
    // when full, FUN_005af120 copies), then true -- the walk always goes on. The id is not read.
    bool __cdecl PushFactionRecord(unsigned /*NicknameId*/, FNewCharFaction const* Faction,
                                   void* Context)
    {
        static_cast<std::vector<FNewCharFaction>*>(Context)->push_back(*Faction);
        return true;
    }
}

// Inline in the CLoginMgr constructor for +0x94 (.text:005a8c14-005a8ce2).
FServerInfo::FServerInfo()
    : IpAddress(-1)
    , Port(0)
    , Field_0x28(0)
    , Ping(-2)
    , LastResponseTime(0)
    , Field_0x34(0)
    , ResponseCount(0)
    , Field_0x3c(0)
    , Field_0x3d(0)
    , Field_0x3e(0)
    , Field_0x40(0)
    , PlayerCount(0)
    , MaxPlayers(0)
    , Version(0)
    , Id(0)
    , bPassword(0)
    , Field_0x95(1)
    , Field_0x96(1)
    , Field_0x98(0)
{
}

// .text:005a8be0
CLoginMgr::CLoginMgr()
    : Field_0x180(90.0f)            // DAT_005e64c0 = 42B40000h
    , bConnected(0)
    , LoginName(L"SinglePlayer")    // .rdata:005e3094
    , bCreateAccount(0)
    , Field_0x1ac(50000.0f)         // DAT_005e64c4 = 47435000h
    , bLoginResponse(0)
    , LoginStatus(5)
    , Field_0x1c8(0)
    , SaveFailureCount(0)
    , Field_0x1d0(3000.0f)          // DAT_005e64c8 = 453B8000h
    , bCharacterInfoArrived(0)
    , Field_0x218(3000.0f)          // DAT_005e64cc = 453B8000h
    , Field_0x21c(0)
    , Field_0x238(0)
    , Field_0x23c(0)
    , Field_0x240(0)
    , Field_0x25c(0)
{
    SelectCharacterName[0] = L'\0'; // .text:005a8efb `MOV word ptr [ESI+0x1e8],BX`
    // Field_0x1c8 / SaveFailureCount: the constructor does not write them; the retail object
    // is static and therefore zero-initialised.
}

// .text:005a96b0 (RET 4, the copy is built in the caller's slot).
std::wstring CLoginMgr::GetLoginName() const
{
    return LoginName;
}

// .text:005a9800 -- FUN_005a96b0's body on +0x198 (the two diff only in the offset).
std::wstring CLoginMgr::GetLoginPassword() const
{
    return LoginPassword;
}

// .text:005684a0 (RET 4) -- FServerInfo's copy constructor inlined on +0x94.
FServerInfo CLoginMgr::GetCurrentServer() const
{
    return CurrentServer;
}

// .text:005a9040 (the atexit thunk) / .text:005a8f20 (deleting destructor). Member
CLoginMgr::~CLoginMgr()
{
    ResetServerLists();          // .text:005a907b FUN_005abc80
    bLoginResponse = 0;          // .text:005a9088
    bCharacterInfoArrived = 0;   // .text:005a908e
    Field_0x21c = 0;             // .text:005a9094
}

// .text:005a9990
int CLoginMgr::Connect(bool bDisconnectFirst)
{
    // .text:005a99b5-005a9a0a: copies of Name and Address are built and destroyed unused.
    if (bDisconnectFirst && bConnected && GetPlayerConnectionId() != 0)
    {
        G_Server->DisConnect(GetPlayerConnectionId(), EFLConnection::NONE); // +0x40
        G_bServerDisconnected = false;
        G_bServerConnected = false;
        bConnected = 0;
        bLoginResponse = 0;
        bCharacterInfoArrived = 0;
        Characters.free();          // FUN_005ae7a0
        Field_0x21c = 0;
    }

    bConnected = 0;                 // .text:005a9a7b

    SetupSinglePlayer();
    G_Server->Connect("localpass", nullptr);

    return WaitForServerResponse(&bConnected, 5.0f, 60.0f);
}

// .text:005a9c10 -- IClient slot 11 (LAB_005a81f0) after it sets DAT_0067ecbf.
void CLoginMgr::OnConnectResponse(unsigned int ClientId)
{
    SetPlayerConnectionId(ClientId);
    bConnected = 1;
}

// .text:005aa210
bool CLoginMgr::SetupSinglePlayer()
{
    if (bConnected)
    {
        return false;
    }

    CurrentServer.Address = L"localpass";          // .rdata:005e65b8
    CurrentServer.IpAddress = -1;
    CurrentServer.Field_0x28 = 1;
    CurrentServer.Ping = 0;
    CurrentServer.PlayerCount = 0;
    CurrentServer.MaxPlayers = 1;
    CurrentServer.Field_0x98 = 2;
    CurrentServer.Version = g_client.packed_version; // DAT_0067ecb8
    CurrentServer.Name = L"";                       // .rdata:005c8ce0
    CurrentServer.Field_0x54 = L"";
    CurrentServer.Field_0x74 = "";                  // .rdata:005c865c

    // .text:005aa3a9-005aa432: the body of FUN_005abc80, inlined.
    ResetServerLists();
    return true;
}

// .text:005aa440
bool CLoginMgr::Logout()
{
    if (GetPlayerConnectionId() != 0)
    {
        G_Server->DisConnect(GetPlayerConnectionId(), EFLConnection::NONE); // +0x40
        G_bServerDisconnected = false;
        G_bServerConnected = false;
        bConnected = 0;
        bLoginResponse = 0;
        bCharacterInfoArrived = 0;
        Characters.free();          // inlined OwnerList::free (.text:005aa47f-005aa4ef)
        Field_0x21c = 0;
    }
    return true;
}

// .text:005aa510
int CLoginMgr::Login()
{
    if (!bConnected)
    {
        return 0;
    }

    bLoginResponse = 0;

    SLoginInfo Info = {};
    Info.CreateFlag = bCreateAccount;                      // byte at +0xc0
    wcsncpy(Info.AccountName, LoginName.c_str(), 0x28);
    wcsncpy(Info.Field_0xA0, LoginPassword.c_str(), 0x10);
    Info.AccountName[0x27] = L'\0';                        // word at +0x4e
    Info.Field_0xA0[0x0f] = L'\0';                         // word at +0xbe
    G_Server->Login(Info, GetPlayerConnectionId());        // +0x48

    int const Result = WaitForServerResponse(&bLoginResponse, 5.0f, 60.0f);
    if (Result != 1 || LoginStatus != 3)
    {
        return 0;
    }

    if (G_Server == nullptr)
    {
        return Result;
    }

    // +0x15c ReqDifficultyScale: 0 under "+G", else perf-option slot 6.
    float const Scale = G_bCommandLineG ? 0.0f : GetPerfOptionSlot(6);
    G_Server->ReqDifficultyScale(Scale, GetPlayerConnectionId());
    return Result;
}

// .text:005aa660 -- IClient slot 12 (LAB_005a8210 jumps here with both arguments).
void CLoginMgr::OnLoginResponse(unsigned int Unused, unsigned char const* Status)
{
    (void)Unused;
    LoginStatus = *Status;
    bLoginResponse = 1;
}

// .text:005aa680
int CLoginMgr::RequestCharacterInfo()
{
    playtest::SlowScope timing("client_request_character_info");
    if (G_Server == nullptr)
    {
        return 0;
    }

    bCharacterInfoArrived = 0;
    Characters.free();              // inlined OwnerList::free (.text:005aa6a3-005aa70f)
    G_Server->CharacterInfoReq(GetPlayerConnectionId(), false); // +0x4c
    return WaitForServerResponse(&bCharacterInfoArrived, 5.0f, 60.0f);
}

// .text:005aa8f0 (RET 4). The same inlined OwnerList::free as RequestCharacterInfo
// (.text:005aa913-005aa980, instruction for instruction), then IServer::DestroyCharacter and
// the wait on +0x1d4 (FUN_005a89b0(&+0x1d4, 5.0f, 60.0f)).
int CLoginMgr::DestroyCharacter(CHARACTER_ID const& CharId)
{
    if (G_Server == nullptr)
    {
        return 0;
    }

    bCharacterInfoArrived = 0;
    Characters.free();
    G_Server->DestroyCharacter(CharId, GetPlayerConnectionId()); // +0x5c
    return WaitForServerResponse(&bCharacterInfoArrived, 5.0f, 60.0f);
}

// .text:005aa750 (RET 4).
int CLoginMgr::CreateNewCharacter(SCreateCharacterInfo const& Info)
{
    // 0x005aa751..0x005aa765: no server -> 0.
    if (G_Server == nullptr)
    {
        return 0;
    }

    // 0x005aa769..0x005aa7dd: +0x1d4 = 0 and the inlined OwnerList::free (the same body as
    // RequestCharacterInfo's).
    bCharacterInfoArrived = 0;
    Characters.free();
    // 0x005aa7e3..0x005aa7f6: IServer slot 22 (+0x58) with the client id DAT_00673344.
    G_Server->CreateNewCharacter(Info, GetPlayerConnectionId());
    // 0x005aa7f9..0x005aa808: FUN_005a89b0(&+0x1d4, 5.0f, 60.0f).
    int Result = WaitForServerResponse(&bCharacterInfoArrived, 5.0f, 60.0f);

    // 0x005aa80d..0x005aa821: no answer (the byte at +0x1d4), or an answer that brought
    // characters (+0x1b8, the list head) -> the wait's result.
    if (bCharacterInfoArrived == 0 || Characters.get_head() != nullptr)
    {
        return Result;
    }

    // 0x005aa827..0x005aa836: the server re-tested; gone -> 0.
    if (G_Server == nullptr)
    {
        return 0;
    }

    // 0x005aa839..0x005aa8b5: RequestCharacterInfo's body inlined (+0x1d4 = 0, the list freed,
    // IServer slot 19 +0x4c (client id, false), FUN_005a89b0(&+0x1d4, 5.0f, 60.0f)).
    bCharacterInfoArrived = 0;
    Characters.free();
    G_Server->CharacterInfoReq(GetPlayerConnectionId(), false);
    Result = WaitForServerResponse(&bCharacterInfoArrived, 5.0f, 60.0f);
    // 0x005aa8da..0x005aa8df: 1 -> 4.
    if (Result == 1)
    {
        Result = 4;
    }
    return Result;
}

// .text:005aaca0 (RET 4). Walk from the head (+0x1b8) counting nodes; the node at Index gives
// its data (+0x08), a list shorter than Index + 1 gives null.
CCharacterSet::CharacterInfo* CLoginMgr::CharacterAt(int Index)
{
    MetaNode<CCharacterSet::CharacterInfo>* Node = nullptr;
    int Count = 0;
    while (Characters.traverse(Node, true))
    {
        if (Count == Index)
        {
            return Node->Data;
        }
        Count = Count + 1;
    }
    return nullptr;
}

// .text:005a9300 -- FUN_005abc80's body, then three flags.
void CLoginMgr::Reset()
{
    ResetServerLists();
    bLoginResponse = 0;
    bCharacterInfoArrived = 0;
    Field_0x21c = 0;
}

// .text:005abc80
void CLoginMgr::ResetServerLists()
{
    // erase(begin, end) through FUN_005ad910: the three lists end up empty.
    Servers.clear();
    Field_0x160.clear();
    Field_0x170.clear();
    Field_0x25c = 0;

    // .text:005abd80: clear +0x3d on the source entry, then insert a copy at the end of
    // +0x160 (FUN_005adfc0(end, 1, entry)).
    for (size_t Index = 0; Index < DirectServers.size(); ++Index)
    {
        DirectServers[Index].Field_0x3d = 0;
        Field_0x160.push_back(DirectServers[Index]);
    }
}

// .text:005abdb0
FServerInfo* CLoginMgr::FindServer(unsigned int Id)
{
    for (size_t Index = 0; Index < Servers.size(); ++Index)
    {
        if (Servers[Index].Id == Id)
        {
            return &Servers[Index];
        }
    }
    return nullptr;
}

// .text:005a9c30
bool CLoginMgr::SetCurrentServer(FServerInfo const& Server)
{
    if (Server.Field_0x28 == 0 || Server.Field_0x98 == 0)
        return false;
    // .text:005a9c4c..005a9e87: FServerInfo::operator= (FUN_005a9ea0) inline into +0x94.
    CurrentServer = Server;
    return true;
}

// .text:005ac240
bool CLoginMgr::RequestServerList()
{
    return false;
}

namespace
{
    // The two lookups PingServers spells inline (0x005ac423..0x005ac471 and
    // 0x005ac5a0..0x005ac5e9): the list-server entry with Entry's +0x64 text and Id, or null.
    // Only asked when that text is not empty.
    FServerInfo* FindServerByKey(std::vector<FServerInfo>& Servers, FServerInfo const& Entry)
    {
        for (size_t Index = 0; Index < Servers.size(); ++Index)
        {
            if (Servers[Index].Field_0x64 == Entry.Field_0x64 && Servers[Index].Id == Entry.Id)
                return &Servers[Index];
        }
        return nullptr;
    }

    // The match RemovePendingDirect / RemoveRetryDirect share (0x005abe00..0x005abe46).
    bool IsSameDirectServer(FServerInfo const& Entry, FServerInfo const& Server)
    {
        if (!Entry.Field_0x64.empty() && Entry.Field_0x64 == Server.Field_0x64 &&
            Entry.Id == Server.Id)
            return true;
        if (Entry.Port != 0 && Entry.Address == Server.Address && Entry.Port == Server.Port)
            return true;
        return false;
    }
}

// .text:005ac9d0
bool CLoginMgr::PumpServerList()
{
    return false;
}

// .text:005aca40
void CLoginMgr::GetFilteredServers(std::vector<FServerInfo*>& Out, FServerCompare Compare,
                                   ServerFilter const* Filter)
{
    Out.clear();
    size_t const Count = Servers.size();
    Out.reserve(Count);
    for (size_t Index = 0; Index < Count; ++Index)
    {
        FServerInfo* const Server = &Servers[Index];
        if (Filter == nullptr || Filter->Match(*Server))
            Out.push_back(Server);
    }
    // 0x005acb92..0x005acca6: no comparator (EBX) -> unsorted; else VC6 std::sort inlined
    // (FUN_005affc0 / FUN_005b0060 / FUN_005b00d0 / FUN_005afea0), which vc6_sort.h ports so
    // that servers with equal keys keep retail's order.
    if (Compare != nullptr)
        Vc6Sort::Sort(Out.data(), Out.data() + Out.size(), Compare);
}

// .text:005ac010
void CLoginMgr::RemovePendingDirect(FServerInfo const& Server)
{
    for (size_t Index = 0; Index < Field_0x160.size(); ++Index)
    {
        FServerInfo const& Entry = Field_0x160[Index];
        if (Entry.Field_0x3d != 0 && IsSameDirectServer(Entry, Server))
        {
            Field_0x160.erase(Field_0x160.begin() + Index);
            --Field_0x25c;
            return;
        }
    }
}

// .text:005abde0
void CLoginMgr::RemoveRetryDirect(FServerInfo const& Server)
{
    for (size_t Index = 0; Index < Field_0x170.size(); ++Index)
    {
        if (IsSameDirectServer(Field_0x170[Index], Server))
        {
            Field_0x170.erase(Field_0x170.begin() + Index);
            return;
        }
    }
}

// .text:005a9950
bool CLoginMgr::IsKnownLogin(FServerInfo const& Server) const
{
    return false;
}

// .text:005a9970
unsigned int CLoginMgr::GetLoginTime(FServerInfo const& Server)
{
    return 0;
}

// .text:005ab3e0 -- an unbounded wcscpy into the 24-character buffer, as retail.
void CLoginMgr::SetSelectCharacterName(wchar_t const* Name)
{
    wcscpy(SelectCharacterName, Name);
}

// .text:005aad30 (RET 4). wcscmp of each record's Name (+0x204; the _Nullstr when empty)
// against Name. There is no end-of-list test: the step past the tail reads node 0
// (.text:005aad4e / 005aad50), as retail does.
CCharacterSet::CharacterInfo* CLoginMgr::FindCharacterByName(wchar_t const* Name)
{
    MetaNode<CCharacterSet::CharacterInfo>* Node = nullptr;
    for (;;)
    {
        Characters.traverse(Node, true);
        if (wcscmp(Node->Data->Name.c_str(), Name) == 0)
        {
            return Node->Data;
        }
    }
}

// .text:005aace0 (RET 4) -- the first record whose key equals CharId (COMMON operator==), else
// null. The walk starts at the list head +0x1b8 and follows each node's next.
CCharacterSet::CharacterInfo* CLoginMgr::FindCharacterById(CHARACTER_ID const& CharId)
{
    MetaNode<CCharacterSet::CharacterInfo>* Node = nullptr;
    while (Characters.traverse(Node, true))
    {
        if (Node->Data->Id == CharId)
        {
            return Node->Data;
        }
    }
    return nullptr;
}

// .text:005aad80 -- the first record with +0x200 (bIsRestart) set.
CCharacterSet::CharacterInfo* CLoginMgr::FindRestartCharacter()
{
    MetaNode<CCharacterSet::CharacterInfo>* Node = nullptr;
    while (Characters.traverse(Node, true))
    {
        if (Node->Data->bIsRestart != 0)
        {
            return Node->Data;
        }
    }
    return nullptr;
}

// .text:005aadb0 -- the first record with +0x201 (bIsAutoSave) set.
CCharacterSet::CharacterInfo* CLoginMgr::FindAutoSaveCharacter()
{
    MetaNode<CCharacterSet::CharacterInfo>* Node = nullptr;
    while (Characters.traverse(Node, true))
    {
        if (Node->Data->bIsAutoSave != 0)
        {
            return Node->Data;
        }
    }
    return nullptr;
}

// .text:005aade0.
bool CLoginMgr::ReloadFactions()
{
    // 0x005aade4..0x005aaeb9: erase(begin, end) inline -- nothing to move down (the copy loop
    // runs from end to end), every record destroyed (FUN_005af7f0), end = begin.
    Factions.clear();
    // 0x005aaebc..0x005aaecc: NewChar::TheDB slot 4 (+0x10) with LAB_005aaee0 and &Factions;
    // its result is not read.
    NewChar::TheDB->ForEachFaction(PushFactionRecord, &Factions);
    return true; // 0x005aaed2
}

// .text:005ab0e0 -- LEA EAX,[ECX+0x1d8]; RET.
std::vector<FNewCharFaction>& CLoginMgr::GetFactions()
{
    return Factions;
}

// .text:005ab0f0. Reached from FUN_005b20a0 (the [Login] auto-login, 005b2146).
bool CLoginMgr::SelectAutoCharacter()
{
    MetaNode<CCharacterSet::CharacterInfo>* Found = nullptr; // EBP
    MetaNode<CCharacterSet::CharacterInfo>* Node = nullptr;  // ESI
    while (Characters.traverse(Node, true))
    {
        if (!SinglePlayer())
        {
            // .text:005ab123..005ab14c: the first record whose name _wcsicmp-matches.
            if (_wcsicmp(Node->Data->Name.c_str(), SelectCharacterName) != 0)
            {
                continue;
            }
            Found = Node;
            break;
        }

        // .text:005ab169: single player. [Login] char = "AutoSave" (DAT_005e65cc) picks the
        // first autosave record.
        if (_wcsicmp(SelectCharacterName, L"AutoSave") == 0)
        {
            if (Node->Data->bIsAutoSave == 0)
            {
                continue;
            }
            Found = Node;
            break;
        }

        // .text:005ab195..005ab1dd: otherwise every record with the name is a candidate; the
        // first one is kept unless it is an autosave and a later non-autosave record matches.
        if (_wcsicmp(Node->Data->Name.c_str(), SelectCharacterName) != 0)
        {
            continue;
        }
        if (Found != nullptr)
        {
            if (Found->Data->bIsAutoSave == 0)
            {
                continue;
            }
            if (Node->Data->bIsAutoSave != 0)
            {
                continue;
            }
        }
        Found = Node;
    }

    // .text:005ab14e..005ab15e / 005ab1e2.
    if (Found == nullptr)
    {
        return false;
    }
    return SelectCharacter(Found->Data);
}

// .text:005ab1f0 (RET 4).
bool CLoginMgr::SelectCharacterById(CHARACTER_ID const& CharId)
{
    MetaNode<CCharacterSet::CharacterInfo>* Node = nullptr;
    while (Characters.traverse(Node, true))
    {
        if (Node->Data->Id == CharId) // ??8@YA_NABUCHARACTER_ID@@0@Z
        {
            return SelectCharacter(Node->Data);
        }
    }
    return SelectCharacter(nullptr); // .text:005ab23c
}

// .text:005ab250 (RET 4).
bool CLoginMgr::SelectCharacter(CCharacterSet::CharacterInfo* Info)
{
    if (Info == nullptr)
    {
        return false;
    }
    Field_0x21c = 0;
    G_Server->CharacterSelect(Info->Id, GetPlayerConnectionId()); // +0x50
    WaitForServerResponse(&Field_0x21c, 5.0f, 60.0f);              // FUN_005a89b0
    if (Field_0x21c == 0)
    {
        return false;
    }
    // .text:005ab29c..005ab36d: the record into the player globals, then its name into
    // DAT_006732f0 (character_select_equip.cpp).
    ApplyCharacterSelectEquipFields(Info);
    return true;
}

// .text:005ab380 (RET 4), reached from IClient slot 14 (LAB_005a8240).
void CLoginMgr::OnCharacterSelectResponse(unsigned int const* Response)
{
    Field_0x21c = 1;
    NotifyCharacterSelectComplete(Response);
}

// .text:005a82d0 (cdecl; the first argument, the command line, is not read). The server
// module name goes to G_LocalServerDll, the rest into the context.
void CLoginMgr::LoadConfig(char const* IniPath)
{
    INI_Reader Reader;
    if (!Reader.open(IniPath, false))
        return;
    while (Reader.read_header())
    {
        if (!Reader.is_header("Login"))
            continue;
        while (Reader.read_value())
        {
            if (Reader.is_value("name"))
                LoginName = Reader.get_value_wstring();
            else if (Reader.is_value("pwd"))
                LoginPassword = Reader.get_value_wstring();
            else if (Reader.is_value("char"))
                SetSelectCharacterName(Reader.get_value_wstring());
        }
    }
}
