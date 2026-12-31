// Copyright CloudFort Tech.
//
// The Top plugin's Blueprint surface: one component, one call per service endpoint, every answer
// delivered as (Reply, payload) so a bound event can log a failure and read a result with the same
// handler shape. Requests are asynchronous; responses arrive on the game thread.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Containers/Ticker.h"
#include "TopClientTypes.h"
#include "TopClientComponent.generated.h"

class FJsonObject;

// ── callbacks ──────────────────────────────────────────────────────────────────────────────

DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnStatus, const FTopReply&, Reply, const FTopStatus&, Status);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnWhoAmI, const FTopReply&, Reply, const FTopWhoAmI&, Who);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnBoards, const FTopReply&, Reply, const TArray<FTopLeaderboard>&, Leaderboards);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnBoard, const FTopReply&, Reply, const FTopLeaderboard&, Board);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnRankings, const FTopReply&, Reply, const FTopRankings&, Rankings);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnRank, const FTopReply&, Reply, const FTopPlayerRank&, Rank);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnMatchReport, const FTopReply&, Reply, const FTopMatchReport&, Report);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnHistory, const FTopReply&, Reply, const FTopMatchHistory&, History);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnQueues, const FTopReply&, Reply, const TArray<FTopQueueConfig>&, Queues);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnQueue, const FTopReply&, Reply, const FTopQueueConfig&, Queue);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnQueueDetail, const FTopReply&, Reply, const FTopQueueDetail&, Detail);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnQueueStats, const FTopReply&, Reply, const FTopQueueStats&, Stats);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnJoin, const FTopReply&, Reply, const FTopJoinResponse&, Joined);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnMatchStatus, const FTopReply&, Reply, const FTopMatchStatus&, Status);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnMatch, const FTopReply&, Reply, const FTopMatch&, Match);
DECLARE_DYNAMIC_DELEGATE_TwoParams(FTopOnToken, const FTopReply&, Reply, const FTopMintedToken&, Token);

/**
 * A Top client bound to one game namespace.
 *
 * `ApiKey` holds whichever credential this caller has: the game key (which may create boards,
 * report matches, register queues and mint tokens) or a player token (which may read, submit its
 * own score, and search). A component per credential is the cheapest separation, and
 * `WithGame`-style sibling clients are not needed here: set `Game` before registering the component.
 */
UCLASS(ClassGroup = (Top), meta = (BlueprintSpawnableComponent), Blueprintable)
class TOPCLIENT_API UTopClient : public UActorComponent
{
	GENERATED_BODY()

public:
	UTopClient();

	/** e.g. `https://top.cloudfort.ir`; no trailing path. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Config")
	FString BaseUrl = TEXT("https://top.cloudfort.ir");

	/** The namespace every call uses. Lower case, at most 32 characters. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Config")
	FString Game;

	/** Game key or player token, sent as `X-API-Key`. Empty sends an unauthenticated request. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Credential")
	FString ApiKey;

	/**
	 * The account the player-scoped calls default to. When `ApiKey` is a player token, its own
	 * account is used instead, and this only matters for a game key.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Credential")
	FString PlayerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Config", meta = (ClampMin = "1.0"))
	float RequestTimeoutSeconds = 10.0f;

	/** How often `WaitForMatch` asks for a status; the endpoint is built for one a second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Matchmaking", meta = (ClampMin = "0.1"))
	float PollIntervalSeconds = 1.0f;

	/** Default search budget for `WaitForMatch`, when the join names neither a budget nor a wait. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Matchmaking", meta = (ClampMin = "1.0"))
	float MatchWaitSeconds = 60.0f;

	/** Extra headers on every request, for a caller that fronts Top with its own auth. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top|Config")
	TMap<FString, FString> ExtraHeaders;

	// ── open calls ───────────────────────────────────────────────────────────────────────

	/** Load-balancer probe; needs no credential. */
	UFUNCTION(BlueprintCallable, Category = "Top")
	void Health(const FTopOnStatus& OnDone);

	/** What the presented credential resolves to. */
	UFUNCTION(BlueprintCallable, Category = "Top")
	void WhoAmI(const FTopOnWhoAmI& OnDone);

	// ── leaderboards ─────────────────────────────────────────────────────────────────────

	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void ListLeaderboards(const FTopOnBoards& OnDone);

	/** Creates a board, or replaces the definition of one that exists. Game key only. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void SaveLeaderboard(const FTopLeaderboardInput& Input, const FTopOnBoard& OnDone);

	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void GetLeaderboard(const FString& LeaderboardId, const FTopOnBoard& OnDone);

	/** Clears values and counters, keeping the definition and match history. Game key only. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void ResetLeaderboard(const FString& LeaderboardId, const FTopOnStatus& OnDone);

	/** Best first. A limit outside 1…100 is answered as 50. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void GetRankings(const FString& LeaderboardId, int32 Offset, int32 Limit, const FTopOnRankings& OnDone);

	/** One player's standing and percentile. `ForPlayerId` empty uses the component's account. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void GetPlayerRank(const FString& LeaderboardId, const FString& ForPlayerId, const FTopOnRank& OnDone);

	/** Reports a measured value; refused on an `elo` board, where only match results move a rating. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void SubmitScore(const FString& LeaderboardId, const FTopScoreSubmission& Score, const FTopOnRank& OnDone);

	/** Applies a result to an `elo` board; ratings come back in the order reported. Game key only. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void ReportMatch(const FString& LeaderboardId, const FTopMatchSubmission& Match, const FTopOnMatchReport& OnDone);

	/** Recent outcomes. A limit outside 1…100 is answered as 20. `ForPlayerId` empty asks for all. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void GetMatchHistory(const FString& LeaderboardId, const FString& ForPlayerId, int32 Limit, const FTopOnHistory& OnDone);

	/** Renames a player's row. A player token may only rename itself. */
	UFUNCTION(BlueprintCallable, Category = "Top|Leaderboards")
	void SetUsername(const FString& LeaderboardId, const FString& Username, const FString& ForPlayerId, const FTopOnStatus& OnDone);

	// ── queues ───────────────────────────────────────────────────────────────────────────

	/** Declares or replaces a queue, whose ratings board must already exist. Game key only. */
	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void RegisterQueue(const FTopQueueInput& Input, const FTopOnQueue& OnDone);

	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void ListQueues(const FTopOnQueues& OnDone);

	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void GetQueue(const FString& QueueId, const FTopOnQueueDetail& OnDone);

	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void GetQueueStats(const FString& QueueId, const FTopOnQueueStats& OnDone);

	/** `Join.PlayerId` empty uses the component's account. */
	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void JoinQueue(const FString& QueueId, const FTopJoinRequest& Join, const FTopOnJoin& OnDone);

	/** Safe to call when the search already ended: leaving an empty queue answers the same way. */
	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void LeaveQueue(const FString& QueueId, const FString& ForPlayerId, const FTopOnStatus& OnDone);

	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void GetMatchStatus(const FString& ForPlayerId, const FTopOnMatchStatus& OnDone);

	/** Reads a code back after a `matched` status, for a client that reconnected. */
	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void GetMatch(const FString& Code, const FTopOnMatch& OnDone);

	/**
	 * Joins, then polls on a ticker until the queue answers `matched`, so Blueprint ends with a match
	 * or a failure rather than with a search loop of its own. A refusal stops at once; a dropped
	 * connection or a 5xx is waited out, because the player stays queued while Top is briefly
	 * unreachable. On the way out, the queue is left, so a timeout does not strand the account; that
	 * includes `EndPlay`, which ends the search without running the callback.
	 *
	 * @param TimeoutSeconds  Zero or less means the join's MaxWaitMs, else the component's default.
	 * @param OnStatus        Reported on every poll, for a search timer; may be left unconnected.
	 */
	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking", meta = (AutoCreateRefTerm = "OnStatus"))
	void WaitForMatch(const FString& QueueId, const FTopJoinRequest& Join, float TimeoutSeconds,
		const FTopOnMatch& OnDone, const FTopOnMatchStatus& OnStatus);

	/** Stops a running `WaitForMatch`: the callback fires as cancelled and the queue is left. */
	UFUNCTION(BlueprintCallable, Category = "Top|Matchmaking")
	void CancelMatchSearch();

	/** True from the call to `WaitForMatch`, its join included, until its callback fires. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Top|Matchmaking")
	bool IsSearching() const { return bSearching; }

	// ── tokens, computed here ────────────────────────────────────────────────────────────

	/**
	 * Signs a player token locally, for a backend-owned secret that a game would never ship. The
	 * secret must match the service's TOP_TOKEN_SECRET, or every request the token makes is refused.
	 * Prefer MintTokenAsync when the caller already holds the game key: it asks the service, and no
	 * secret crosses into the build.
	 *
	 * @param OutError  Why the format refused the input, when the result is empty.
	 */
	UFUNCTION(BlueprintCallable, Category = "Top|Tokens")
	static FString MintPlayerToken(const FString& Secret, const FString& InGame, const FString& InPlayerId,
		const FString& Scope, int32 TtlSeconds, FString& OutError);

	/** Mints through the service instead, so no signing secret ships. Needs the game key, and only exists when the service was started with TOP_TOKEN_SECRET; otherwise the answer is a 404. */
	UFUNCTION(BlueprintCallable, Category = "Top|Tokens")
	void MintTokenAsync(const FString& ForPlayerId, const FString& Scope, int32 TtlSeconds, const FTopOnToken& OnDone);

	/** Fields of a token, without checking the signature: enough to know who it names, proof of nothing. */
	UFUNCTION(BlueprintCallable, Category = "Top|Tokens")
	static FTopDecodedToken ParsePlayerToken(const FString& Token, bool& bValid);

	// ── identifier rules, repeated from the service ──────────────────────────────────────

	/** What the service stores for a name: control characters dropped, edges trimmed, 32 characters. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Top|Validate")
	static FString CleanUsername(const FString& Name);

	/** Player, leaderboard, queue and match-code ids: 1-128 characters of `[A-Za-z0-9][A-Za-z0-9_.-]*`. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Top|Validate")
	static bool IsValidId(const FString& Value);

	/** Game namespaces: 1-32 characters of `[a-z0-9][a-z0-9_-]*`. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Top|Validate")
	static bool IsValidGame(const FString& Value);

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	/// The account a call should name, or empty when neither the component nor a token can say.
	FString ResolvePlayer(const FString& Explicit) const;

	void Send(const FString& Method, const FString& Path, const FString& Query, const FString& Body,
		const FString& Action, TFunction<void(const FTopReply&, const TSharedPtr<FJsonObject>&)> OnJson,
		bool bSendCredential = true);

	void BeginSearch();
	void PollSearch();
	void ResetSearch();
	void EndSearch(const FTopReply& Reply, const FTopMatch& Match);

	UPROPERTY()
	FTopOnMatch SearchCallback;

	UPROPERTY()
	FTopOnMatchStatus SearchStatusCallback;

	FString SearchQueueId;
	FString SearchPlayerId;
	double SearchDeadline = 0.0;
	double SearchBudget = 0.0;
	int32 IdlePolls = 0;

	/// Changes whenever a search starts or ends, so a late answer can tell that it is stale.
	uint32 SearchGeneration = 0;
	bool bSearching = false;
	bool bPollInFlight = false;

	FTSTicker::FDelegateHandle SearchTicker;
};
