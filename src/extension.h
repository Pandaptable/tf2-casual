#pragma once

#include <IBinTools.h>
#include <icvar.h>
#include <smsdk_ext.h>

class TF2Casual : public SDKExtension, public IClientListener, public IConCommandBaseAccessor
{
public: // SDKExtension
	virtual bool SDK_OnLoad(char *error, size_t maxlen, bool late) override;
	virtual void SDK_OnUnload() override;
	virtual void SDK_OnAllLoaded() override;

#if defined SMEXT_CONF_METAMOD
public:
	virtual bool SDK_OnMetamodLoad(ISmmAPI *ismm, char *error, size_t maxlen, bool late) override;
#endif

public: // IClientListener
	virtual bool InterceptClientConnect(int client, char *error, size_t maxlength) override;
	virtual void OnClientDisconnecting(int client) override;

public: // IConCommandBaseAccessor
	virtual bool RegisterConCommandBase(ConCommandBase *pCommand) override;
};

extern TF2Casual    g_TF2Casual;
extern IGameConfig *g_pGameConfig;
extern IBinTools   *g_pBinTools;
