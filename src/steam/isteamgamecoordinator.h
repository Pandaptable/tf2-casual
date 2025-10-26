#pragma once

#include <steam/steam_gameserver.h>

// Thank you Windows
#ifdef SendMessage
#undef SendMessage
#endif

// Valve removed this file in the TF2 SDK for some reason, its still part of the regular SteamAPI releases...?

enum EGCResults
{
	k_EGCResultOK             = 0,
	k_EGCResultNoMessage      = 1,
	k_EGCResultBufferTooSmall = 2,
	k_EGCResultNotLoggedOn    = 3,
	k_EGCResultInvalidMessage = 4,
};

class ISteamGameCoordinator
{
public:
	virtual EGCResults SendMessage(uint32 unMsgType, const void *pubData, uint32 cubData)                      = 0;
	virtual bool       IsMessageAvailable(uint32 *pcubMsgSize)                                                 = 0;
	virtual EGCResults RetrieveMessage(uint32 *punMsgType, void *pubDest, uint32 cubDest, uint32 *pcubMsgSize) = 0;
};

#define STEAMGAMECOORDINATOR_INTERFACE_VERSION "SteamGameCoordinator001"

struct GCMessageAvailable_t
{
	enum
	{
		k_iCallback = k_iSteamGameCoordinatorCallbacks + 1
	};
	uint32 m_nMessageSize;
};

struct GCMessageFailed_t
{
	enum
	{
		k_iCallback = k_iSteamGameCoordinatorCallbacks + 2
	};
};
