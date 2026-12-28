/* Steam is reported as not running: the game has its own code path for that (local
 * saves, no leaderboards). The interface getters return NULL like the real library. */
#include "host.h"
API(null0) { ret_cdecl(c, 0); }
const ApiEntry api_steam[] = {
    {"SteamAPI_Init", null0}, {"SteamAPI_Shutdown", null0}, {"SteamAPI_RunCallbacks", null0},
    {"SteamAPI_RegisterCallback", null0}, {"SteamAPI_UnregisterCallback", null0},
    {"SteamAPI_RegisterCallResult", null0}, {"SteamAPI_UnregisterCallResult", null0},
    {"SteamUser", null0}, {"SteamUserStats", null0}, {"SteamUtils", null0}, {"SteamFriends", null0},
    {"SteamRemoteStorage", null0}, {NULL, NULL}};
