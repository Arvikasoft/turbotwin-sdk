// Copyright 2026 Arvikasoft.

#include "Slate/DtdlComplexSchemaWidgets/SArraySubWidget.h"
#include "Slate/STwinPropertyListWidget.h"
#include "STDBFunctionLibrary.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FArrayEditorTest, "TurboTwin.UI.ArrayEditor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FArrayEditorTest::RunTest(const FString& Parameters)
{
	// Boolean is tag 0. Loading one must build its rows, and reading it back must not empty it.
	const TSharedRef<SArraySubWidget> Flags = SNew(SArraySubWidget).Label(FText::FromString(TEXT("Flags")));
	Flags->SetData(FTTcArrayValueType::Boolean({true, false, true}));
	Flags->RefreshDataFromWidgets();
	TestTrue(TEXT("Boolean array keeps its values"), Flags->GetData() == FTTcArrayValueType::Boolean({true, false, true}));
	TestEqual(TEXT("the label is the property name"), Flags->GetPropertyName(), FString(TEXT("Flags")));

	const TSharedRef<SArraySubWidget> Shorts = SNew(SArraySubWidget).Label(FText::FromString(TEXT("Shorts")));
	Shorts->SetData(FTTcArrayValueType::Short({1, 2}));
	Shorts->RefreshDataFromWidgets();
	TestTrue(TEXT("Short array keeps its values"), Shorts->GetData() == FTTcArrayValueType::Short({1, 2}));

	// The loader's choice per array property: the saved array, else an empty one of the schema element type.
	using EType = ETTcPrimitiveSchemaTypeType;
	const auto Load = &USTDBFunctionLibrary::ArrayValueFor;
	const FTTcComplexValueType EmptyStrings = FTTcComplexValueType::Array(FTTcArrayValueType::String({}));
	const FTTcComplexValueType OneString = FTTcComplexValueType::Array(FTTcArrayValueType::String({TEXT("a")}));
	const FTTcComplexValueType OneInteger = FTTcComplexValueType::Array(FTTcArrayValueType::Integer({1}));
	const FTTcComplexValueType NotArray = FTTcComplexValueType::Map(FTTcMapValueType::String({}));
	TestTrue(TEXT("never saved: typed empty"), Load(EType::Integer, nullptr) == FTTcArrayValueType::Integer({}));
	TestTrue(TEXT("never saved: Uuid"), Load(EType::Uuid, nullptr) == FTTcArrayValueType::Uuid({}));
	TestTrue(TEXT("never saved: Date"), Load(EType::Date, nullptr) == FTTcArrayValueType::Date({}));
	TestTrue(TEXT("never saved: Bytes"), Load(EType::Bytes, nullptr) == FTTcArrayValueType::Bytes({}));
	TestTrue(TEXT("stale String([]) on Integer: typed empty"), Load(EType::Integer, &EmptyStrings) == FTTcArrayValueType::Integer({}));
	TestTrue(TEXT("saved strings on Integer are kept"), Load(EType::Integer, &OneString) == FTTcArrayValueType::String({TEXT("a")}));
	TestTrue(TEXT("saved Integer array is kept"), Load(EType::Integer, &OneInteger) == FTTcArrayValueType::Integer({1}));
	TestTrue(TEXT("String([]) on String is kept"), Load(EType::String, &EmptyStrings) == FTTcArrayValueType::String({}));
	TestTrue(TEXT("non-array saved value: typed empty"), Load(EType::Integer, &NotArray) == FTTcArrayValueType::Integer({}));

	// The Slate twin editor's property list hands every array back on Save, under its own name.
	FSTDBTypeHolder In;
	In.AddArray(TEXT("Flags"), FTTcArrayValueType::Boolean({true, false}));
	In.AddArray(TEXT("Ids"), FTTcArrayValueType::Uuid({TEXT("6f1c0c3e-1b2a-4c5d-8e9f-0a1b2c3d4e5f")}));
	const TSharedRef<STwinPropertyListWidget> List = SNew(STwinPropertyListWidget);
	List->PopulatePropertiesInUi(In, false);
	const FSTDBTypeHolder Saved = List->GetPropertiesFromUi();
	if (TestEqual(TEXT("both arrays come back"), Saved.ArrayTypes.Num(), In.ArrayTypes.Num()))
	{
		for (int32 i = 0; i < In.ArrayTypes.Num(); ++i)
		{
			TestEqual(TEXT("array name kept"), Saved.ArrayTypes[i].Name, In.ArrayTypes[i].Name);
			TestTrue(*FString::Printf(TEXT("array '%s' value kept"), *In.ArrayTypes[i].Name), Saved.ArrayTypes[i].Data == In.ArrayTypes[i].Data);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
