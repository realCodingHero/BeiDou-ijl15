// dllmain.cpp : Defines the entry point for the DLL application.
#include "stdafx.h"
#include "NMCO.h"
#include "ijl15.h"
#include "INIReader.h"
#include "ReplacementFuncs.h"
#include <comutil.h>
#include "BossHP.h"
#include "HpMpAlert.h"
#include "SelectCharMacFix.h"
#include "AutoLogin.h"
#include "BossRoomAssistDisplay.h"
#include "NativeCodePage.h"
#include "WindowScaling.h"
#include "HelpMenu.h"
#include "QuestHelperUI.h"
#include "UpscaleLoader.h"
#pragma comment(lib, "ws2_32.lib")

// Optional v186 ItemEff compatibility module. Keep the handle alive for the
// lifetime of the client; if the module is absent, the original client still
// starts with its legacy effect behaviour.
static HMODULE g_itemEffectModule = nullptr;

// config.ini can use IP or hostname (ServerIP_Address=...).
// The patch expects an IPv4 dotted string; resolve hostnames to IPv4.
// On failure, fall back to the original value.

// 启用高DPI感知，防止在Windows 125%/150%/200%缩放下被DWM强制限制虚拟分辨率或模糊缩放
static void EnableHighDpiAwareness()
{
	HMODULE hUser32 = GetModuleHandleA("USER32.dll");
	if (hUser32) {
		typedef BOOL(WINAPI* pfnSetProcessDpiAwarenessContext)(HANDLE);
		auto pSetContext = (pfnSetProcessDpiAwarenessContext)GetProcAddress(hUser32, "SetProcessDpiAwarenessContext");
		if (pSetContext) {
			pSetContext((HANDLE)-4); // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
			return;
		}
	}

	HMODULE hShcore = LoadLibraryA("SHCore.dll");
	if (hShcore) {
		typedef HRESULT(WINAPI* pfnSetProcessDpiAwareness)(int);
		auto pSetDpiAwareness = (pfnSetProcessDpiAwareness)GetProcAddress(hShcore, "SetProcessDpiAwareness");
		if (pSetDpiAwareness) {
			pSetDpiAwareness(2); // PROCESS_PER_MONITOR_DPI_AWARE
			return;
		}
	}

	if (hUser32) {
		typedef BOOL(WINAPI* pfnSetProcessDPIAware)();
		auto pSetDPIAware = (pfnSetProcessDPIAware)GetProcAddress(hUser32, "SetProcessDPIAware");
		if (pSetDPIAware) {
			pSetDPIAware();
		}
	}
}

static std::string ResolveToIpv4String(const std::string& hostOrIp)
{
	if (hostOrIp.empty()) return hostOrIp;

	IN_ADDR parsedAddr{};
	if (InetPtonA(AF_INET, hostOrIp.c_str(), &parsedAddr) == 1) {
		return hostOrIp;
	}

	WSADATA wsaData{};
	if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
		return hostOrIp;
	}

	addrinfo hints{};
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;

	addrinfo* result = nullptr;
	const int gaiRc = getaddrinfo(hostOrIp.c_str(), nullptr, &hints, &result);
	if (gaiRc != 0 || result == nullptr) {
		WSACleanup();
		return hostOrIp;
	}

	char ipBuf[INET_ADDRSTRLEN]{};
	const auto* ipv4 = reinterpret_cast<const sockaddr_in*>(result->ai_addr);
	const PCSTR ipStr = InetNtopA(AF_INET, const_cast<IN_ADDR*>(&ipv4->sin_addr), ipBuf, sizeof(ipBuf));

	freeaddrinfo(result);
	WSACleanup();

	if (ipStr == nullptr) {
		return hostOrIp;
	}

	return std::string(ipStr);
}

void CreateConsole() {
	AllocConsole();
	FILE* stream;
	freopen_s(&stream, "CONOUT$", "w", stdout); //CONOUT$
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD  ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call) {
	case DLL_PROCESS_ATTACH:
	{
		// Before anything converts text: the system language must not matter.
		if (!NativeCodePage::Install()) OutputDebugStringA("SilverMoon: GBK code page unavailable; use Locale Emulator\n");
		EnableHighDpiAwareness();

		//CreateConsole();	//console for devs, use this to log stuff if you want
		char iniPath[MAX_PATH] = { 0 };
		GetModuleFileNameA(NULL, iniPath, MAX_PATH);
		char* lastSlash = strrchr(iniPath, '\\');
		if (lastSlash) {
			*(lastSlash + 1) = '\0';
			strcat_s(iniPath, "config.ini");
		}
		else {
			strcpy_s(iniPath, "config.ini");
		}
		INIReader reader(iniPath);
		if (reader.ParseError() == 0) {
			int cfgWidth = reader.GetInteger("general", "width", 1280);
			int cfgHeight = reader.GetInteger("general", "height", 720);
			bool enableScaling = reader.GetBoolean("general", "enable_scaling", true);

			Client::m_nWindowWidth = cfgWidth;
			Client::m_nWindowHeight = cfgHeight;

			// 自定义/自适应逻辑渲染基准分辨率（render_width / render_height）
			// 默认规则：若目标物理窗口 >= 2560x1440，默认以 1920x1080 (1080p) 高清基准渲染拉伸；
			// 若目标物理窗口为 1600x900 或 1920x1080，默认以 1280x720 (720p) 为基准渲染拉伸；
			// 用户亦可在 config.ini 中显式指定 render_width / render_height。
			int defaultRenderWidth = (cfgWidth >= 2560) ? 1920 : 1280;
			int defaultRenderHeight = (cfgHeight >= 1440) ? 1080 : 720;
			int renderWidth = reader.GetInteger("general", "render_width", defaultRenderWidth);
			int renderHeight = reader.GetInteger("general", "render_height", defaultRenderHeight);

			if (enableScaling && renderWidth > 0 && renderHeight > 0) {
				Client::m_nGameWidth = renderWidth;
				Client::m_nGameHeight = renderHeight;
				Client::m_bEnableScaling = cfgWidth != renderWidth || cfgHeight != renderHeight;
				Client::m_fScaleX = static_cast<float>(cfgWidth) / static_cast<float>(renderWidth);
				Client::m_fScaleY = static_cast<float>(cfgHeight) / static_cast<float>(renderHeight);
			}
			else {
				Client::m_nGameWidth = cfgWidth;
				Client::m_nGameHeight = cfgHeight;
				Client::m_bEnableScaling = false;
				Client::m_fScaleX = 1.0f;
				Client::m_fScaleY = 1.0f;
			}
			Client::MsgAmount = reader.GetInteger("general", "MsgAmount", 26);
			Client::CustomLoginFrame = reader.GetBoolean("general", "CustomLoginFrame", true);
			Client::WindowedMode = reader.GetBoolean("general", "WindowedMode", true);
			WindowScaling::Configure(enableScaling && reader.GetBoolean("general", "resizable_window", true),
				reader.GetBoolean("general", "keep_aspect_ratio", true));
			Client::RemoveLogos = reader.GetBoolean("general", "RemoveLogos", true);
			Memory::UseVirtuProtect = reader.GetBoolean("general", "UseVirtuProtect", true);
			Client::setDamageCap = reader.GetReal("optional", "setDamageCap", 199999);
			Client::setMAtkCap = reader.GetReal("optional", "setMAtkCap", 1999);
			Client::setAccCap = reader.GetReal("optional", "setAccCap", 999);
			Client::setAvdCap = reader.GetReal("optional", "setAvdCap", 999);
			Client::setAtkOutCap = reader.GetReal("optional", "setAtkOutCap", 199999);
			Client::useTubi = reader.GetBoolean("optional", "useTubi", false);
			Client::bigLoginFrame = reader.GetBoolean("general", "bigLoginFrame", false);
			Client::SwitchChinese = reader.GetBoolean("general", "SwitchChinese", false);
			Client::speedMovementCap = reader.GetInteger("optional", "speedMovementCap", 140);
			Client::jumpCap = reader.GetInteger("optional", "jumpCap", 123);
			Client::debug = reader.GetBoolean("debug", "debug", false);
			Client::noPassword = reader.GetBoolean("debug", "noPassword", false);
			Client::imeType = reader.GetInteger("general", "imeType", 1);
			ownLoginFrame = reader.GetBoolean("optional", "ownLoginFrame", false);
			ownCashShopFrame = reader.GetBoolean("optional", "ownCashShopFrame", false);
			EzorsiaV2WzIncluded = reader.GetBoolean("general", "EzorsiaV2WzIncluded", true);
			Client::ServerIP_AddressFromINI = ResolveToIpv4String(reader.Get("general", "ServerIP_Address", "127.0.0.1"));
			Client::serverIP_Port = reader.GetInteger("general", "serverIP_Port", 8484);
			Client::climbSpeedAuto = reader.GetBoolean("optional", "climbSpeedAuto", false);
			Client::climbSpeed = reader.GetFloat("optional", "climbSpeed", 1.0);
			Client::talkRepeat = reader.GetBoolean("optional", "talkRepeat", false);
			Client::talkTime = reader.GetInteger("optional", "talkTime", 2000);

			bool autoLogin = reader.GetBoolean("general", "AutoLogin", false);
			if (!autoLogin) {
				autoLogin = reader.GetBoolean("auto_login", "enable", false);
			}
			std::string autoLoginUsername = reader.Get("general", "AutoLogin_Username", "");
			if (autoLoginUsername.empty()) {
				autoLoginUsername = reader.Get("auto_login", "username", "");
			}
			std::string autoLoginPassword = reader.Get("general", "AutoLogin_Password", "");
			if (autoLoginPassword.empty()) {
				autoLoginPassword = reader.Get("auto_login", "password", "");
			}
			int autoLoginWorld = reader.GetInteger("general", "AutoLogin_World", 0);
			if (autoLoginWorld == 0) {
				autoLoginWorld = reader.GetInteger("auto_login", "world", 0);
			}
			int autoLoginChannel = reader.GetInteger("general", "AutoLogin_Channel", 0);
			if (autoLoginChannel == 0) {
				autoLoginChannel = reader.GetInteger("auto_login", "channel", 0);
			}
			AutoLogin::Init(autoLogin, autoLoginUsername, autoLoginPassword, autoLoginWorld, autoLoginChannel);
		}

		AdaptiveLayout::ConfigureLogin(reader.GetBoolean("upscaling", "enabled", false) &&
            Client::CustomLoginFrame && EzorsiaV2WzIncluded && !ownLoginFrame);
		WindowScaling::LoadPlacement(iniPath);
		// Validate and apply executable patches before installing runtime hooks.
		if (!Client::UpdateResolution()) {
			ExitProcess(ERROR_BAD_EXE_FORMAT); // Never execute a partially patched client.
		}

		if (!UpscaleLoader::Install(hModule, reader.GetBoolean("upscaling", "enabled", false)))
			OutputDebugStringA("SilverMoon: upscaling loader unavailable; keeping native graphics\n");

		Hook_CreateMutexA(true); //multiclient //ty darter, angel, and alias!
		if (!WindowScaling::Hook(true)) OutputDebugStringA("SilverMoon: window scaling hooks failed\n");
		HookGetModuleFileName(true); //default ezorsia
		HookPcCreateObject_IWzResMan(true);
		HookPcCreateObject_IWzNameSpace(true);
		HookPcCreateObject_IWzFileSystem(true);
		HookCWvsApp__Dir_BackSlashToSlash(true);
		HookCWvsApp__Dir_upDir(true);
		Hookbstr_ctor(true);
		HookIWzFileSystem__Init(true);
		HookIWzNameSpace__Mount(true);
		HookCWvsApp__InitializeResMan(false); //experimental //ty to all the contributors of the ragezone release: Client load .img instead of .wz v62~v92
		Hook_StringPool__GetString(true); //hook stringpool modification //ty !! popcorn //ty darter
		Hook_lpfn_NextLevel(true);
		HookSaveGlobal(true);
		HookHpMpAlertRecv(true);
		BossRoomAssistDisplay::Hook(true);
		HookSelectCharMacFix(true);
		AutoLogin::Hook(true);
		HelpMenu::Install(reader.GetBoolean("optional", "native_help_menu", false));
		QuestHelperUI::Install(reader.GetBoolean("optional", "native_quest_helper", false), iniPath);
		if(QuestHelperUI::InstallHelper(reader.GetBoolean("optional", "native_maple_helper", false)))
			Memory::CodeCave(QuestHelperUI::TransmogLookCave(), 0x0045464B, 6); // mov ecx,[CActionMan] before LoadCharacterAction
		//Hook_get_unknown(true);
		//Hook_get_resource_object(true); //helper function hooks  //ty teto for helping me get started
		//Hook_com_ptr_t_IWzProperty__ctor(true);
		//Hook_com_ptr_t_IWzProperty__dtor(true);

		Client::UpdateGameStartup();

		std::cout << "Applying resolution " << Client::m_nGameWidth << "x" << Client::m_nGameHeight << std::endl;

		Client::FixMouseWheel();
		Client::Chinese();
		Client::LongQuickSlot();
		Client::FixDateFormat();
		Client::FixItemType();
		Client::JumpCap();
		Client::FixChatPosHook();
		Client::NoPassword();
		Client::MoreHook();
		BossHP::Hook();
		Client::WorldMap();
		Client::RefreshRate(); 
		Client::DeleteChar();
		std::cout << "GetModuleFileName hook created" << std::endl;
		ijl15::CreateHook(); //NMCO::CreateHook();
		g_itemEffectModule = LoadLibraryA("SilverMoonItemEff.dll");

		std::cout << "NMCO hook initialized" << std::endl;
		break;
	}
	default: break;
	case DLL_PROCESS_DETACH:
		ExitProcess(0);
	}
	return TRUE;
}





