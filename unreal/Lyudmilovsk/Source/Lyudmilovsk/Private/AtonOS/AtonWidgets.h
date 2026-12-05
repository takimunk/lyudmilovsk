#pragma once

#include "CoreMinimal.h"
#include "AtonStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/Text/STextBlock.h"

/** The small widgets every ATON OS program builds from (the desktop's and the lab's). A named namespace, so unity builds
 *  never see two helpers of one name. */
namespace AtonWidgets
{
	inline TSharedRef<SWidget> Label(const FString& Text, int32 Size = 15, FLinearColor Color = AtonStyle::Ink, bool bBold = false)
	{
		return SNew(STextBlock).Text(FText::FromString(Text)).Font(AtonStyle::Font(Size, bBold)).ColorAndOpacity(Color).AutoWrapText(true);
	}

	inline TSharedRef<SWidget> Panel(const FLinearColor& Color, const TSharedRef<SWidget>& Content, FMargin Padding = FMargin(0))
	{
		return SNew(SBorder).BorderImage(AtonStyle::Flat()).BorderBackgroundColor(Color).Padding(Padding)[Content];
	}

	inline TSharedRef<SWidget> Button(const FString& Text, TFunction<void()> OnClick, int32 Size = 14)
	{
		return SNew(SButton)
			.ButtonStyle(&AtonStyle::Button())
			.ContentPadding(FMargin(10, 4))
			.HAlign(HAlign_Center)
			.OnClicked_Lambda([OnClick] { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(FText::FromString(Text)).Font(AtonStyle::Font(Size)).ColorAndOpacity(AtonStyle::Ink)
			];
	}

	inline TSharedRef<SWidget> Divider(const FLinearColor& Color = AtonStyle::PaperLine)
	{
		return SNew(SBox).HeightOverride(1)[Panel(Color, SNullWidget::NullWidget)];
	}
}
