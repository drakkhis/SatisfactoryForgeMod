#pragma once

#include "CoreMinimal.h"

enum class EForgeWebViewStatus : uint8
{
	Idle,
	Initializing,
	Ready,
	Unavailable,
};

class FForgeWebViewHost
{
public:
	static FForgeWebViewHost& Get();

	/** Initializes WebView2 (Win64) and navigates to InitialUrl. Safe to call repeatedly. */
	void EnsureInitialized(const FString& InitialUrl);

	/** Updates native child window visibility and pixel bounds (in desktop screen coordinates). */
	void UpdateLayout(bool bVisible, const FVector2D& ScreenTopLeft, const FVector2D& ScreenBottomRight);

	/** Immediately hides WebView2 without destroying its state (instant re-open). */
	void Hide();

	/** Reloads / refreshes the active page or sends a JSON command message into React. */
	void Reload();
	void PostCommandJson(const FString& JsonPayload);

	/** Releases COM objects and unloads WebView2Loader.dll on module shutdown. */
	void Shutdown();

	EForgeWebViewStatus GetStatus() const { return Status; }
	const FString& GetStatusDetail() const { return StatusDetail; }

private:
	FForgeWebViewHost() = default;

	EForgeWebViewStatus Status = EForgeWebViewStatus::Idle;
	FString StatusDetail;
	FString TargetUrl;

#if PLATFORM_WINDOWS && !UE_SERVER
	void* LoaderDllHandle = nullptr;
	void* ParentHwnd = nullptr;
	void* PopupHostHwnd = nullptr;
	void* EnvironmentPtr = nullptr;   // ICoreWebView2Environment*
	void* ControllerPtr = nullptr;    // ICoreWebView2Controller*
	void* WebViewPtr = nullptr;       // ICoreWebView2*
	bool bUsePopupHost = false;
	bool bCurrentlyVisible = false;
	bool bLoggedBoundsOnce = false;
	bool bForcedCursorVisible = false;
	bool bCursorWasHiddenByGame = false;
	bool bLoggedCursorOnce = false;
	FIntRect LastClientBounds = FIntRect(0, 0, 0, 0);
#endif
};
