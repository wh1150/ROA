#include "TerVFXEnvironmentPreview.h"
#include "TerVFXEnvironmentSheetCodec.h"
#include "TerVFXEnvironmentSheetSettings.h"

#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/World.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "ScopedTransaction.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	void RequestProfile(ATerVFXEnvironmentPreview* Preview, bool bPublish)
	{
		if (Preview->bSheetRequestInFlight) { return; }
		UTerVFXEnvironmentProfile* Profile = Preview->Profile;
		const bool bHadProfile = IsValid(Profile);
		const FString RequestedId = bHadProfile ? Profile->SheetProfileId : (!bPublish ? Preview->NewProfileId.TrimStartAndEnd() : FString());
		bool bValidId = !RequestedId.IsEmpty() && RequestedId.Len() <= 80;
		if (bValidId)
		{
			for (const TCHAR C : RequestedId)
			{
				if (!((C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '.' || C == '_' || C == '-')) { bValidId = false; break; }
			}
		}
		if (!Preview->GetWorld() || Preview->GetWorld()->WorldType != EWorldType::Editor || (GEditor && GEditor->PlayWorld))
		{
			Preview->SheetStatus = TEXT("Use sheet buttons outside PIE."); return;
		}
		if (!bValidId)
		{
			Preview->SheetStatus = TEXT("Select a profile, or leave Profile empty and enter New Profile ID to fetch (letters, digits, ._-; max 80). Publish requires a profile."); return;
		}
		const auto* Connection = GetDefault<UTerVFXEnvironmentSheetSettings>();
		const FString Url = Connection->WebAppUrl.TrimStartAndEnd();
		if (!Url.StartsWith(TEXT("https://script.google.com/macros/s/")) || !Url.EndsWith(TEXT("/exec")) || Connection->AccessToken.IsEmpty())
		{
			Preview->SheetStatus = TEXT("Set the deployed /exec URL and Access Token in Editor Preferences > Plugins > VFX Environment Sheets."); return;
		}
		const auto Body = MakeShared<FJsonObject>();
		Body->SetStringField(TEXT("action"), bPublish ? TEXT("publish") : TEXT("fetch"));
		Body->SetStringField(TEXT("profileId"), RequestedId);
		Body->SetStringField(TEXT("token"), Connection->AccessToken);
		FString Error;
		if (bPublish)
		{
			FString Snapshot;
			if (!TerVFXEnvironmentSheet::ExportSnapshot(Profile, Snapshot, Error)) { Preview->SheetStatus = Error; return; }
			Body->SetStringField(TEXT("snapshotJson"), Snapshot);
		}
		FString Json;
		FJsonSerializer::Serialize(Body, TJsonWriterFactory<>::Create(&Json));
		const TWeakObjectPtr<UTerVFXEnvironmentProfile> Target(Profile);
		const auto Request = FHttpModule::Get().CreateRequest();
		Request->SetURL(Url);
		Request->SetVerb(TEXT("POST"));
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json; charset=utf-8"));
		Request->SetContentAsString(Json);
		Request->SetTimeout(45);
		Preview->bSheetRequestInFlight = true;
		Preview->SheetStatus = bPublish ? TEXT("Publishing selected DA snapshot...") : TEXT("Fetching selected profile...");
		Request->OnProcessRequestComplete().BindWeakLambda(Preview,
			[Preview, Target, RequestedId, bPublish, bHadProfile](FHttpRequestPtr CompletedRequest, FHttpResponsePtr Response, bool bSucceeded)
		{
			Preview->bSheetRequestInFlight = false;
			if (!bSucceeded || !Response.IsValid() || Response->GetResponseCode() != 200)
			{
				const bool bContentRedirect = CompletedRequest.IsValid() && CompletedRequest->GetEffectiveURL().StartsWith(TEXT("https://script.googleusercontent.com/"));
				Preview->SheetStatus = FString::Printf(TEXT("Sheet request failed (HTTP %d, Google content redirect: %s). Check deployment and connection."), Response.IsValid() ? Response->GetResponseCode() : 0, bContentRedirect ? TEXT("yes") : TEXT("no")); return;
			}
			TSharedPtr<FJsonObject> Reply;
			bool bOk = false;
			if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Reply) || !Reply.IsValid() || !Reply->TryGetBoolField(TEXT("ok"), bOk))
			{
				Preview->SheetStatus = TEXT("Expected JSON from Apps Script. Check the /exec deployment access setting."); return;
			}
			if (!bOk)
			{
				FString Message;
				Reply->TryGetStringField(TEXT("error"), Message);
				Preview->SheetStatus = TEXT("Sheet rejected request: ") + Message.Left(300); return;
			}
			FString Id, UpdatedAt;
			double Revision = 0;
			if (!Reply->TryGetStringField(TEXT("profileId"), Id) || Id != RequestedId || !Reply->TryGetNumberField(TEXT("revision"), Revision)
				|| Revision < 1 || Revision > MAX_int32 || Revision != FMath::FloorToDouble(Revision) || !Reply->TryGetStringField(TEXT("updatedAtUTC"), UpdatedAt)
				|| (bHadProfile && (!Target.IsValid() || Preview->Profile != Target.Get() || Target->SheetProfileId != RequestedId))
				|| (!bHadProfile && (Preview->Profile || Preview->NewProfileId.TrimStartAndEnd() != RequestedId)))
			{
				Preview->SheetStatus = TEXT("Response identity/revision is invalid, or the target profile changed. Local data was not updated."); return;
			}
			UTerVFXEnvironmentProfile* TargetProfile = Target.Get();
			if (bPublish)
			{
				const FScopedTransaction Transaction(FText::FromString(TEXT("Record published VFX environment revision")));
				TargetProfile->Modify();
				TargetProfile->SheetRevision = static_cast<int32>(Revision);
				TargetProfile->SheetUpdatedAt = UpdatedAt;
				TargetProfile->MarkPackageDirty();
				Preview->SheetStatus = FString::Printf(TEXT("Published %s revision %d. Save the DA to keep its revision record."), *Id, TargetProfile->SheetRevision);
				return;
			}
			if ((GEditor && GEditor->PlayWorld) || !Preview->GetWorld() || Preview->GetWorld()->WorldType != EWorldType::Editor)
			{
				Preview->SheetStatus = TEXT("PIE started during the download. Fetch again outside PIE; local data was not updated."); return;
			}
			FString Snapshot, ImportError;
			UTerVFXEnvironmentProfile* Imported = nullptr;
			if (!Reply->TryGetStringField(TEXT("snapshotJson"), Snapshot)
				|| !TerVFXEnvironmentSheet::ImportFetchedSnapshot(TargetProfile, RequestedId, Snapshot, static_cast<int32>(Revision), UpdatedAt, Imported, ImportError))
			{
				Preview->SheetStatus = TEXT("Download was not imported: ") + ImportError; return;
			}
			if (Preview->Profile != Imported)
			{
				const FScopedTransaction Transaction(FText::FromString(TEXT("Select received VFX environment profile")));
				Preview->Modify();
				Preview->Profile = Imported;
				Preview->MarkPackageDirty();
			}
			Preview->SheetStatus = FString::Printf(TEXT("Fetched %s revision %d. Save this profile. Sky/Weather are stored inside it. Click Apply Selected Profile to change the map."), *Id, Imported->SheetRevision);
		});
		const FHttpRequestCompleteDelegate Complete = Request->OnProcessRequestComplete();
		Request->OnProcessRequestComplete().BindLambda([Complete](FHttpRequestPtr SentRequest, FHttpResponsePtr Response, bool bSucceeded)
		{
			// UE's Curl backend keeps its explicit POST Content-Length after the Apps Script
			// redirect to a bodyless GET. Google rejects that GET with 400, although doPost
			// already ran. Fetch the generated response URL with a fresh GET; never repeat POST.
			const FString ResponseUrl = SentRequest.IsValid() ? SentRequest->GetEffectiveURL() : FString();
			if (bSucceeded && Response.IsValid() && Response->GetResponseCode() == 400
				&& ResponseUrl.StartsWith(TEXT("https://script.googleusercontent.com/macros/echo?")))
			{
				const auto ContentRequest = FHttpModule::Get().CreateRequest();
				ContentRequest->SetURL(ResponseUrl);
				ContentRequest->SetVerb(TEXT("GET"));
				ContentRequest->SetTimeout(45);
				ContentRequest->OnProcessRequestComplete() = Complete;
				if (!ContentRequest->ProcessRequest()) { Complete.ExecuteIfBound(ContentRequest, nullptr, false); }
				return;
			}
			Complete.ExecuteIfBound(SentRequest, Response, bSucceeded);
		});
		if (!Request->ProcessRequest()) { Preview->bSheetRequestInFlight = false; Preview->SheetStatus = TEXT("Could not start the sheet request."); }
	}
}

void ATerVFXEnvironmentPreview::PublishProfileToSheet() { RequestProfile(this, true); }
void ATerVFXEnvironmentPreview::FetchProfileFromSheet() { RequestProfile(this, false); }
