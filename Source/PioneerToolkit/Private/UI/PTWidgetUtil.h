#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/PanelWidget.h"
#include "Components/WidgetSwitcher.h"
#include "Layout/Geometry.h"

/** Helpers to find game widgets on screen and to place our own widgets next to them */
namespace PTWidgetUtil
{
	/** True if the widget is really on screen: visible up to the window, active in every widget switcher, not faded out */
	inline bool IsShown(UWidget* Widget)
	{
		if (!Widget) return false;
		const TSharedPtr<SWidget> Slate = Widget->GetCachedWidget();
		if (!Slate.IsValid()) return false;
		const FVector2D Size = FVector2D(Slate->GetCachedGeometry().GetLocalSize());
		if (Size.X < 2.f || Size.Y < 2.f) return false;

		bool bReachedWindow = false;
		int32 Guard = 0;
		for (TSharedPtr<SWidget> It = Slate; It.IsValid() && Guard++ < 200; It = It->GetParentWidget())
		{
			if (!It->GetVisibility().IsVisible()) return false;
			if (It->Advanced_IsWindow()) { bReachedWindow = true; break; }
		}
		if (!bReachedWindow) return false;

		UWidget* Current = Widget;
		Guard = 0;
		while (Current && Guard++ < 200)
		{
			if (Current->GetRenderOpacity() < 0.05f) return false;
			if (UPanelWidget* Parent = Current->GetParent())
			{
				if (const UWidgetSwitcher* Switcher = Cast<UWidgetSwitcher>(Parent))
				{
					if (Switcher->GetActiveWidget() != Current) return false;
				}
				Current = Parent;
				continue;
			}
			const UWidgetTree* Tree = Cast<UWidgetTree>(Current->GetOuter());
			UUserWidget* Owner = Tree ? Cast<UUserWidget>(Tree->GetOuter()) : nullptr;
			Current = (Owner && Owner != Current) ? Owner : nullptr;
		}
		return true;
	}

	/** Absolute rectangle of a Slate widget converted into our own local space */
	inline bool GetLocalRect(const TSharedPtr<SWidget>& Slate, const FGeometry& Ours, FVector2D& OutPos, FVector2D& OutSize)
	{
		if (!Slate.IsValid()) return false;
		const FGeometry& Geo = Slate->GetCachedGeometry();
		OutPos = Ours.AbsoluteToLocal(FVector2D(Geo.GetAbsolutePosition()));
		OutSize = FVector2D(Geo.GetAbsoluteSize()) / FMath::Max(Ours.Scale, 0.01f);
		return true;
	}

	inline bool GetLocalRect(UWidget* Widget, const FGeometry& Ours, FVector2D& OutPos, FVector2D& OutSize)
	{
		return Widget && GetLocalRect(Widget->GetCachedWidget(), Ours, OutPos, OutSize);
	}

	/** Every user widget below Root (nested widget trees included), parents before children */
	inline void CollectUserWidgets(UWidget* Widget, TArray<UUserWidget*>& Out, int32 Depth = 0)
	{
		if (!Widget || Depth > 40 || Out.Num() > 800) return;
		if (UUserWidget* User = Cast<UUserWidget>(Widget))
		{
			if (Depth > 0) Out.Add(User);
			if (User->WidgetTree) CollectUserWidgets(User->WidgetTree->RootWidget, Out, Depth + 1);
			return;
		}
		if (UPanelWidget* Panel = Cast<UPanelWidget>(Widget))
		{
			for (int32 i = 0; i < Panel->GetChildrenCount(); ++i) CollectUserWidgets(Panel->GetChildAt(i), Out, Depth + 1);
		}
	}
	/** the big window inside an interact widget (first shown user widget with "Window" in its class name), else the widget itself */
	inline UWidget* FindWindow(UUserWidget* Interact)
	{
		TArray<UUserWidget*> All;
		CollectUserWidgets(Interact, All);
		for (UUserWidget* Widget : All)
		{
			if (!Widget->GetClass()->GetName().Contains(TEXT("Window"))) continue;
			const TSharedPtr<SWidget> Slate = Widget->GetCachedWidget();
			if (!Slate.IsValid()) continue;
			const FVector2D Size = FVector2D(Slate->GetCachedGeometry().GetLocalSize());
			if (Size.X > 150.f && Size.Y > 150.f && IsShown(Widget)) return Widget;
		}
		return Interact;
	}
}
