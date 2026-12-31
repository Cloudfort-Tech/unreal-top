// Copyright CloudFort Tech.
//
// Wire types for the Top plugin. Field names follow the service's JSON (snake_case on the wire,
// PascalCase here), so a value that looks wrong is a server value rather than a renamed one.
// Optional scalars use a documented sentinel instead of a null, because Blueprint has no null:
// an empty FString, -1 for an optional int, and 0 for an optional unix timestamp mean "not sent".

#pragma once

#include "CoreMinimal.h"
#include "TopClientTypes.generated.h"

/// One error slot shared by every callback: what was asked, and what the service or the network said.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopReply
{
	GENERATED_BODY()

	/// False when the call never produced a 2xx body worth mapping.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	bool bOk = true;

	/// HTTP status, or 0 when the request never reached Top.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 StatusCode = 0;

	/// The server's own `error` sentence, a transport explanation, or empty on success.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Error;

	/// Which client method was called, so one bound handler can serve several.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Action;

	/// Worth retrying: no answer at all, a timeout, or a 5xx.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	bool bTransient = false;

	/// The credential is the problem (401 or 403): mint or refresh, then call again. Retrying the
	/// same request changes nothing.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	bool bAuth = false;
};

/// `{"status": "ok"}`: the health probe and the bodies of the writes that answer nothing else.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopStatus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Status;
};

/// A leaderboard as stored (`internal/models/models.go`).
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopLeaderboard
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Name;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Description;

	/// `elo`, `high_score`, `sum`, `latest` or `time_best`.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Kind;

	/// `higher` or `lower`; derived from Kind when the board was created without one.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Direction;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Season;

	/// -1 when the board never expires.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 TtlSeconds = -1;

	/// RFC 3339 text, kept as the server wrote it.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString CreatedAt;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString UpdatedAt;
};

/// Body of `POST /v1/games/{game}/leaderboards`. Empty string / -1 fields are left unsent.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopLeaderboardInput
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Description;

	/// Empty defaults to `elo` on the server.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Kind;

	/// Empty lets the server derive the direction from Kind.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Direction;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Season;

	/// -1 = no expiry. At most one year; a periodic board is a distinct id with its own TTL.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 TtlSeconds = -1;
};

/// One row of a board.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopEntry
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString PlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Username;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	double Value = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Tier;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Wins = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Losses = 0;

	/// 0 when the service is too old to report it.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Draws = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Streak = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 BestStreak = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Games = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString UpdatedAt;
};

/// A page of a board, best first.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopRankings
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString LeaderboardId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Kind;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Direction;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Season;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	TArray<FTopEntry> Entries;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Total = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Page = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 PageSize = 0;
};

/// One player's standing, including the percentile that puts it in context.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopPlayerRank
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString LeaderboardId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Kind;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString PlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Username;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Rank = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	double Value = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 TotalPlayers = 0;

	/// `(1 - (rank - 1) / total) * 100`.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	double Percentile = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Tier;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Wins = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Losses = 0;

	/// 0 when the service is too old to report it.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Draws = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Streak = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 BestStreak = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Games = 0;
};

/// Body of `POST …/leaderboards/{id}/scores`, refused on an `elo` board.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopScoreSubmission
{
	GENERATED_BODY()

	/// Empty means the account the credential stands for.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString PlayerId;

	/// 0 … 1e12.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	double Value = 0.0;

	/// -1 = not reported.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 Streak = -1;

	/// -1 = not reported, 0 = lost, 1 = won.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 Won = -1;

	/// Empty leaves the stored name alone.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Username;

	/// Unix seconds; 0 lets the server stamp the current time.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int64 PlayedAt = 0;
};

/// Body of `POST …/leaderboards/{id}/matches`, which is how an `elo` rating moves.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopMatchSubmission
{
	GENERATED_BODY()

	/// 2 … 16 ids, in the order the new ratings come back.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	TArray<FString> Players;

	/// Empty for a draw.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Winner;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	bool bDraw = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	bool bHasDraw = false;

	/// Seconds, kept for the history query. -1 = not reported.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 Duration = -1;

	/// Unix seconds; 0 lets the server stamp the current time.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int64 PlayedAt = 0;
};

/// One player with the rating the server computed.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopPlayerValue
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString PlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	double Value = 0.0;
};

/// The ratings a reported match produced.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopMatchReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString LeaderboardId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	/// Same order as the reported players.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	TArray<FTopPlayerValue> Ratings;
};

/// A recorded outcome.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopMatchResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString LeaderboardId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	TArray<FString> Players;

	/// Empty for a draw.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Winner;

	/// -1 when the match carried no duration.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Duration = -1;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Timestamp;
};

/// Body of `GET …/leaderboards/{id}/matches`.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopMatchHistory
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString LeaderboardId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	TArray<FTopMatchResult> Matches;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Total = 0;
};

/// A queue's matchmaking rules, as stored.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopQueueConfig
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString QueueId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Name;

	/// Where ratings are read from; empty means the queue id is the board id.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString LeaderboardId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 MinPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 MaxPlayers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 DefaultWaitMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 DefaultRatingRange = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 MaxRatingRange = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString CreatedAt;
};

/// Body of `POST /v1/games/{game}/queues`; the ratings board must already exist.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopQueueInput
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString QueueId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString LeaderboardId;

	/// -1 on each of these leaves the server default in place.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 MinPlayers = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 MaxPlayers = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 DefaultWaitMs = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 DefaultRatingRange = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 MaxRatingRange = -1;
};

/// A queue and how deep it currently is.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopQueueDetail
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FTopQueueConfig Config;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 QueueDepth = 0;
};

/// Queue health over the last hour.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopQueueStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString QueueId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 CurrentDepth = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Window;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	double AvgWaitMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	double MaxWaitMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 MatchesLastHour = 0;
};

/// Body of `POST …/queues/{queue_id}/join`.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopJoinRequest
{
	GENERATED_BODY()

	/// Empty means the account the credential stands for.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString PlayerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString Username;

	/// The caller's own deadline: 1 s minimum, 30 min maximum. -1 = the queue's default.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 MaxWaitMs = -1;

	/// -1 = the queue's default range.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 RatingRange = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	FString PartyId;

	/// 0 and 1 both mean a solo search; -1 = not reported.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Top")
	int32 PartySize = -1;
};

/// The answer to a successful join.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopJoinResponse
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Status;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString QueueId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Position = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 QueueSize = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 EstimatedWaitMs = 0;
};

/// A pairing. `Code` is a room id for the realtime layer, not a credential.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopMatch
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Code;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString QueueId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	TArray<FString> Players;

	/// One entry per player, empty for a solo search: keep a party on one side. A player token may see
	/// other parties as stand-ins such as `other-party-1`, so compare these within one match only.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	TArray<FString> PartyIds;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	double AvgRating = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int64 WaitMs = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString CreatedAt;

	/// Sixty seconds after the match formed (`queue.MatchTTL`).
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString ExpiresAt;
};

/// What a search looks like right now: `waiting` with a position, `matched` with a whole match, or
/// `idle` when the service is not searching for this player (any more).
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopMatchStatus
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Status;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString QueueId;

	/// -1 when the answer carries no position.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 Position = -1;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int32 QueueSize = -1;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FTopMatch Match;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	bool bHasMatch = false;

	/// -1 when the answer carries no wait.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int64 WaitMs = -1;
};

/// Body of `POST /v1/games/{game}/tokens`, which only exists when the service runs with a secret.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopMintedToken
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Token;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Scope;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString PlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString ExpiresAt;
};

/// What the service thinks the presented credential is.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopWhoAmI
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	bool bBound = false;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	/// -1 when the account is not part of the answer.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int64 AccountId = -1;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Plan;

	/// `game key` or `player token`.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Credential;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString PlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Scope;
};

/// The identity a player token proves, read without asking the service.
USTRUCT(BlueprintType)
struct TOPCLIENT_API FTopDecodedToken
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Game;

	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString PlayerId;

	/// `read` or `write`.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	FString Scope;

	/// Unix seconds; the last usable second is the one before it.
	UPROPERTY(BlueprintReadOnly, Category = "Top")
	int64 Expires = 0;
};
