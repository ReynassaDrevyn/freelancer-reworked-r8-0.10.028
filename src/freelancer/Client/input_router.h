#pragma once

#include <windows.h>

namespace input {
template<class PlayerUi, class DeveloperUi, class Game>
void RouteMessage(const MSG& message, PlayerUi playerUi, DeveloperUi developerUi, Game game)
{
    if (!playerUi(message) && !developerUi(message))
        game(message);
}
}
