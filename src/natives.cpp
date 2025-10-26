#include "natives.h"
#include "extension.h"

static cell_t TF2Casual_Dummy(IPluginContext *pContext, const cell_t *params)
{
	return 0;
}

const sp_nativeinfo_t g_Natives[] = {
        {"TF2Casual_Dummy", TF2Casual_Dummy},
        {nullptr, nullptr},
};
