#include "protobufs.h" // MUST BE FIRST

#include "extension.h"
#include "gc.h"
#include "itemschema.h"
#include "matchmaking.h"
#include "natives.h"
#include "steam/isteamgamecoordinator.h"
#include <CDetour/detours.h>
#include <IBinTools.h>
#include <filesystem.h>
#include <igameevents.h>
#include <iserver.h>
#include <steam/steam_gameserver.h>

// Thank you Windows
#ifdef SendMessage
#undef SendMessage
#endif

TF2Casual g_TF2Casual;
SMEXT_LINK(&g_TF2Casual);

IGameConfig        *g_pGameConfig    = nullptr;
IBinTools          *g_pBinTools      = nullptr;
IGameEventManager2 *gameeventmanager = nullptr;

static void OnGameFrame(bool simulating)
{
	GameCoordinatorProxy()->RunFrame();
}

bool TF2Casual::SDK_OnLoad(char *error, size_t maxlength, bool late)
{
	char gameconfigErr[256];
	if (!gameconfs->LoadGameConfigFile("tf2-casual", &g_pGameConfig, gameconfigErr, sizeof(gameconfigErr)))
	{
		smutils->Format(error, maxlength, "Failed to load gamedata: %s", gameconfigErr);
		return false;
	}

	CDetourManager::Init(smutils->GetScriptingEngine(), g_pGameConfig);

	char extraErr[256];
	if (!GameCoordinatorProxy()->InitHook(extraErr, sizeof(extraErr)))
	{
		smutils->Format(error, maxlength, "Failed to hook GC: %s", extraErr);
		return false;
	}
	if (!ItemSchema()->Init(extraErr, sizeof(extraErr)))
	{
		smutils->Format(error, maxlength, "Failed to load item schema: %s", extraErr);
		return false;
	}

	sharesys->RegisterLibrary(myself, "tf2casual");
	playerhelpers->AddClientListener(this);
	smutils->AddGameFrameHook(&OnGameFrame);
	return true;
}

void TF2Casual::SDK_OnUnload()
{
	smutils->RemoveGameFrameHook(&OnGameFrame);
	playerhelpers->RemoveClientListener(this);
	GameCoordinatorProxy()->ShutdownHook();
	if (g_pGameConfig)
	{
		gameconfs->CloseGameConfigFile(g_pGameConfig);
		g_pGameConfig = nullptr;
	}
}

void TF2Casual::SDK_OnAllLoaded()
{
	SM_GET_LATE_IFACE(BINTOOLS, g_pBinTools);
	sharesys->AddNatives(myself, g_Natives);
}

bool TF2Casual::SDK_OnMetamodLoad(ISmmAPI *ismm, char *error, size_t maxlen, bool late)
{
	GET_V_IFACE_CURRENT(GetEngineFactory, engine, IVEngineServer, INTERFACEVERSION_VENGINESERVER);
	GET_V_IFACE_CURRENT(GetEngineFactory, g_pCVar, ICvar, CVAR_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetEngineFactory, gameeventmanager, IGameEventManager2, INTERFACEVERSION_GAMEEVENTSMANAGER2);
	GET_V_IFACE_CURRENT(GetFileSystemFactory, g_pFullFileSystem, IFileSystem, FILESYSTEM_INTERFACE_VERSION);

	ConVar_Register(FCVAR_NONE, this);
	return true;
}

void TF2Casual::OnClientPutInServer(int client)
{
	TFMatchmaking()->OnClientPutInServer(client);
}

bool TF2Casual::RegisterConCommandBase(ConCommandBase *pVar)
{
	return META_REGCVAR(pVar);
}
