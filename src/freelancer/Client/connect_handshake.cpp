// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "connect_handshake.h"

#include "client_frame_tick.h"    // BeginClientRenderFrame / EndClientRenderFrame
#include "common_server.h"        // IServer
#include "common_misc.h"          // SinglePlayer
#include "common_timing.h"        // Timing::read
#include "globals.h"              // PumpMessages, GetClientFrameTimeCapped
#include "hud_command_dispatch.h" // HudPostCommand (FUN_005763b0)
#include "login_mgr.h"
#include "menu_enter_state.h"     // FUN_00564b10 / FUN_00564b20
#include "server_connect.h"       // ShutdownServerConnection (FUN_005a8260)
#include "nn_blocking_dialog.h"   // FUN_00474520 / FUN_00474590
#include "nn_network_operation.h" // FUN_00473ad0 / FUN_00473b60 / FUN_00473be0
#include "win3d.h"                // Win3DUpdateAll / Win3DDrawAll

// Retail .data:0067ea50 -- the DirectPlay connect HRESULT HandleConnectError records; zeroed
// and polled by WaitForServerResponse.
long G_ConnectResult = 0;

// Retail .data:0067ea54 -- 1 while WaitForServerResponse runs. Nothing in freelancer.exe
// reads it (XREF: 005a89bb / 005a8b6a / 005a8b83 / 005a8bc8, all writes).
bool G_bWaitingForServer = false;

// Retail .text:005a8760 HandleConnectError.


// Retail .text:005a89b0 (cdecl).
int WaitForServerResponse(unsigned char* bResponse, float MpTimeout, float SpTimeout)
{
    (void)MpTimeout;
    G_bWaitingForServer = true;
    float const StartTime = static_cast<float>(Timing::read());
    while (*bResponse == 0 && !G_bServerDisconnected && G_Server != nullptr)
    {
        G_Server->Update();
        if (static_cast<double>(SpTimeout) < Timing::read() - static_cast<double>(StartTime))
            break;
    }
    G_bWaitingForServer = false;
    return *bResponse != 0 && !G_bServerDisconnected ? 1 : 0;
}
