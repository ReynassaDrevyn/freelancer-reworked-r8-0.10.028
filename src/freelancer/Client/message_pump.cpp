#include "ui/PlayerMenus.h"
#include "input_router.h"
#include "dev/DevOverlay.h"
// Freelancer Decomp: a reimplementation of the Freelancer (2003) game client and engine,
// faithful to the behaviour of the original game.
// This file was reconstructed by reverse engineering the binaries of Freelancer 1.1,
// developed by Digital Anvil.
// Author: Giperion.

#include "globals.h"
#include "input_manager.h"
#include "menu_keymap_config.h" // KeyMapRouteInputMessage (FUN_00577850)

#include "imeui.h"
#include "nn_pause.h"

#include <windows.h>

// FUN_005b0b60 (.text:005b0b60-005b0c20), cdecl(int* ExitCode): drain the queue with
// PeekMessage(PM_NOREMOVE) + GetMessage. A hot key IMEFocus claims, or a message the menu
// accelerator router (FUN_00577850) consumes, skips Translate/Dispatch. WM_QUIT stores its
// wParam through ExitCode (no null check, 0x005b0c18) and returns false.
bool PumpMessages(int* exit_code)
{
    // 0x005b0b69: FUN_0041ef20 drains the DirectInput mouse queue first.
    ClientInputBeginFrame();
    MouseDispatchEvents();
    MSG Msg;
    while (PeekMessageA(&Msg, nullptr, 0, 0, PM_NOREMOVE))
    {
        if (!GetMessageA(&Msg, nullptr, 0, 0))
        {
            *exit_code = static_cast<int>(Msg.wParam);
            return false;
        }

        input::RouteMessage(Msg, player_ui::HandleMessage, [](const MSG& message) {
            if (!DevOverlayHandleMessage(message))
                return false;
            TranslateMessage(&message);
            return true;
        }, [](const MSG& message) {
            IMEFocus* const ime = IMEFocus::GetSingleton();
            MSG mutableMessage = message;
            if ((ime == nullptr || !ime->IgnoreHotKey(&mutableMessage)) &&
                !KeyMapRouteInputMessage(message.message, static_cast<unsigned>(message.wParam),
                                         static_cast<unsigned>(message.lParam)))
            {
                // Let active HUD controls and modals handle Escape first.
                if (message.message == WM_KEYDOWN && message.wParam == VK_ESCAPE &&
                    !(message.lParam & (1LL << 30)) && NnPauseOpenFromCancel())
                    return;
                TranslateMessage(&message);
                DispatchMessageA(&message);
            }
        });
    }
    return true;
}
