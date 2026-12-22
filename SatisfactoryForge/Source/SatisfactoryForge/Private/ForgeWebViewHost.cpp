#include "ForgeWebViewHost.h"

#include "ForgeCodexInjector.h"
#include "SatisfactoryForgeModule.h"

#if PLATFORM_WINDOWS && !UE_SERVER

#include "Async/Async.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericWindow.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Widgets/SWindow.h"

#include "Windows/AllowWindowsPlatformTypes.h"
#include <objbase.h>
#include <atomic>
#include "WebView2.h"
#include "Windows/HideWindowsPlatformTypes.h"

namespace
{

using FCreateEnvWithOptionsFn = HRESULT(STDAPICALLTYPE*)(
	PCWSTR BrowserExecutableFolder,
	PCWSTR UserDataFolder,
	ICoreWebView2EnvironmentOptions* EnvironmentOptions,
	ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler* EnvironmentCreatedHandler
);

// Concrete COM handler wrappers matching exact WebView2 vtable signatures
class FEnvCompletedHandler final : public ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler
{
public:
	explicit FEnvCompletedHandler(TFunction<HRESULT(HRESULT, ICoreWebView2Environment*)> InFn)
		: RefCount(1), Fn(MoveTemp(InFn)) {}
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Riid, void** Ppv) override
	{
		if (!Ppv) return E_POINTER;
		if (Riid == IID_IUnknown || Riid == IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)
		{
			*Ppv = this;
			AddRef();
			return S_OK;
		}
		*Ppv = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG Next = --RefCount;
		if (Next == 0) delete this;
		return Next;
	}
	HRESULT STDMETHODCALLTYPE Invoke(HRESULT Result, ICoreWebView2Environment* Env) override
	{
		return Fn ? Fn(Result, Env) : S_OK;
	}
private:
	std::atomic<ULONG> RefCount;
	TFunction<HRESULT(HRESULT, ICoreWebView2Environment*)> Fn;
};

class FControllerCompletedHandler final : public ICoreWebView2CreateCoreWebView2ControllerCompletedHandler
{
public:
	explicit FControllerCompletedHandler(TFunction<HRESULT(HRESULT, ICoreWebView2Controller*)> InFn)
		: RefCount(1), Fn(MoveTemp(InFn)) {}
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Riid, void** Ppv) override
	{
		if (!Ppv) return E_POINTER;
		if (Riid == IID_IUnknown || Riid == IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)
		{
			*Ppv = this;
			AddRef();
			return S_OK;
		}
		*Ppv = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG Next = --RefCount;
		if (Next == 0) delete this;
		return Next;
	}
	HRESULT STDMETHODCALLTYPE Invoke(HRESULT Result, ICoreWebView2Controller* Controller) override
	{
		return Fn ? Fn(Result, Controller) : S_OK;
	}
private:
	std::atomic<ULONG> RefCount;
	TFunction<HRESULT(HRESULT, ICoreWebView2Controller*)> Fn;
};

class FWebMessageHandler final : public ICoreWebView2WebMessageReceivedEventHandler
{
public:
	explicit FWebMessageHandler(TFunction<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> InFn)
		: RefCount(1), Fn(MoveTemp(InFn)) {}
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Riid, void** Ppv) override
	{
		if (!Ppv) return E_POINTER;
		if (Riid == IID_IUnknown || Riid == IID_ICoreWebView2WebMessageReceivedEventHandler)
		{
			*Ppv = this;
			AddRef();
			return S_OK;
		}
		*Ppv = nullptr;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() override { return ++RefCount; }
	ULONG STDMETHODCALLTYPE Release() override
	{
		const ULONG Next = --RefCount;
		if (Next == 0) delete this;
		return Next;
	}
	HRESULT STDMETHODCALLTYPE Invoke(ICoreWebView2* Sender, ICoreWebView2WebMessageReceivedEventArgs* Args) override
	{
		return Fn ? Fn(Sender, Args) : S_OK;
	}
private:
	std::atomic<ULONG> RefCount;
	TFunction<HRESULT(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs*)> Fn;
};

HWND ResolveMainGameHwnd()
{
	if (!FSlateApplication::IsInitialized())
	{
		return nullptr;
	}
	TSharedPtr<SWindow> TopWindow = FSlateApplication::Get().GetActiveTopLevelWindow();
	if (!TopWindow.IsValid())
	{
		const TArray<TSharedRef<SWindow>> Windows = FSlateApplication::Get().GetInteractiveTopLevelWindows();
		if (Windows.Num() > 0)
		{
			TopWindow = Windows[0];
		}
	}
	if (!TopWindow.IsValid() || !TopWindow->GetNativeWindow().IsValid())
	{
		return nullptr;
	}
	return static_cast<HWND>(TopWindow->GetNativeWindow()->GetOSWindowHandle());
}

} // namespace

FForgeWebViewHost& FForgeWebViewHost::Get()
{
	static FForgeWebViewHost Instance;
	return Instance;
}

void FForgeWebViewHost::EnsureInitialized(const FString& InitialUrl)
{
	TargetUrl = InitialUrl;
	if (Status == EForgeWebViewStatus::Ready || Status == EForgeWebViewStatus::Initializing)
	{
		return;
	}

	HWND Hwnd = ResolveMainGameHwnd();
	if (!Hwnd)
	{
		Status = EForgeWebViewStatus::Unavailable;
		StatusDetail = TEXT("Unable to resolve game HWND for embedded WebView2.");
		return;
	}
	ParentHwnd = Hwnd;

	// Resolve WebView2Loader.dll packaged alongside the plugin
	FString DllPath;
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("SatisfactoryForge")))
	{
		DllPath = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Source"), TEXT("ThirdParty"), TEXT("WebView2"), TEXT("x64"), TEXT("WebView2Loader.dll"));
	}
	if (DllPath.IsEmpty() || !FPaths::FileExists(DllPath))
	{
		DllPath = FPaths::Combine(FPaths::ProjectModsDir(), TEXT("SatisfactoryForge"), TEXT("Source"), TEXT("ThirdParty"), TEXT("WebView2"), TEXT("x64"), TEXT("WebView2Loader.dll"));
	}

	if (!LoaderDllHandle)
	{
		LoaderDllHandle = FPlatformProcess::GetDllHandle(*DllPath);
	}
	if (!LoaderDllHandle)
	{
		Status = EForgeWebViewStatus::Unavailable;
		StatusDetail = FString::Printf(TEXT("WebView2Loader.dll not found at %s. Use 'Open in Browser' below."), *DllPath);
		UE_LOG(LogSatisfactoryForge, Warning, TEXT("%s"), *StatusDetail);
		return;
	}

	FCreateEnvWithOptionsFn CreateEnvFn = reinterpret_cast<FCreateEnvWithOptionsFn>(
		FPlatformProcess::GetDllExport(LoaderDllHandle, TEXT("CreateCoreWebView2EnvironmentWithOptions"))
	);
	if (!CreateEnvFn)
	{
		Status = EForgeWebViewStatus::Unavailable;
		StatusDetail = TEXT("WebView2Loader.dll missing CreateCoreWebView2EnvironmentWithOptions export.");
		return;
	}

	Status = EForgeWebViewStatus::Initializing;
	StatusDetail = TEXT("Starting embedded Edge WebView2…");

	// Under Wine/Proton on Linux, Chromium's Win32 sandbox triggers crashes/blank screens unless
	// --no-sandbox --disable-gpu-sandbox are passed. Detect Wine automatically so users don't
	// need manual Steam Launch Options (leaves full Chromium sandbox untouched on native Windows).
	if (HMODULE Ntdll = GetModuleHandleW(L"ntdll.dll"))
	{
		if (GetProcAddress(Ntdll, "wine_get_version") != nullptr)
		{
			wchar_t ExistingArgs[16] = {};
			if (GetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", ExistingArgs, 16) == 0)
			{
				SetEnvironmentVariableW(
					L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
					L"--no-sandbox --disable-gpu-sandbox"
				);
				UE_LOG(
					LogSatisfactoryForge,
					Log,
					TEXT("Wine/Proton detected -> auto-configured WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS=--no-sandbox --disable-gpu-sandbox")
				);
			}
		}
	}

	const FString UserDataDir = FPaths::ConvertRelativePathToFull(
		FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SatisfactoryForge"), TEXT("WebView2Data"))
	);
	IFileManager::Get().MakeDirectory(*UserDataDir, true);

	auto* EnvHandler = new FEnvCompletedHandler([this, Hwnd](HRESULT Hr, ICoreWebView2Environment* Env) -> HRESULT
	{
		if (FAILED(Hr) || !Env)
		{
			Status = EForgeWebViewStatus::Unavailable;
			StatusDetail = FString::Printf(
				TEXT("Microsoft Edge WebView2 Runtime unavailable (0x%08X). Install Edge WebView2 or use 'Open in Browser'."),
				static_cast<uint32>(Hr)
			);
			UE_LOG(LogSatisfactoryForge, Warning, TEXT("%s"), *StatusDetail);
			return S_OK;
		}

		Env->AddRef();
		EnvironmentPtr = Env;

		auto* CtrlHandler = new FControllerCompletedHandler([this](HRESULT CtrlHr, ICoreWebView2Controller* Ctrl) -> HRESULT
		{
			if (FAILED(CtrlHr) || !Ctrl)
			{
				Status = EForgeWebViewStatus::Unavailable;
				StatusDetail = FString::Printf(TEXT("Failed to create WebView2 controller (0x%08X)."), static_cast<uint32>(CtrlHr));
				return S_OK;
			}

			Ctrl->AddRef();
			ControllerPtr = Ctrl;

			ICoreWebView2* WebView = nullptr;
			if (SUCCEEDED(Ctrl->get_CoreWebView2(&WebView)) && WebView)
			{
				WebViewPtr = WebView;

				// Tune settings for clean embedded app experience
				ICoreWebView2Settings* Settings = nullptr;
				if (SUCCEEDED(WebView->get_Settings(&Settings)) && Settings)
				{
					Settings->put_AreDefaultContextMenusEnabled(0);
					Settings->put_IsStatusBarEnabled(0);
					Settings->put_IsZoomControlEnabled(0);
					Settings->put_IsWebMessageEnabled(1);
					Settings->Release();
				}

				EventRegistrationToken Token{};
				auto* MsgHandler = new FWebMessageHandler([](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* Args) -> HRESULT
				{
					LPWSTR RawJson = nullptr;
					if (Args && SUCCEEDED(Args->get_WebMessageAsJson(&RawJson)) && RawJson)
					{
						const FString Msg(RawJson);
						CoTaskMemFree(RawJson);
						if (Msg.Contains(TEXT("close_codex")))
						{
							AsyncTask(ENamedThreads::GameThread, []()
							{
								FForgeCodexInjector::Get().CloseActiveCodex();
							});
						}
					}
					return S_OK;
				});
				WebView->add_WebMessageReceived(MsgHandler, &Token);
				MsgHandler->Release();

				if (!TargetUrl.IsEmpty())
				{
					WebView->Navigate(*TargetUrl);
				}
			}

			Ctrl->put_IsVisible(bCurrentlyVisible ? 1 : 0);
			if (bCurrentlyVisible && LastClientBounds.Width() > 0 && LastClientBounds.Height() > 0)
			{
				RECT R{ LastClientBounds.Min.X, LastClientBounds.Min.Y, LastClientBounds.Max.X, LastClientBounds.Max.Y };
				Ctrl->put_Bounds(R);
			}

			Status = EForgeWebViewStatus::Ready;
			StatusDetail = TEXT("Embedded WebView2 active");
			UE_LOG(LogSatisfactoryForge, Log, TEXT("Satisfactory Forge WebView2 ready (%s)"), *TargetUrl);
			return S_OK;
		});

		Env->CreateCoreWebView2Controller(Hwnd, CtrlHandler);
		CtrlHandler->Release();
		return S_OK;
	});

	const HRESULT CallHr = CreateEnvFn(nullptr, *UserDataDir, nullptr, EnvHandler);
	EnvHandler->Release();
	if (FAILED(CallHr))
	{
		Status = EForgeWebViewStatus::Unavailable;
		StatusDetail = FString::Printf(
			TEXT("CreateCoreWebView2EnvironmentWithOptions failed (0x%08X). Use 'Open in Browser'."),
			static_cast<uint32>(CallHr)
		);
	}
}

void FForgeWebViewHost::UpdateLayout(bool bVisible, const FVector2D& ScreenTopLeft, const FVector2D& ScreenBottomRight)
{
	bCurrentlyVisible = bVisible;
	auto* Ctrl = static_cast<ICoreWebView2Controller*>(ControllerPtr);
	if (!Ctrl)
	{
		return;
	}

	if (!bVisible)
	{
		Ctrl->put_IsVisible(0);
		return;
	}

	HWND Hwnd = static_cast<HWND>(ParentHwnd);
	if (!Hwnd || !IsWindow(Hwnd))
	{
		Ctrl->put_IsVisible(0);
		return;
	}

	POINT TopLeft{ FMath::RoundToInt(ScreenTopLeft.X), FMath::RoundToInt(ScreenTopLeft.Y) };
	POINT BottomRight{ FMath::RoundToInt(ScreenBottomRight.X), FMath::RoundToInt(ScreenBottomRight.Y) };
	ScreenToClient(Hwnd, &TopLeft);
	ScreenToClient(Hwnd, &BottomRight);

	const FIntRect NextRect(TopLeft.x, TopLeft.y, BottomRight.x, BottomRight.y);
	if (NextRect.Width() <= 4 || NextRect.Height() <= 4)
	{
		Ctrl->put_IsVisible(0);
		return;
	}

	if (NextRect != LastClientBounds)
	{
		LastClientBounds = NextRect;
		RECT R{ NextRect.Min.X, NextRect.Min.Y, NextRect.Max.X, NextRect.Max.Y };
		Ctrl->put_Bounds(R);
	}
	Ctrl->put_IsVisible(1);
}

void FForgeWebViewHost::Hide()
{
	bCurrentlyVisible = false;
	if (auto* Ctrl = static_cast<ICoreWebView2Controller*>(ControllerPtr))
	{
		Ctrl->put_IsVisible(0);
	}
}

void FForgeWebViewHost::Reload()
{
	if (auto* WebView = static_cast<ICoreWebView2*>(WebViewPtr))
	{
		WebView->Reload();
	}
}

void FForgeWebViewHost::PostCommandJson(const FString& JsonPayload)
{
	if (auto* WebView = static_cast<ICoreWebView2*>(WebViewPtr))
	{
		WebView->PostWebMessageAsJson(*JsonPayload);
	}
}

void FForgeWebViewHost::Shutdown()
{
	bCurrentlyVisible = false;
	if (auto* WebView = static_cast<ICoreWebView2*>(WebViewPtr))
	{
		WebView->Release();
		WebViewPtr = nullptr;
	}
	if (auto* Ctrl = static_cast<ICoreWebView2Controller*>(ControllerPtr))
	{
		Ctrl->Close();
		Ctrl->Release();
		ControllerPtr = nullptr;
	}
	if (auto* Env = static_cast<ICoreWebView2Environment*>(EnvironmentPtr))
	{
		Env->Release();
		EnvironmentPtr = nullptr;
	}
	if (LoaderDllHandle)
	{
		FPlatformProcess::FreeDllHandle(LoaderDllHandle);
		LoaderDllHandle = nullptr;
	}
	ParentHwnd = nullptr;
	Status = EForgeWebViewStatus::Idle;
	StatusDetail.Reset();
}

#else

FForgeWebViewHost& FForgeWebViewHost::Get()
{
	static FForgeWebViewHost Instance;
	return Instance;
}

void FForgeWebViewHost::EnsureInitialized(const FString& InitialUrl)
{
	TargetUrl = InitialUrl;
	Status = EForgeWebViewStatus::Unavailable;
	StatusDetail = TEXT("Embedded WebView2 is Windows-only; use 'Open in Browser (Live Synced)' below.");
}

void FForgeWebViewHost::UpdateLayout(bool, const FVector2D&, const FVector2D&) {}
void FForgeWebViewHost::Hide() {}
void FForgeWebViewHost::Reload() {}
void FForgeWebViewHost::PostCommandJson(const FString&) {}
void FForgeWebViewHost::Shutdown()
{
	Status = EForgeWebViewStatus::Idle;
	StatusDetail.Reset();
}

#endif
