// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "retail_layout.h"

#pragma once

// Public ABI of ReadFile.dll -- the DACOM FileSystem component (DOS / UTF / MEM)
// and SearchPath. Every module that touches game data calls through this; it is
// declared here and nowhere else (docs/re/cross_dll_protocol.md).

#include "dacom.h"

#include <cstddef>
#include <cstdint>

// Native opaque tokens; sizes, seek positions and UTF disk offsets remain DWORDs.
using FFileHandle = std::intptr_t;
using FFileLockedCallback = int (__stdcall*)(std::uintptr_t, std::uintptr_t);
constexpr FFileHandle InvalidFileHandle = -1;

// Digital Anvil FileSystem AGGDESC (size 0x30 or 0x34). DALib::OpenData / ReadFile.dll.c.
struct FFileSystemDesc
{
    unsigned long Size;              // +0x00  0x30 or 0x34
    const char* ComponentName;       // +0x04  "FileSystem"
    union { const char* Implementation; const char* BackendName; };      // +0x08  "DOS" / "UTF" / "MEM"
    union { const char* Path; const char* DataPath; };                // +0x0C
    union { unsigned long Access; unsigned long Field10; };            // +0x10  GENERIC_READ 0x80000000
    union { unsigned long ShareMode; unsigned long Field14; };         // +0x14  FILE_SHARE_READ
    union { void* Security; void* Field18; };                  // +0x18
    union { unsigned long Creation; unsigned long Field1C; };          // +0x1C  OPEN_EXISTING 3
    union { unsigned long Flags; unsigned long Field20; };             // +0x20  0x08000080
    union { void* TemplateFile; void* Field24; };              // +0x24
    union { IDAComponent* Parent; IDAComponent* Field28; };            // +0x28
    union { FFileHandle Extra; FFileHandle Field2C; };             // +0x2C
    unsigned long Field30;           // +0x30  0xFFFFFFFF when Size==0x34
    void* MemBuffer;                 // +0x34  MEM size 0x40 only (FUN_06b777f0)
    unsigned long MemSize;           // +0x38
    unsigned long MemFlags;          // +0x3C  bit0=wrap pointer, bit1=flag+1
};

constexpr unsigned long FileSystemDescBaseSize = static_cast<unsigned long>(offsetof(FFileSystemDesc, Field30));
constexpr unsigned long FileSystemDescExtendedSize = static_cast<unsigned long>(offsetof(FFileSystemDesc, MemBuffer));

// Callers fill `Size` (0x30 / 0x34 for DOS and UTF, 0x40 for MEM) and the callee reads
// only that much, so the DOS-sized prefix layout is the invariant that matters.
RETAIL_LAYOUT_ASSERT(offsetof(FFileSystemDesc, Field30) == 0x30, "DOS/UTF desc prefix is 0x34");
RETAIL_LAYOUT_ASSERT(sizeof(FFileSystemDesc) == 0x40, "MEM tail extends the desc to 0x40");

// File-system instances also expose their component factory.
struct IFileSystem : IComponentFactory
{
    virtual int DACOM_API CloseFile(FFileHandle Handle) = 0;                          // +0x10
    virtual int DACOM_API Read(FFileHandle Handle, void* Buffer, unsigned long Size,
                               unsigned long* BytesRead, const OVERLAPPED* Extra) = 0;      // +0x14
    virtual int DACOM_API Write(FFileHandle Handle, const void* Buffer, unsigned long Size,
                                 unsigned long* BytesWritten, const OVERLAPPED* PositionOverride) = 0; // formerly Slot18
    virtual int DACOM_API RejectOperation1C(unsigned long A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4) = 0; // formerly Slot1C; TODO: original operation contract.
    virtual int DACOM_API SeekFile(FFileHandle Handle, unsigned long OffLow, unsigned long* OffHighOut,
                                  unsigned long Origin) = 0; // formerly Slot20
    virtual int DACOM_API SetEndOfFile(FFileHandle A1) = 0; // formerly Slot24
    virtual unsigned long DACOM_API GetSize(FFileHandle Handle, unsigned long* HighOut) = 0; // +0x28
    virtual int DACOM_API ReturnOne2C(unsigned long A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4, unsigned long A5) = 0; // formerly Slot2C; TODO: original operation contract.
    virtual int DACOM_API ReturnOne30(unsigned long A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4, unsigned long A5) = 0; // formerly Slot30; TODO: original operation contract.
    virtual int DACOM_API GetFileTimes(FFileHandle Handle, FILETIME* CreationOut, FILETIME* AccessOut,
                                  FILETIME* WriteOut) = 0; // formerly Slot34
    virtual int DACOM_API RejectOperation38(unsigned long A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4) = 0; // formerly Slot38; TODO: original operation contract.
    virtual FFileHandle DACOM_API CreateMapping(FFileHandle A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4, unsigned long A5, unsigned long A6) = 0; // formerly Slot3C
    virtual FFileHandle DACOM_API MapFileView(FFileHandle A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4, unsigned long A5) = 0; // formerly Slot40
    virtual int DACOM_API UnmapFileView(FFileHandle A1) = 0; // formerly Slot44
    virtual FFileHandle DACOM_API FindFirst(const char* Pattern, WIN32_FIND_DATAA* FindData) = 0; // formerly Slot48
    virtual int DACOM_API FindNext(FFileHandle Handle, WIN32_FIND_DATAA* FindData) = 0; // formerly Slot4C
    virtual int DACOM_API FindClose(FFileHandle Handle) = 0; // formerly Slot50
    virtual int DACOM_API RejectOperation54(const char* Name, unsigned long Extra) = 0; // formerly Slot54; TODO: original operation contract.
    virtual int DACOM_API RejectOperation58(unsigned long A1) = 0; // formerly Slot58; TODO: original operation contract.
    virtual int DACOM_API GetCurrentPath(unsigned long MaxChars, char* Out) = 0;        // +0x5C
    virtual int DACOM_API OpenNode(const char* Name) = 0;                               // +0x60
    virtual int DACOM_API RejectOperation64(unsigned long A1) = 0; // formerly Slot64; TODO: original operation contract.
    virtual int DACOM_API RejectOperation68(unsigned long A1, unsigned long A2, unsigned long A3) = 0; // formerly Slot68; TODO: original operation contract.
    virtual int DACOM_API RejectOperation6C(unsigned long A1, unsigned long A2) = 0; // formerly Slot6C; TODO: original operation contract.
    virtual int DACOM_API GetPathAttributes(const char* Path) = 0; // formerly Slot70
    virtual int DACOM_API RejectOperation74(unsigned long A1, unsigned long A2) = 0; // formerly Slot74; TODO: original operation contract.
    virtual int DACOM_API GetFileSystemError() = 0; // formerly Slot78
    virtual FFileHandle DACOM_API OpenByDesc(FFileSystemDesc* Desc) = 0;                        // +0x7C
    virtual int DACOM_API GetFilePosition(FFileHandle Handle, unsigned long* HighOut) = 0; // formerly Slot80
    virtual void DACOM_API GetFileSysPath(char* Out, unsigned long MaxChars) = 0;       // +0x84
    virtual int DACOM_API GetAccessFlags() = 0; // formerly Slot88
    virtual int DACOM_API GetParentFileSystem(IFileSystem** Out) = 0; // formerly Slot8C
    virtual int DACOM_API FailOperation90(unsigned long A1, unsigned long A2) = 0; // formerly Slot90; TODO: original operation contract.
    virtual int DACOM_API FailOperation94(unsigned long A1, unsigned long A2) = 0; // formerly Slot94; TODO: original operation contract.
    virtual int DACOM_API FailOperation98(unsigned long A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4, unsigned long A5) = 0; // formerly Slot98; TODO: original operation contract.
    virtual int DACOM_API FailOperation9C(unsigned long A1, unsigned long A2, unsigned long A3,
                                 unsigned long A4, unsigned long A5) = 0; // formerly Slot9C; TODO: original operation contract.
    virtual int DACOM_API InvokeLockedCallback(std::uintptr_t A1, FFileLockedCallback A2, std::uintptr_t A3) = 0; // formerly SlotA0
    virtual int DACOM_API ResolvePath(char* Dest, const char* Src,
                                 unsigned long DestChars) = 0; // formerly SlotA4
};

// Access to a memory file system's underlying buffer.
struct IDataBuffer : IDAComponent
{
    virtual GENRESULT DACOM_API GetBuffer(void** OutPtr, unsigned long* OutSize) = 0; // +0x0C
};

struct ISearchPath : IComponentFactory
{
    virtual int DACOM_API SetPath(const char* PathList) = 0;                            // +0x10
    virtual int DACOM_API GetPath(char* Dest, unsigned long MaxChars) = 0; // formerly Slot14
};
