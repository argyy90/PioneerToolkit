#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class SBorder;
class STextBlock;

/** Iris animations (easter egg), made from GIFs (tools/iris_anim.py, sheets in PTIrisAnimData.h). Order = sheets in the data. */
enum class EPTIrisClip : uint8 { Wave, Talk, Joy, Walk, WalkHappy, Sit, Trip, Startle, Door, Clap, Count };

namespace PTIrisAnim
{
	/** pictures per second of all clips (like the GIFs) */
	constexpr float Fps = 10.f;
	int32 NumFrames(EPTIrisClip Clip);
	inline float Duration(EPTIrisClip Clip) { return NumFrames(Clip) / Fps; }
	/** width / height of her figure (helmet to feet), for laying her out */
	constexpr float FigureAspect = 0.62f;
	/** draws one picture of a clip. Feet = where her feet stand (local to the geometry), Height = her height (helmet to feet).
	    The sheet of a clip is decoded on its first use (a few ms) and kept for the session. */
	void Paint(EPTIrisClip Clip, int32 Frame, const FGeometry& Geometry, FSlateWindowElementList& OutDrawElements, int32 LayerId,
		const FVector2f& Feet, float Height, const FLinearColor& Tint);
}

/** Iris in the game (easter egg, after the rose was found once): a full-screen layer that is collapsed while she is away.
    She shows up at the bottom left of the screen, plays one short scene (talks with a speech bubble, jumps for joy, walks
    along the bottom of the screen, sits down tired, trips) and fades out again. Clicks go through.
    Costs nothing while she is away: collapsed (not painted), the active timer runs only during a scene. */
class SPTIrisBuddy : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPTIrisBuddy) {}
		/** color of her name in the speech bubble (menu color) */
		SLATE_ATTRIBUTE(FLinearColor, Accent)
		/** where she stands: X = feet as a fraction of the screen width, Y = feet above the bottom edge */
		SLATE_ARGUMENT(FVector2D, Spot)
		/** the player moved her (placing frame released): save it */
		SLATE_ARGUMENT(TFunction<void(FVector2D)>, OnMoved)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** talks (tip, note) with a speech bubble */
	void PlayTalk(const FText& Bubble);
	/** jumps for joy (milestone, phase, research done) */
	void PlayJoy(const FText& Bubble);
	/** walks along the bottom of the screen, in from the right (the way the GIFs walk). bTrip: trips on the way (rare easter egg).
	    bFromDoor: a door appears on the right, she comes out of it, waves and walks off to the left (the door fades) */
	void PlayStroll(bool bHappy, bool bTrip, bool bFromDoor = false);
	/** gets a fright and jumps (power outage) */
	void PlayStartle(const FText& Bubble);
	/** grown up, claps among balloons and confetti (the game is completed: Project Assembly sent off) */
	void PlayCelebrate(const FText& Bubble);
	/** placing: a frame shows the room she needs (her and her speech bubble) and can be dragged with the mouse */
	void SetPlacing(bool bOn);
	bool IsPlacing() const { return bPlacing; }
	void SetSpot(const FVector2D& InSpot) { Spot = InSpot; }
	/** sits down tired. bUntilInput: stays (sitting) until the player touches mouse or keyboard again */
	void PlaySit(const FText& Bubble, bool bUntilInput);
	/** trips and falls (fall damage) */
	void PlayTrip(const FText& Bubble);
	/** waves (test window) */
	void PlayWave(const FText& Bubble);
	/** fades out now */
	void Stop();
	bool IsBusy() const { return StartTime >= 0.0; }
	/** what she does right now is less important than something new (a walk, a tip): can be replaced */
	bool IsInterruptible() const { return !IsBusy() || bInterruptible; }

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** one part of a scene: frames First..Last of a clip, looped until Time is over (Time < 0: until the player is back) */
	struct FSeg
	{
		EPTIrisClip Clip;
		int32 First;
		int32 Last;
		float Time;
		float Speed = 0.f; // walks: Slate units per second (negative: to the left)
		float BlendIn = 0.f; // s: the last picture of the part before fades out over this one (where that part ended)
		float Scale = 1.f;   // her height for this part (the grown-up clap is taller)
	};
	/** what to draw at time T: the picture of the part, and while it blends in, the last picture of the part before */
	struct FPose
	{
		EPTIrisClip Clip = EPTIrisClip::Talk;
		int32 Frame = 0;
		float X = 0.f;
		float Scale = 1.f;
		EPTIrisClip PrevClip = EPTIrisClip::Talk;
		int32 PrevFrame = 0;
		float PrevX = 0.f;
		float PrevScale = 1.f;
		float PrevAlpha = 0.f; // 0: no blend
	};

	float Lift() const;
	void Start(TArray<FSeg>&& InSegs, const FText& Bubble, float BubbleFrom, float BubbleTo, float StartX);
	EActiveTimerReturnType OnTimer(double InCurrentTime, float InDeltaTime);
	/** where she is in the scene at time T: clip, frame, feet x (from StartX), opacity */
	FPose Sample(float T) const;
	float Opacity(float T) const;
	float Now() const;
	/** feet x where she stands (from the spot and the last screen width) */
	float StandX() const;
	void UpdateVisibility();
	FReply OnFrameDown(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply OnFrameMove(const FGeometry& Geometry, const FPointerEvent& Event);
	FReply OnFrameUp(const FGeometry& Geometry, const FPointerEvent& Event);

	TAttribute<FLinearColor> Accent;
	TSharedPtr<SBorder> Bubble;
	TSharedPtr<STextBlock> BubbleText;
	TSharedPtr<SBorder> Frame;
	FVector2D Spot = FVector2D(0.08, 6.0);
	TFunction<void(FVector2D)> OnMoved;
	bool bPlacing = false;
	bool bDragging = false;
	FVector2D DragStartMouse = FVector2D::ZeroVector; // local (to this widget)
	FVector2D DragStartSpot = FVector2D::ZeroVector;
	mutable float LastHeight = 1080.f;
	TArray<FSeg> Segs;
	double StartTime = -1.0;     // < 0: she is away
	float EndTime = 0.f;         // scene length (s); grows while she waits for the player
	bool bWaitForInput = false;
	bool bInterruptible = false;
	float BubbleFrom = 0.f, BubbleTo = 0.f;
	float StartX = 0.f;          // feet x at the start (Slate units from the left edge)
	float CurX = 0.f;            // feet x now (for the bubble)
	mutable float LastWidth = 1920.f; // screen width seen in the last paint
	bool bOnFloor = false;       // walk / door: along the bottom of the screen, wherever she was placed
	bool bWalkOff = false;       // walk: the scene ends once she has left the screen on the left
	bool bTimerActive = false;
};
