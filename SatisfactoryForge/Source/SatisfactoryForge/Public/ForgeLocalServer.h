#pragma once

#include "CoreMinimal.h"
#include "HttpRouteHandle.h"

class IHttpRouter;
struct FHttpServerRequest;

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

	bool ValidateToken(const FHttpServerRequest& Request) const;
	FString GetSaveFilePath() const;
	FString GetWebAppRootDir() const;

	bool bRunning = false;
	uint32 BoundPort = 0;
	FString AuthToken;
	TSharedPtr<IHttpRouter> Router;
	TArray<FHttpRouteHandle> RouteHandles;
	FDelegateHandle PreprocessorHandle;
};
