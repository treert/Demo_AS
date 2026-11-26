#include "AngelscriptTypeExporterModule.h"
#include "TypeDeclarationExporter.h"

#include "AngelscriptCodeModule.h"
#include "AngelscriptManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ToolMenus.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "AngelscriptTypeExporter"

namespace
{
	bool IsRunningTypeExporterCommandlet()
	{
		if (!IsRunningCommandlet())
			return false;

		FString RunToken;
		if (!FParse::Value(FCommandLine::Get(), TEXT("-run="), RunToken))
			return false;

		return RunToken.Equals(TEXT("AngelscriptTypeExporter"), ESearchCase::IgnoreCase)
			|| RunToken.Equals(TEXT("AngelscriptTypeExporterCommandlet"), ESearchCase::IgnoreCase)
			|| RunToken.EndsWith(TEXT(".AngelscriptTypeExporter"), ESearchCase::IgnoreCase)
			|| RunToken.EndsWith(TEXT(".AngelscriptTypeExporterCommandlet"), ESearchCase::IgnoreCase);
	}

	void ConfigureExporterCommandletEnvironment(FDelegateHandle& OutFilterScriptFilesHandle)
	{
		(void)OutFilterScriptFilesHandle;

		const TCHAR* CmdLine = FCommandLine::Get();

		// Include editor-only bound types and CPF_EditorOnly properties so headless
		// commandlet output matches the interactive Tools menu export.
		if (!FParse::Param(CmdLine, TEXT("as-force-preprocess-editor-code"))
			&& !FParse::Param(CmdLine, TEXT("as-force-disable-editor-code"))
			&& !FParse::Param(CmdLine, TEXT("as-simulate-cooked")))
		{
			FCommandLine::Append(TEXT(" -as-force-preprocess-editor-code"));
		}

		// Avoid rewriting Script/Binds.Cache during a read-only declaration export
		// (especially important in Perforce workspaces where tracked files are read-only).
		if (!FParse::Param(CmdLine, TEXT("as-skip-write-bind-db"))
			&& !FParse::Param(CmdLine, TEXT("as-write-bind-db")))
		{
			FCommandLine::Append(TEXT(" -as-skip-write-bind-db"));
		}

		// Bind the Angelscript debug server to an ephemeral port (0) so running the
		// commandlet alongside an already-open Unreal Editor never collides on the default port.
		int32 ExplicitDebugPort = 0;
		if (!FParse::Value(CmdLine, TEXT("-asdebugport="), ExplicitDebugPort))
		{
			FCommandLine::Append(TEXT(" -asdebugport=0"));
		}

#if defined(RGI_WITH_ANGELSCRIPT) && RGI_WITH_ANGELSCRIPT
		// Only C++ bindings are exported (.as script types are filtered out). Skipping all
		// .as files avoids initial script compile time, prevents .rewritten dumps, and allows
		// exporting even when workspace .as files currently have compile errors.
		OutFilterScriptFilesHandle = FAngelscriptCodeModule::GetFilterScriptFiles().AddLambda(
			[](TArray<FAngelscriptManager::FFilenamePair>& Files)
			{
				Files.Reset();
			});
#endif
	}
}

void FAngelscriptTypeExporterModule::StartupModule()
{
	if (IsRunningCommandlet())
	{
		if (IsRunningTypeExporterCommandlet())
		{
			ConfigureExporterCommandletEnvironment(FilterScriptFilesHandle);
		}
		return;
	}

	UToolMenus::RegisterStartupCallback(FSimpleDelegate::CreateRaw(this, &FAngelscriptTypeExporterModule::RegisterMenus));
}

void FAngelscriptTypeExporterModule::ShutdownModule()
{
#if defined(RGI_WITH_ANGELSCRIPT) && RGI_WITH_ANGELSCRIPT
	if (FilterScriptFilesHandle.IsValid())
	{
		FAngelscriptCodeModule::GetFilterScriptFiles().Remove(FilterScriptFilesHandle);
		FilterScriptFilesHandle.Reset();
	}
#endif

	UToolMenus::UnRegisterStartupCallback(this);

	if (UToolMenus::IsToolMenuUIEnabled())
	{
		UToolMenus::UnregisterOwner(this);
	}
}

void FAngelscriptTypeExporterModule::RegisterMenus()
{
	FToolMenuOwnerScoped OwnerScoped(this);

	UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools");
	FToolMenuSection& Section = Menu->FindOrAddSection("AngelscriptTypeExporter");

	Section.AddMenuEntry(
		"AngelscriptTypeExporter.ExportDeclarations",
		LOCTEXT("ExportTypeDeclarations", "Export Angelscript Type Declarations (.d.as)"),
		LOCTEXT("ExportTypeDeclarationsTooltip", "Export all C++ bound Angelscript types to Saved/AS-Cache/*.d.as for offline use by my-angel-script-lsp."),
		FSlateIcon(),
		FUIAction(FExecuteAction::CreateRaw(this, &FAngelscriptTypeExporterModule::ExecuteExport)));
}

void FAngelscriptTypeExporterModule::ExecuteExport()
{
	const FTypeExportResult Result = FTypeDeclarationExporter::ExportAll();

	FNotificationInfo Info(FText::FromString(Result.Summary));
	Info.bUseSuccessFailIcons = true;
	Info.ExpireDuration = 8.0f;
	FSlateNotificationManager::Get().AddNotification(Info);
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FAngelscriptTypeExporterModule, AngelscriptTypeExporter)
