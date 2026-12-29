#pragma once

#include "CoreMinimal.h"

#if !UE_SERVER
#include "HttpRouteHandle.h"

class IHttpRouter;
struct FHttpServerRequest;
#endif

class FForgeLocalServer
{
public:
	static FForgeLocalServer& Get();

	bool Start();
	void Stop();

	bool IsRunning() const { return bRunning; }
	uint32 GetPort() const { return BoundPort; }
	const FString& GetAuthToken() const { return AuthToken; }
	FString GetAppUrl() const;

private:
	FForgeLocalServer() = default;

#if !UE_SERVER
	bool ValidateToken(const FHttpServerRequest& Request) const;
	FString GetSaveFilePath() const;
	FString GetWebAppRootDir() const;
#endif

	bool bRunning = false;
	uint32 BoundPort = 0;
	FString AuthToken;
#if !UE_SERVER
	TSharedPtr<IHttpRouter> Router;
	TArray<FHttpRouteHandle> RouteHandles;
	FDelegateHandle PreprocessorHandle;
#endif
};
