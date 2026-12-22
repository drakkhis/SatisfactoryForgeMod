#include "ForgeLocalServer.h"

#include "ForgeCore.h"
#include "ForgeProfileExporter.h"
#include "SatisfactoryForgeModule.h"

#if !UE_SERVER

#include "Dom/JsonObject.h"
#include "ForgeCodexInjector.h"
#include "HttpPath.h"
#include "HttpRequestHandler.h"
#include "HttpResultCallback.h"
#include "HttpServerModule.h"
#include "HttpServerRequest.h"
#include "HttpServerResponse.h"
#include "IHttpRouter.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

FForgeLocalServer& FForgeLocalServer::Get()
{
	static FForgeLocalServer Instance;
	return Instance;
}

FString FForgeLocalServer::GetAppUrl() const
{
	if (!bRunning || BoundPort == 0)
	{
		return FString();
	}
	return FString::Printf(TEXT("http://127.0.0.1:%u/?ingame=1&token=%s"), BoundPort, *AuthToken);
}

FString FForgeLocalServer::GetWebAppRootDir() const
{
	if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("SatisfactoryForge")))
	{
		return FPaths::Combine(Plugin->GetBaseDir(), TEXT("Resources"), TEXT("WebApp"));
	}
	return FPaths::Combine(FPaths::ProjectModsDir(), TEXT("SatisfactoryForge"), TEXT("Resources"), TEXT("WebApp"));
}

FString FForgeLocalServer::GetSaveFilePath() const
{
	UWorld* World = FForgeProfileExporter::FindGameWorld();
	const FString RawSession = FForgeProfileExporter::GetCurrentSessionName(World);
	const std::string SafeName = ForgeCore::SanitizeSessionFilename(TCHAR_TO_UTF8(*RawSession));
	const FString SaveDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("SatisfactoryForge"));
	IFileManager::Get().MakeDirectory(*SaveDir, true);
	return FPaths::Combine(SaveDir, FString::Printf(TEXT("%s.json"), UTF8_TO_TCHAR(SafeName.c_str())));
}

bool FForgeLocalServer::ValidateToken(const FHttpServerRequest& Request) const
{
	if (AuthToken.IsEmpty())
	{
		return true;
	}
	if (const FString* QueryToken = Request.QueryParams.Find(TEXT("token")))
	{
		if (*QueryToken == AuthToken)
		{
			return true;
		}
	}
	for (const auto& HeaderPair : Request.Headers)
	{
		if (HeaderPair.Key.Equals(TEXT("X-Forge-Token"), ESearchCase::IgnoreCase))
		{
			for (const FString& Val : HeaderPair.Value)
			{
				if (Val == AuthToken)
				{
					return true;
				}
			}
		}
	}
	return false;
}

bool FForgeLocalServer::Start()
{
	if (bRunning)
	{
		return true;
	}

	AuthToken = FGuid::NewGuid().ToString(EGuidFormats::DigitsLower);
	FHttpServerModule& HttpModule = FHttpServerModule::Get();

	constexpr uint32 BasePort = 47821;
	constexpr uint32 MaxAttempts = 20;
	for (uint32 Offset = 0; Offset < MaxAttempts; ++Offset)
	{
		const uint32 Candidate = BasePort + Offset;
		TSharedPtr<IHttpRouter> CandidateRouter = HttpModule.GetHttpRouter(Candidate, true);
		if (CandidateRouter.IsValid())
		{
			Router = CandidateRouter;
			BoundPort = Candidate;
			break;
		}
	}

	if (!Router.IsValid())
	{
		UE_LOG(LogSatisfactoryForge, Error, TEXT("Failed to bind local HTTP server on ports %u..%u."), BasePort, BasePort + MaxAttempts - 1);
		return false;
	}

	// API: GET /api/live-profile
	RouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/api/live-profile")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Req, const FHttpResultCallback& OnComplete) -> bool
		{
			if (!ValidateToken(Req))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::Denied, TEXT("unauthorized"), TEXT("Missing or invalid token")));
				return true;
			}
			UWorld* World = FForgeProfileExporter::FindGameWorld();
			const FString Json = FForgeProfileExporter::Get().ExportLiveProfileJson(World);
			TUniquePtr<FHttpServerResponse> Resp = FHttpServerResponse::Create(Json, TEXT("application/json; charset=utf-8"));
			Resp->Headers.Add(TEXT("Cache-Control"), { TEXT("no-store") });
			OnComplete(MoveTemp(Resp));
			return true;
		})
	));

	// API: GET /api/save
	RouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/api/save")),
		EHttpServerRequestVerbs::VERB_GET,
		FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Req, const FHttpResultCallback& OnComplete) -> bool
		{
			if (!ValidateToken(Req))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::Denied, TEXT("unauthorized")));
				return true;
			}
			const FString Path = GetSaveFilePath();
			FString Contents;
			if (!FPaths::FileExists(Path) || !FFileHelper::LoadFileToString(Contents, *Path))
			{
				OnComplete(FHttpServerResponse::Ok());
				return true;
			}
			TUniquePtr<FHttpServerResponse> Resp = FHttpServerResponse::Create(Contents, TEXT("application/json; charset=utf-8"));
			Resp->Headers.Add(TEXT("Cache-Control"), { TEXT("no-store") });
			OnComplete(MoveTemp(Resp));
			return true;
		})
	));

	// API: POST /api/save
	RouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/api/save")),
		EHttpServerRequestVerbs::VERB_POST,
		FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Req, const FHttpResultCallback& OnComplete) -> bool
		{
			if (!ValidateToken(Req))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::Denied, TEXT("unauthorized")));
				return true;
			}
			FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Req.Body.GetData()), Req.Body.Num());
			const FString JsonStr(Converted.Length(), Converted.Get());
			const FString Path = GetSaveFilePath();
			if (!FFileHelper::SaveStringToFile(JsonStr, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::ServerError, TEXT("io_error"), TEXT("Failed to write save file")));
				return true;
			}
			OnComplete(FHttpServerResponse::Create(FString(TEXT("{\"ok\":true}")), TEXT("application/json; charset=utf-8")));
			return true;
		})
	));

	// API: POST /api/todo
	RouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/api/todo")),
		EHttpServerRequestVerbs::VERB_POST,
		FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Req, const FHttpResultCallback& OnComplete) -> bool
		{
			if (!ValidateToken(Req))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::Denied, TEXT("unauthorized")));
				return true;
			}
			FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Req.Body.GetData()), Req.Body.Num());
			const FString BodyStr(Converted.Length(), Converted.Get());

			TSharedPtr<FJsonObject> BodyJson;
			TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(BodyStr);
			if (!FJsonSerializer::Deserialize(Reader, BodyJson) || !BodyJson.IsValid())
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::BadRequest, TEXT("invalid_json")));
				return true;
			}

			TArray<FForgeTodoEntry> Entries;
			const TArray<TSharedPtr<FJsonValue>>* BuildingsArr = nullptr;
			if (BodyJson->TryGetArrayField(TEXT("buildings"), BuildingsArr) && BuildingsArr)
			{
				for (const TSharedPtr<FJsonValue>& Val : *BuildingsArr)
				{
					const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
					if (Val.IsValid() && Val->TryGetObject(ObjPtr) && ObjPtr && ObjPtr->IsValid())
					{
						FString MachId;
						double Count = 0.0;
						if ((*ObjPtr)->TryGetStringField(TEXT("machineId"), MachId) &&
							(*ObjPtr)->TryGetNumberField(TEXT("count"), Count) && Count > 0.0)
						{
							Entries.Add({ MachId, static_cast<int32>(FMath::RoundToInt64(Count)) });
						}
					}
				}
			}

			FString Msg;
			UWorld* World = FForgeProfileExporter::FindGameWorld();
			const int32 Added = FForgeProfileExporter::Get().PushBuildingsToTodoList(World, Entries, Msg);

			TSharedRef<FJsonObject> OutObj = MakeShared<FJsonObject>();
			OutObj->SetNumberField(TEXT("added"), Added);
			OutObj->SetStringField(TEXT("message"), Msg);
			FString OutJson;
			TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
				TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&OutJson);
			FJsonSerializer::Serialize(OutObj, Writer);
			OnComplete(FHttpServerResponse::Create(OutJson, TEXT("application/json; charset=utf-8")));
			return true;
		})
	));

	// API: POST /api/close-codex
	RouteHandles.Add(Router->BindRoute(
		FHttpPath(TEXT("/api/close-codex")),
		EHttpServerRequestVerbs::VERB_POST,
		FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Req, const FHttpResultCallback& OnComplete) -> bool
		{
			if (!ValidateToken(Req))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::Denied, TEXT("unauthorized")));
				return true;
			}
			FForgeCodexInjector::Get().CloseActiveCodex();
			OnComplete(FHttpServerResponse::Create(FString(TEXT("{\"ok\":true}")), TEXT("application/json; charset=utf-8")));
			return true;
		})
	));

	// Request preprocessor handles wildcard /api/icon/<Key>.png and static files from Resources/WebApp/
	PreprocessorHandle = Router->RegisterRequestPreprocessor(
		FHttpRequestHandler::CreateLambda([this](const FHttpServerRequest& Req, const FHttpResultCallback& OnComplete) -> bool
		{
			const FString& Path = Req.RelativePath.GetPath();
			if (Req.Verb != EHttpServerRequestVerbs::VERB_GET)
			{
				return false;
			}

			// Wildcard icon endpoint: /api/icon/<Key>.png
			if (Path.StartsWith(TEXT("/api/icon/")))
			{
				if (!ValidateToken(Req))
				{
					OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::Denied, TEXT("unauthorized")));
					return true;
				}
				FString Key = Path.Mid(10);
				if (Key.EndsWith(TEXT(".png"), ESearchCase::IgnoreCase))
				{
					Key.LeftChopInline(4);
				}
				TArray<uint8> PngBytes;
				if (!FForgeProfileExporter::Get().GetOrEncodeIconPng(Key, PngBytes))
				{
					OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::NotFound, TEXT("icon_not_found")));
					return true;
				}
				TUniquePtr<FHttpServerResponse> Resp = FHttpServerResponse::Create(MoveTemp(PngBytes), TEXT("image/png"));
				Resp->Headers.Add(TEXT("Cache-Control"), { TEXT("public, max-age=3600") });
				OnComplete(MoveTemp(Resp));
				return true;
			}

			// Let explicit /api/* routes dispatch normally
			if (Path.StartsWith(TEXT("/api/")))
			{
				return false;
			}

			// Serve bundled offline React/WASM static assets from Resources/WebApp/
			FString RelFile = Path;
			if (RelFile.IsEmpty() || RelFile == TEXT("/"))
			{
				RelFile = TEXT("index.html");
			}
			else if (RelFile.StartsWith(TEXT("/")))
			{
				RelFile.RightChopInline(1);
			}

			const std::string RelUtf8(TCHAR_TO_UTF8(*RelFile));
			if (!ForgeCore::IsSafeRelativeAssetPath(RelUtf8))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::BadRequest, TEXT("invalid_path")));
				return true;
			}

			const FString FullPath = FPaths::Combine(GetWebAppRootDir(), RelFile);
			TArray<uint8> FileBytes;
			if (!FPaths::FileExists(FullPath) || !FFileHelper::LoadFileToArray(FileBytes, *FullPath))
			{
				OnComplete(FHttpServerResponse::Error(EHttpServerResponseCodes::NotFound, TEXT("not_found")));
				return true;
			}

			const std::string Mime = ForgeCore::GuessMimeType(RelUtf8);
			TUniquePtr<FHttpServerResponse> Resp = FHttpServerResponse::Create(MoveTemp(FileBytes), UTF8_TO_TCHAR(Mime.c_str()));
			if (RelFile.StartsWith(TEXT("assets/")))
			{
				Resp->Headers.Add(TEXT("Cache-Control"), { TEXT("public, max-age=31536000, immutable") });
			}
			else
			{
				Resp->Headers.Add(TEXT("Cache-Control"), { TEXT("no-store") });
			}
			OnComplete(MoveTemp(Resp));
			return true;
		})
	);

	HttpModule.StartAllListeners();
	bRunning = true;
	UE_LOG(LogSatisfactoryForge, Log, TEXT("Satisfactory Forge local bridge listening at http://127.0.0.1:%u/"), BoundPort);
	return true;
}

void FForgeLocalServer::Stop()
{
	if (!bRunning)
	{
		return;
	}
	if (Router.IsValid())
	{
		if (PreprocessorHandle.IsValid())
		{
			Router->UnregisterRequestPreprocessor(PreprocessorHandle);
			PreprocessorHandle.Reset();
		}
		for (const FHttpRouteHandle& Handle : RouteHandles)
		{
			if (Handle.IsValid())
			{
				Router->UnbindRoute(Handle);
			}
		}
		RouteHandles.Reset();
		Router.Reset();
	}
	bRunning = false;
	BoundPort = 0;
}

#else

FForgeLocalServer& FForgeLocalServer::Get()
{
	static FForgeLocalServer Instance;
	return Instance;
}
FString FForgeLocalServer::GetAppUrl() const { return FString(); }
bool FForgeLocalServer::Start() { return false; }
void FForgeLocalServer::Stop() {}

#endif
