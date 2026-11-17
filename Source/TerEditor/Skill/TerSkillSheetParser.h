#pragma once

#include "GoogleSheetParserBase.h"
#include "Engine/EngineTypes.h"
#include "TerSkillSheetParser.generated.h"

class UTerSkillSet;

/**
 * Skill sheet → DA_Skill_<RowName> (UTerSkillDefinition) and the TargetSkillSet list, in sheet order.
 * 시트 열: RowName, SkillTag, DisplayName, Description, Price, Effect, Parameters.
 * Parameters는 쉼표로 구분하며 20%는 숫자 20으로 저장한다. 빈 Effect와 Parameters도 DA에 반영한다.
 * Icon과 기본 습득 여부는 기존 DA 설정을 유지한다.
 */
UCLASS()
class TEREDITOR_API UTerSkillSheetParser : public UGoogleSheetParserBase
{
	GENERATED_BODY()

public:
	UTerSkillSheetParser();

protected:
	virtual bool OnParseComplete(FString& OutError) override;

	/** Its Skills list is replaced with the sheet rows, in order. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill|Sheet")
	TObjectPtr<UTerSkillSet> TargetSkillSet;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Skill|Sheet", meta=(LongPackageName, DisplayName="Data Asset Folder Path"))
	FDirectoryPath DataAssetDirectory;
};
