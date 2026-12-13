#pragma once

#include "CoreMinimal.h"
#include "UI/SPTFavBar.h"
#include "PTPerf.h"

/**
 * Floating performance panel: frame time graph, thread times, cost of the toolkit, spikes, memory.
 * While it is on, everything is also written to Saved/Logs/PioneerToolkit_Perf.log (every spike with what
 * happened in that frame, and a summary every 10 s).
 */
class SPTPerfBar : public SPTFloatingBar
{
public:
	SLATE_BEGIN_ARGS(SPTPerfBar) {}
		SLATE_ARGUMENT(APTSubsystem*, Subsystem)
	SLATE_END_ARGS()

	virtual ~SPTPerfBar() override;
	void Construct(const FArguments& InArgs);
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

	/** samples, newest last */
	struct FData
	{
		TArray<float> FrameMs;
		TArray<float> ModMs;
		TArray<uint8> Spike; // 0 none, 1 spike, 2 regular spike (comes back in a fixed rhythm, e.g. from the game)
		TArray<TPair<double, float>> Spikes; // time, ms (last 60 s, without the regular ones)
		TArray<double> RegularSpikes; // times of regular spikes (last 60 s)
		float RegularPeriod = 0.f;
		FString Lines[5];
		FLinearColor LineColors[5];
		FString FpsText;
		float GraphMax = 33.3f;
	};

protected:
	virtual void BuildEntries(TFunctionRef<void(const TSharedRef<SWidget>&)> Add) override;
	virtual float GripLength() const override;

private:
	void Sample();
	void UpdateTexts();
	void ResetStats();

	// log
	void LogLine(const FString& Line);
	void FlushLog();
	void StartLog();
	FString FeatureList() const;
	FString TimeStamp(double Now) const;
	void WriteSummary(double Now);

	TSharedRef<FData> Data = MakeShared<FData>();
	// sums for the text (every 0.25 s)
	double SumFrame = 0.0, SumGame = 0.0, SumDraw = 0.0, SumGpu = 0.0, SumMod[PTPerf::CatCount] = { 0.0, 0.0, 0.0 };
	int32 SumCount = 0;
	double NextTextTime = 0.0;
	double LastSampleTime = 0.0;

	// log state
	bool bLogStarted = false;
	bool bWasOn = false;
	double LogStartTime = 0.0;
	FString LogBuffer;
	double NextFlushTime = 0.0;
	double NextSummaryTime = 0.0;
	double NextFeatureCheck = 0.0;
	FString LastFeatures;
	FString PendingSpike; // written after the next frame is known
	struct FFrameInfo { float Frame = 0.f, Game = 0.f, Draw = 0.f, Gpu = 0.f, Toolkit = 0.f; };
	TArray<FFrameInfo> RecentFrames;
	// summary sums (10 s)
	int32 SumFrames10 = 0;
	double SumFrame10 = 0.0, SumGame10 = 0.0, SumDraw10 = 0.0, SumGpu10 = 0.0, SumToolkit10 = 0.0, SumGc10 = 0.0;
	int32 Spikes10 = 0, Regular10 = 0, Gc10 = 0, LevelsIn10 = 0, LevelsOut10 = 0;
	/** every spike of the last 20 s (regular ones too), to find a fixed rhythm */
	TArray<TPair<double, float>> AllSpikeTimes; // time, ms
	/** rhythm (s) if this spike follows two earlier, similar ones at the same spacing, else 0 */
	float FindRhythm(double Now, float FrameMs) const;
	float Worst10 = 0.f;
	double SumId10[PTPerf::Count] = {};
	float MaxId10[PTPerf::Count] = {};
	uint64 Calls10[PTPerf::Count] = {};
};
