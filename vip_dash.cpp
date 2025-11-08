#include <stdio.h>
#include "vip_dash.h"
#include <math.h>

void AngleVectors(const QAngle& angles, Vector* forward)
{
    float sp, sy, cp, cy;

    sy = sinf(DEG2RAD(angles.y));
    cy = cosf(DEG2RAD(angles.y));

    sp = sinf(DEG2RAD(angles.x));
    cp = cosf(DEG2RAD(angles.x));

    if (forward)
    {
        forward->x = cp * cy;
        forward->y = cp * sy;
        forward->z = -sp;
    }
}

vip_dash g_vip_dash;

IVIPApi* g_pVIPCore;
IUtilsApi* g_pUtils;
IPlayersApi* g_pPlayers;

IVEngineServer2* engine = nullptr;
CGameEntitySystem* g_pGameEntitySystem = nullptr;
CEntitySystem* g_pEntitySystem = nullptr;

bool bIsActive[64];
CTimer* g_pCooldownTimers[64] = { nullptr };

PLUGIN_EXPOSE(vip_dash, g_vip_dash);

void OnRoundStart(const char* szName, IGameEvent* pEvent, bool bDontBroadcast) {
	for (size_t iSlot = 0; iSlot < 64; iSlot++)
	{
        if (g_pCooldownTimers[iSlot]) {
            g_pUtils->RemoveTimer(g_pCooldownTimers[iSlot]);
            g_pCooldownTimers[iSlot] = nullptr;
        }
		bIsActive[iSlot] = true;
	}
}

void SetCooldown(int iSlot)
{
    if (iSlot < 0 || iSlot >= 64 || !g_pUtils) return;

    bIsActive[iSlot] = false;

    float fCooldown = g_pVIPCore->VIP_GetClientFeatureFloat(iSlot, "dash_cooldown");

    g_pCooldownTimers[iSlot] = g_pUtils->CreateTimer(fCooldown, [iSlot]() -> float {
        bIsActive[iSlot] = true;

        g_pUtils->PrintToChat(iSlot, "%s %s",
            g_pVIPCore->VIP_GetTranslate("Prefix"),
            g_pVIPCore->VIP_GetTranslate("DashReady")
        );

        g_pCooldownTimers[iSlot] = nullptr;
        return -1.0f;
    });
}

bool OnDashCommand(int iSlot, const char* szContent)
{
	if(g_pVIPCore->VIP_IsClientVIP(iSlot))
	{
		if(g_pVIPCore->VIP_GetClientFeatureBool(iSlot, "dash"))
		{
			if(bIsActive[iSlot])
			{
				CCSPlayerController* pPlayerController = CCSPlayerController::FromSlot(iSlot);
				if(!pPlayerController) return false;
				CCSPlayerPawn* pPawn = pPlayerController->m_hPlayerPawn();
				if (!pPawn || pPawn->m_lifeState() != LIFE_ALIVE || !pPawn->m_pMovementServices())
				{
					return false;
				}
				int buttons = pPawn->m_pMovementServices()->m_nButtons().m_pButtonStates()[0];
				
				float moveX = 0.0f;
				float moveY = 0.0f;
				
				if (buttons & (1 << 3))
					moveY += 1.0f;
				if (buttons & (1 << 4))
					moveY -= 1.0f;
				if (buttons & (1 << 5))
					moveX += 1.0f;
				if (buttons & (1 << 6))
					moveX -= 1.0f;
				
				if (moveX == 0.0f && moveY == 0.0f)
					moveY = 1.0f;
				
				QAngle eyeAngles = pPawn->m_angEyeAngles();
				float moveAngle = atan2f(moveX, moveY) * (180.0f / M_PI);
				QAngle dashAngles(0.0f, eyeAngles.y + moveAngle, 0.0f);
				
				Vector forward;
				AngleVectors(dashAngles, &forward);
				
				float dashPush = g_pVIPCore->VIP_GetClientFeatureFloat(iSlot, "dash_push");
				float dashJump = g_pVIPCore->VIP_GetClientFeatureFloat(iSlot, "dash_jump");
				
				Vector newVel = forward * dashPush;
				newVel.z = pPawn->m_vecAbsVelocity().z + dashJump;
				pPawn->SetAbsVelocity(newVel);
				SetCooldown(iSlot);
			}
			else
			{
				g_pUtils->PrintToChat(iSlot, "%s %s", g_pVIPCore->VIP_GetTranslate("Prefix"), g_pVIPCore->VIP_GetTranslate("LimitDash"));
			}
		}
	}
	return false;
}

bool vip_dash::Load(PluginId id, ISmmAPI *ismm, char *error, size_t maxlen, bool late)
{
	PLUGIN_SAVEVARS();
	GET_V_IFACE_ANY(GetEngineFactory, g_pSchemaSystem, ISchemaSystem, SCHEMASYSTEM_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetEngineFactory, engine, IVEngineServer2, SOURCE2ENGINETOSERVER_INTERFACE_VERSION);
	GET_V_IFACE_CURRENT(GetServerFactory, g_pSource2Server, ISource2Server, SOURCE2SERVER_INTERFACE_VERSION);
	g_SMAPI->AddListener( this, this );
	return true;
}

bool vip_dash::Unload(char *error, size_t maxlen)
{
	delete g_pVIPCore;
	delete g_pUtils;
	return true;
}

CGameEntitySystem* GameEntitySystem()
{
    return g_pVIPCore->VIP_GetEntitySystem();
};

void VIP_OnVIPLoaded()
{
	g_pGameEntitySystem = GameEntitySystem();
	g_pEntitySystem = g_pGameEntitySystem;
	g_pUtils->HookEvent(g_PLID, "round_start", OnRoundStart);
	g_pUtils->RegCommand(g_PLID, {"mm_dash", "sm_dash", "dash"}, {}, OnDashCommand);
}

void vip_dash::AllPluginsLoaded()
{
	int ret;
	
	g_pVIPCore = (IVIPApi*)g_SMAPI->MetaFactory(VIP_INTERFACE, &ret, NULL);
	if (ret == META_IFACE_FAILED)
	{
		char error[64];
		V_strncpy(error, "Failed to lookup vip core. Aborting", 64);
		ConColorMsg(Color(255, 0, 0, 255), "[%s] %s\n", GetLogTag(), error);
		std::string sBuffer = "meta unload "+std::to_string(g_PLID);
		engine->ServerCommand(sBuffer.c_str());
		return;
	}
	
	g_pUtils = (IUtilsApi*)g_SMAPI->MetaFactory(Utils_INTERFACE, &ret, NULL);
	if (ret == META_IFACE_FAILED)
	{
		char error[64];
		V_strncpy(error, "Failed to lookup utils api. Aborting", 64);
		ConColorMsg(Color(255, 0, 0, 255), "[%s] %s\n", GetLogTag(), error);
		std::string sBuffer = "meta unload "+std::to_string(g_PLID);
		engine->ServerCommand(sBuffer.c_str());
		return;
	}
	
	g_pPlayers = (IPlayersApi *)g_SMAPI->MetaFactory(PLAYERS_INTERFACE, &ret, NULL);
	if (ret == META_IFACE_FAILED)
	{
		char error[64];
		V_strncpy(error, "Failed to lookup players api. Aborting", 64);
		ConColorMsg(Color(255, 0, 0, 255), "[%s] %s\n", GetLogTag(), error);
		std::string sBuffer = "meta unload "+std::to_string(g_PLID);
		engine->ServerCommand(sBuffer.c_str());
		return;
	}
	g_pVIPCore->VIP_OnVIPLoaded(VIP_OnVIPLoaded);
	g_pVIPCore->VIP_RegisterFeature("dash", VIP_BOOL, TOGGLABLE);
	g_pVIPCore->VIP_RegisterFeature("dash_cooldown", VIP_FLOAT, HIDE);
	g_pVIPCore->VIP_RegisterFeature("dash_push", VIP_FLOAT, HIDE);
	g_pVIPCore->VIP_RegisterFeature("dash_jump", VIP_FLOAT, HIDE);
}

const char *vip_dash::GetLicense()
{
	return "Public";
}

const char *vip_dash::GetVersion()
{
	return "v1.0";
}

const char *vip_dash::GetDate()
{
	return __DATE__;
}

const char *vip_dash::GetLogTag()
{
	return "[VIP-DASH]";
}

const char *vip_dash::GetAuthor()
{
	return "E!N with NovaHost";
}

const char *vip_dash::GetDescription()
{
	return "";
}

const char *vip_dash::GetName()
{
	return "[VIP] Dash";
}

const char *vip_dash::GetURL()
{
	return "https://nova-hosting.ru?ref=ein";
}
