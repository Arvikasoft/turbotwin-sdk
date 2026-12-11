// Copyright 2026 Arvikasoft.


#include "GenericUtilityFunctions.h"
#include "Serialization/JsonSerializer.h"
#include "Kismet/KismetStringLibrary.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SConstraintCanvas.h"


UWorld* UGenericUtilityFunctions::GetEditorOrGameWorld(const UObject* ContextObject)
{

    // First try to get the world from the context object
    if (ContextObject)
    {
        if (UWorld* World = ContextObject->GetWorld())
        {
            return World;
        }
    }

    // If no valid world is found, check global engine world contexts
    // Priority: PIE/Game > Editor (spawn in PIE if running, otherwise editor)
    if (GEngine)
    {
        UWorld* EditorWorld = nullptr;

        // Iterate through all world contexts
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            if (!Context.World())
            {
                continue;
            }

            // PIE and Game worlds have highest priority - return immediately
            if (Context.WorldType == EWorldType::PIE || Context.WorldType == EWorldType::Game)
            {
                return Context.World();
            }

            // Cache editor world as fallback
            if (Context.WorldType == EWorldType::Editor && !EditorWorld)
            {
                EditorWorld = Context.World();
            }
        }

        // Return editor world if no PIE/Game world was found
        if (EditorWorld)
        {
            return EditorWorld;
        }
    }

    return nullptr; // No valid world found
}


FText UGenericUtilityFunctions::FormatJson(const FString& InputText)
{
    TArray<FString> Lines;
    InputText.ParseIntoArrayLines(Lines);

    FString FormattedText;

    const FRegexPattern PatternBothSides(TEXT("\"([^\"]*)\"\\s*:\\s*\"([^\"]*)\""));
    const FRegexPattern PatternLeftSide(TEXT("\"[^\"]*\":"));
    const FRegexPattern PatternRightSide(TEXT(":\\s*([^\"\\s][a-zA-Z0-9]*)"));
    const FRegexPattern PatternSingleString(TEXT("\"([^\"]*)\""));

    for (const FString& Line : Lines)
    {
        FRegexMatcher MatcherBothSides(PatternBothSides, Line);
        FRegexMatcher MatcherLeftSide(PatternLeftSide, Line);
        FRegexMatcher MatcherSingleString(PatternSingleString, Line);

        if (MatcherBothSides.FindNext())
        {
            FString FormattedLine = ReplaceStringsAroundColon(Line);
            FormattedText += FormattedLine;
        }
        else if (MatcherLeftSide.FindNext())
        {
            FString FormattedLine = ReplaceStringBeforeColon(Line);
            FormattedLine = ReplaceStringAfterColon(FormattedLine);
            FormattedText += FormattedLine;
        }
        else if (MatcherSingleString.FindNext())
        {
            FString FormattedLine;
            FString MatchedSubstring = MatcherSingleString.GetCaptureGroup(1);

            int32 LeadingSpaces = CountLeadingSpaces(Line);
            if (LeadingSpaces)
            {
                for (int32 Index = 0; Index < LeadingSpaces; ++Index)
                {
                    FormattedLine += " ";
                }
            }

            FString FormattedLineToBeAppended;
            if (MatchedSubstring.IsNumeric())
            {
                FormattedLineToBeAppended = FString::Printf(TEXT("<VALUE_NUM>%s</>"), *MatchedSubstring);
            }
            else if (MatchedSubstring == "true" || MatchedSubstring == "false")
            {
                FormattedLineToBeAppended = FString::Printf(TEXT("<VALUE_BOOL>%s</>"), *MatchedSubstring);
            }
            else
            {
                FormattedLineToBeAppended = FString::Printf(TEXT("<VALUE>\"%s\"</>"), *MatchedSubstring);
            }

            FormattedLine += FormattedLineToBeAppended;

            if (Line.EndsWith(","))
            {
                FormattedLine += ",";
            }

            FormattedText += FormattedLine;
        }
        else
        {
            FormattedText += Line;  
        }
        FormattedText += "\n";
    }
    return FText::FromString(FormattedText);
}

int32 UGenericUtilityFunctions::CountLeadingSpaces(const FString& Line)
{
    int32 Count = 0;
    for (int32 Index = 0; Index < Line.Len(); ++Index)
    {
        TCHAR Char = Line[Index];
        if (FChar::IsWhitespace(Char))
        {
            if (Char == TEXT('\t'))
            {
                Count += 4;
            }
            else if (Char == TEXT(' '))
            {
                Count++;
            }
        }
        else if (FChar::IsAlnum(Char))
        {
            break;
        }
    }
    return Count;
}

FString UGenericUtilityFunctions::ReplaceStringBeforeColon(const FString& Input) {

    FRegexPattern Pattern(TEXT("\"([^\"]*)\":"));
    FRegexMatcher Matcher(Pattern, Input);

    FString Result = Input;
    int32 Offset = 0;

    while (Matcher.FindNext())
    {
        int32 MatchStart = Matcher.GetMatchBeginning() + Offset;
        int32 MatchEnd = Matcher.GetMatchEnding() + Offset;
        FString MatchedGroup = Matcher.GetCaptureGroup(1);
        FString Replacement;
        
        if (MatchedGroup.StartsWith("@"))
        {
            Replacement = FString::Printf(TEXT("<KEY>\"</><KEY_AT>%s</><KEY>\"</>:"), *MatchedGroup);
        }
        else
        {
            Replacement = FString::Printf(TEXT("<KEY>\"%s\"</>:"), *MatchedGroup);
        }

        Result = Result.Left(MatchStart) + Replacement + Result.Mid(MatchEnd);
        Offset += Replacement.Len() - (MatchEnd - MatchStart);
    }
    return Result;
}

FString UGenericUtilityFunctions::ReplaceStringAfterColon(const FString& Input) {
    FRegexPattern Pattern(TEXT(":\\s*([a-zA-Z0-9]+)"));
    FRegexMatcher Matcher(Pattern, Input);

    FString Result = Input;
    int32 Offset = 0;

    while (Matcher.FindNext())
    {
        int32 MatchStart = Matcher.GetMatchBeginning() + Offset;
        int32 MatchEnd = Matcher.GetMatchEnding() + Offset;
        FString MatchedSubstring = Matcher.GetCaptureGroup(1);
        FString Replacement;

        if (MatchedSubstring.IsNumeric())
        {
            Replacement = FString::Printf(TEXT(": <VALUE_NUM>%s</>"), *MatchedSubstring);
        }
        else if (MatchedSubstring == "true" || MatchedSubstring == "false")
        {
            Replacement = FString::Printf(TEXT(": <VALUE_BOOL>%s</>"), *MatchedSubstring);
        }
        else
        {
            Replacement = FString::Printf(TEXT(": <VALUE_NO_QUOTE>%s</>"), *MatchedSubstring);
        }

        Result = Result.Left(MatchStart) +Replacement + Result.Mid(MatchEnd);
        Offset += Replacement.Len() - (MatchEnd - MatchStart);
    }

    return Result;
}

FString UGenericUtilityFunctions::ReplaceStringsAroundColon(const FString& Input)
{
    FRegexPattern Pattern(TEXT("\"([^\"]*)\"\\s*:\\s*\"([^\"]*)\""));
    FRegexMatcher Matcher(Pattern, Input);
    FString Result = Input;

    while (Matcher.FindNext()) {
        int32 MatchStart = Matcher.GetMatchBeginning();
        int32 MatchEnd = Matcher.GetMatchEnding();

        FString StringLeft = Matcher.GetCaptureGroup(1);
        FString StringRight = Matcher.GetCaptureGroup(2);
        FString Replacement;
        if (StringLeft.StartsWith("@"))
        {
            Replacement = FString::Printf(TEXT("<KEY>\"</><KEY_AT>%s</><KEY>\"</>: <VALUE>\"%s\"</>"), *StringLeft.TrimStartAndEnd(), *StringRight.TrimStartAndEnd());
        }
        else
        {
            Replacement = FString::Printf(TEXT("<KEY>\"%s\"</>: <VALUE>\"%s\"</>"), *StringLeft.TrimStartAndEnd(), *StringRight.TrimStartAndEnd());
        }
        Result = Result.Left(MatchStart) + Replacement + Result.Mid(MatchEnd);
    }
    return Result;
}

FText UGenericUtilityFunctions::FormatSearchTermRichText(const FString& OriginalText, const FString& SearchTerm)
{
    auto Index = UKismetStringLibrary::FindSubstring(OriginalText, SearchTerm);
    auto LengthOfSearchTerm = SearchTerm.Len();
    auto SubstringToBeFormatted = UKismetStringLibrary::GetSubstring(OriginalText, Index, LengthOfSearchTerm);
    auto FormattedSubstring = FString::Printf(TEXT("<H>%s</>"), *SubstringToBeFormatted);
    auto FormattedText = FText::FromString(UKismetStringLibrary::Replace(OriginalText, SubstringToBeFormatted, FormattedSubstring));

    return FormattedText;
}  

bool UGenericUtilityFunctions::RemoveTopLevelWidget(UObject* WorldContextObject, TSubclassOf<UUserWidget> WidgetClass)
{
    TArray<UUserWidget*> FoundWidgets;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(WorldContextObject, FoundWidgets, WidgetClass);

    if (FoundWidgets.IsValidIndex(0))
    {
        auto Widget = FoundWidgets[0];
        if (Widget)
        {
            Widget->RemoveFromParent();
            return true;
        }
    }
    return false;
}

bool UGenericUtilityFunctions::IsPrecededOrSucceededByAlnum(const FString& SourceString, const FString& SubString)
{
    int32 StartIndex;
    if (SourceString.FindChar(SubString[0], StartIndex))
    {
        int32 SubStringLength = SubString.Len();
        StartIndex = SourceString.Find(SubString);

        if (StartIndex != INDEX_NONE)
        {
            bool PrecededByAlnum = false;
            bool SucceededByAlnum = false;

            if (StartIndex > 0)
            {
                TCHAR PrecedingChar = SourceString[StartIndex - 1];
                PrecededByAlnum = FChar::IsAlnum(PrecedingChar);
            }

            if (StartIndex + SubStringLength < SourceString.Len())
            {
                TCHAR SucceedingChar = SourceString[StartIndex + SubStringLength];
                SucceededByAlnum = FChar::IsAlnum(SucceedingChar);
            }

            return PrecededByAlnum || SucceededByAlnum;
        }
    }

    return false;
}


bool UGenericUtilityFunctions::RegexValidator(FString RegexPattern, FString TextToValidate, FString& NonMatchingText) {
    const FRegexPattern Pattern(*RegexPattern);
    FRegexMatcher Matcher(Pattern, TextToValidate);

    if (Matcher.FindNext() && Matcher.GetMatchBeginning() == 0 && Matcher.GetMatchEnding() == TextToValidate.Len()) {
        // The entire text matches the pattern
        NonMatchingText = "";
        return true;
    }

    // The entire text does not match, find the non-matching part
    if (Matcher.FindNext()) {
        int32 MatchEnd = Matcher.GetMatchEnding();
        NonMatchingText = TextToValidate.RightChop(MatchEnd);
    }
    else {
        // If no match is found, the entire text is non-matching
        NonMatchingText = TextToValidate;
    }

    return false;
}

TArray<UObject*> UGenericUtilityFunctions::GetReferencedAssets(UObject* Asset) {

    TArray<UObject*> ReferencedAssets;

#if WITH_EDITOR

    if (!Asset) {
        UE_LOG(LogTemp, Warning, TEXT("GetReferencedAssets: Asset is null"));
        return ReferencedAssets;
    }

    FString LeftKeep;
    FString RightDiscard;
    Asset->GetPathName().Split(TEXT("."), &LeftKeep, &RightDiscard);

    // Load the Asset Registry module
    FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
    TArray<FName> AssetNames;
    bool bSuccess = AssetRegistryModule.Get().GetReferencers(*LeftKeep, AssetNames);
    if (!bSuccess) {
        UE_LOG(LogTemp, Warning, TEXT("GetReferencedAssets: GetReferencers failed for asset %s"), *LeftKeep);
        return ReferencedAssets;
    }
    
    // Convert AssetIdentifiers to UObject references
    for (const FName& AssetName : AssetNames) {
        FString AssetNameString = AssetName.ToString();
        FString FullObjectPath = AssetNameString + TEXT(".") + FPackageName::GetShortFName(AssetName).ToString();

        // Ensure the path is correct for FSoftObjectPath
        FSoftObjectPath ObjectPath(FullObjectPath);
        FAssetData AssetData = AssetRegistryModule.Get().GetAssetByObjectPath(ObjectPath);
        if (!AssetData.IsValid()) {
            UE_LOG(LogTemp, Warning, TEXT("GetReferencedAssets: Invalid AssetData for path %s"), *ObjectPath.ToString());
        }
        else {
            UObject* ReferencedAsset = AssetData.GetAsset();
            if (ReferencedAsset) {
                ReferencedAssets.Add(ReferencedAsset);
            }
        }
    }
    return ReferencedAssets;

#else

    UE_LOG(LogTemp, Error, TEXT("GetReferencedAssets function only available from editor"));
    return ReferencedAssets;

#endif

}

TArray<UObject*> UGenericUtilityFunctions::GetDependentAssets(UObject* Asset)
{
    TArray<UObject*> DependentAssets;

#if WITH_EDITOR

    if (!Asset) {
        UE_LOG(LogTemp, Warning, TEXT("GetDependentAssets: Asset is null"));
        return DependentAssets;
    }

    FString LeftKeep;
    FString RightDiscard;
    Asset->GetPathName().Split(TEXT("."), &LeftKeep, &RightDiscard);

    // Load the Asset Registry module
    FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry");
    TArray<FName> AssetNames;
    bool bSuccess = AssetRegistryModule.Get().GetDependencies(*LeftKeep, AssetNames);
    if (!bSuccess) {
        UE_LOG(LogTemp, Warning, TEXT("GetDependentAssets: GetDependencies failed for asset %s"), *LeftKeep);
        return DependentAssets;
    }

    // Convert AssetIdentifiers to UObject references
    for (const FName& AssetName : AssetNames) {
        FString AssetNameString = AssetName.ToString();
        FString FullObjectPath = AssetNameString + TEXT(".") + FPackageName::GetShortFName(AssetName).ToString();

        // Ensure the path is correct for FSoftObjectPath
        FSoftObjectPath ObjectPath(FullObjectPath);
        FAssetData AssetData = AssetRegistryModule.Get().GetAssetByObjectPath(ObjectPath);
        if (!AssetData.IsValid()) {
            UE_LOG(LogTemp, Warning, TEXT("GetDependentAssets: Invalid AssetData for path %s"), *ObjectPath.ToString());
        }
        else {
            UObject* DependentAsset = AssetData.GetAsset();
            if (DependentAsset) {
                DependentAssets.Add(DependentAsset);
            }
        }
    }
    return DependentAssets;

#else
    
    UE_LOG(LogTemp, Error, TEXT("GetDependentAssets function only available from editor"));
    return DependentAssets;

#endif
}

void UGenericUtilityFunctions::SetWidgetVisibility(UWidget* Widget, bool bVisible)
{
    Widget->SetVisibility(bVisible ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

TSharedPtr<SWindow> UGenericUtilityFunctions::SpawnWindow(TSharedRef<SWidget> Widget,\
   FText Title, bool bSupportMaximize, bool bSupportMinimize)
{
    return SpawnWindowEx(Widget, Title, EHorizontalAlignment::HAlign_Center, bSupportMaximize, bSupportMinimize);
}

TSharedPtr<SWindow> UGenericUtilityFunctions::SpawnWindowEx(TSharedRef<SWidget> Widget,
   FText Title, EHorizontalAlignment HAlign, bool bSupportMaximize, bool bSupportMinimize)
{
    auto WorkArea = FSlateApplication::Get().GetPreferredWorkArea();
    auto Height = WorkArea.Bottom - WorkArea.Top;
    auto Width = WorkArea.Right - WorkArea.Left;
    auto Window = SNew(SWindow)
        .Title(Title)
        .SupportsMaximize(bSupportMaximize)
        .SupportsMinimize(bSupportMinimize)
        .SizingRule(ESizingRule::Autosized)
        .IsTopmostWindow(true)
        [
            SNew(SBox)
                .MaxDesiredWidth(Width/2)
                .MaxDesiredHeight(Height/2)
                [
                    Widget
                ]
        ];

    FSlateApplication::Get().AddWindow(Window);

    // Position window based on alignment
    if (HAlign == EHorizontalAlignment::HAlign_Left)
    {
        Window->MoveWindowTo(FVector2D(WorkArea.Left + 10, WorkArea.Top + 100));
    }

    return Window;
}

void UGenericUtilityFunctions::CloseWindow(TSharedPtr<SWindow> WindowRef)
{
    if (WindowRef)
    {
        WindowRef->RequestDestroyWindow();
        WindowRef.Reset();
    }
}

bool UGenericUtilityFunctions::CompareStringsDetailed(const FString& StringA, const FString& StringB, FString& Mismatch)
{
    //Make sure the strings are same new line format
    FString NormalizedA = StringA.Replace(TEXT("\r\n"), TEXT("\n")).TrimStartAndEnd();
    FString NormalizedB = StringB.Replace(TEXT("\r\n"), TEXT("\n")).TrimStartAndEnd();

    int32 LenA = NormalizedA.Len();
    int32 LenB = NormalizedB.Len();

    //Check for same length on strings
    if (LenA != LenB)
    {
        Mismatch = FString::Printf(TEXT("Strings have different lengths: A = %d, B = %d"), LenA, LenB);
        return false;
    }

    //Check same contents in string
    for (int32 Index = 0; Index < LenA; ++Index)
    {
        if (NormalizedA[Index] != NormalizedB[Index])
        {
            Mismatch = FString::Printf(TEXT("Mismatch at index %d: A = '%c' (0x%02X), B = '%c' (0x%02X)"),
                Index,
                NormalizedA[Index], NormalizedA[Index],
                NormalizedB[Index], NormalizedB[Index]
            );
            return false;
        }
    }

    return true;
}

void UGenericUtilityFunctions::SpawnWindow(UWidget* Widget, FText Title,  bool bResizable, FVector2D InitialSizeIfResizable, bool bSupportMaximize, bool bSupportMinimize)
{
    auto WorkArea = FSlateApplication::Get().GetPreferredWorkArea();
    auto Height = WorkArea.Bottom - WorkArea.Top;
    auto Width = WorkArea.Right - WorkArea.Left;
    auto Window = SNew(SWindow)
        .Title(Title)
        .SupportsMaximize(bSupportMaximize)
        .SupportsMinimize(bSupportMinimize)
        .ClientSize(InitialSizeIfResizable)
        .SizingRule(bResizable ? ESizingRule::UserSized : ESizingRule::Autosized)
        .IsTopmostWindow(true)
        [
            SNew(SBox)
                .MaxDesiredWidth(Width / 2)
                .MaxDesiredHeight(Height / 2)
                [
                    Widget->TakeWidget()
                ]
        ];
    FSlateApplication::Get().AddWindow(Window);
}

void UGenericUtilityFunctions::CloseWindow(FText Title)
{
    TArray<TSharedRef<SWindow>> AllWindows = FSlateApplication::Get().GetTopLevelWindows();
    for (TSharedRef<SWindow>& Window : AllWindows)
    {
        if (Window->GetTitle().EqualTo(Title))
        {
            Window->RequestDestroyWindow();
            break;
        }
    }
}

void UGenericUtilityFunctions::SpawnWidgetContextMenu(UUserWidget* Widget, UUserWidget* Parent, FVector2D Position)
{
    if (Widget && Parent)
    {
        TSharedRef<SWidget> WidgetSlate = Widget->TakeWidget();
        TSharedRef<SWidget> ParentSlate = Parent->TakeWidget();

        FSlateApplication::Get().PushMenu(ParentSlate,
            FWidgetPath(), WidgetSlate, Position,
            FPopupTransitionEffect(FPopupTransitionEffect::ContextMenu));
    }
}

void UGenericUtilityFunctions::CloseWidgetContextMenu()
{
    FSlateApplication::Get().DismissAllMenus();
}

TSharedPtr<SWidget> UGenericUtilityFunctions::AddToViewport(TSharedRef<SWidget> Widget,
    EHorizontalAlignment HAlign, EVerticalAlignment VAlign, FMargin Padding, int32 ZOrder)
{
    if (!GEngine || !GEngine->GameViewport)
    {
        return nullptr;
    }

    // Create a container with alignment
    TSharedRef<SConstraintCanvas> Container = SNew(SConstraintCanvas);

    // Fill on both axes: stretch over the whole viewport, Padding as insets.
    if (HAlign == EHorizontalAlignment::HAlign_Fill && VAlign == EVerticalAlignment::VAlign_Fill)
    {
        Container->AddSlot()
            .Anchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f))
            .Offset(Padding)
            [
                Widget
            ];
        GEngine->GameViewport->AddViewportWidgetContent(Container, ZOrder);
        return Container;
    }

    // Determine anchors based on alignment
    FAnchors Anchors;
    FVector2D Alignment;

    switch (HAlign)
    {
    case EHorizontalAlignment::HAlign_Left:
        Anchors.Minimum.X = 0.0f;
        Anchors.Maximum.X = 0.0f;
        Alignment.X = 0.0f;
        break;
    case EHorizontalAlignment::HAlign_Center:
        Anchors.Minimum.X = 0.5f;
        Anchors.Maximum.X = 0.5f;
        Alignment.X = 0.5f;
        break;
    case EHorizontalAlignment::HAlign_Right:
        Anchors.Minimum.X = 1.0f;
        Anchors.Maximum.X = 1.0f;
        Alignment.X = 1.0f;
        break;
    default:
        Anchors.Minimum.X = 0.0f;
        Anchors.Maximum.X = 0.0f;
        Alignment.X = 0.0f;
        break;
    }

    switch (VAlign)
    {
    case EVerticalAlignment::VAlign_Top:
        Anchors.Minimum.Y = 0.0f;
        Anchors.Maximum.Y = 0.0f;
        Alignment.Y = 0.0f;
        break;
    case EVerticalAlignment::VAlign_Center:
        Anchors.Minimum.Y = 0.5f;
        Anchors.Maximum.Y = 0.5f;
        Alignment.Y = 0.5f;
        break;
    case EVerticalAlignment::VAlign_Bottom:
        Anchors.Minimum.Y = 1.0f;
        Anchors.Maximum.Y = 1.0f;
        Alignment.Y = 1.0f;
        break;
    default:
        Anchors.Minimum.Y = 0.0f;
        Anchors.Maximum.Y = 0.0f;
        Alignment.Y = 0.0f;
        break;
    }

    // Calculate offset based on padding and alignment
    FVector2D Offset(0.0f, 0.0f);
    if (HAlign == EHorizontalAlignment::HAlign_Left)
    {
        Offset.X = Padding.Left;
    }
    else if (HAlign == EHorizontalAlignment::HAlign_Right)
    {
        Offset.X = -Padding.Right;
    }

    if (VAlign == EVerticalAlignment::VAlign_Top)
    {
        Offset.Y = Padding.Top;
    }
    else if (VAlign == EVerticalAlignment::VAlign_Bottom)
    {
        Offset.Y = -Padding.Bottom;
    }

    Container->AddSlot()
        .Anchors(Anchors)
        .Offset(FMargin(Offset.X, Offset.Y, 0.0f, 0.0f))
        .Alignment(Alignment)
        .AutoSize(true)
        [
            Widget
        ];

    // Add to viewport at a high Z-order so it's on top
    GEngine->GameViewport->AddViewportWidgetContent(Container, 100);

    return Container;
}

void UGenericUtilityFunctions::RemoveFromViewport(TSharedPtr<SWidget> Widget)
{
    if (!GEngine || !GEngine->GameViewport || !Widget.IsValid())
    {
        return;
    }

    GEngine->GameViewport->RemoveViewportWidgetContent(Widget.ToSharedRef());
}
