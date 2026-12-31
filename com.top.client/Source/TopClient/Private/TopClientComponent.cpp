// Copyright CloudFort Tech.

#include "TopClientComponent.h"

#include "TopClient.h"
#include "TopWire.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

#include <initializer_list>
#include <string>

namespace
{
	std::string ToStd(const FString& Value)
	{
		FTCHARToUTF8 Utf8(*Value);
		return std::string(Utf8.Get(), Utf8.Length());
	}

	FString ToFString(const std::string& Value)
	{
		return FString(UTF8_TO_TCHAR(Value.c_str()));
	}

	FString TrimBaseUrl(const FString& Url)
	{
		FString Out = Url;
		while (Out.EndsWith(TEXT("/")))
		{
			Out.LeftChopInline(1);
		}
		return Out;
	}

	/// Percent-encodes one path segment or query value.
	FString Encode(const FString& Value)
	{
		return FGenericPlatformHttp::UrlEncode(Value);
	}

	struct FQueryPart
	{
		const TCHAR* Key;
		FString Value;
	};

	/// A query made of only the parts that were asked for, so a default stays off the wire. Values
	/// reach this already percent-encoded: an id may carry characters that would otherwise end the
	/// parameter, and encoding twice would turn a `%` into `%25`.
	FString MakeQuery(std::initializer_list<FQueryPart> Parts)
	{
		FString Query;
		for (const FQueryPart& Part : Parts)
		{
			if (Part.Value.IsEmpty())
			{
				continue;
			}

			Query += Query.IsEmpty() ? TEXT("?") : TEXT("&");
			Query += Part.Key;
			Query += TEXT("=");
			Query += Part.Value;
		}
		return Query;
	}

	FString NumStr(int32 Value)
	{
		return FString::FromInt(Value);
	}

	FString Serialize(const TSharedRef<FJsonObject>& Object)
	{
		FString Out;
		TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Object, Writer);
		return Out;
	}

	TSharedPtr<FJsonObject> ParseJson(const FString& Text)
	{
		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		TSharedPtr<FJsonObject> Object;
		return FJsonSerializer::Deserialize(Reader, Object) ? Object : nullptr;
	}

	FString Str(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		FString Value;
		return Object.IsValid() && Object->TryGetStringField(Field, Value) ? Value : FString();
	}

	double Num(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double Fallback = 0.0)
	{
		double Value = 0.0;
		return Object.IsValid() && Object->TryGetNumberField(Field, Value) ? Value : Fallback;
	}

	int32 Integer(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, int32 Fallback = 0)
	{
		return Object.IsValid() && Object->HasField(Field) ? static_cast<int32>(Num(Object, Field, Fallback)) : Fallback;
	}

	/// -1 for an absent optional, which is what the Blueprint-facing structs use.
	int32 OptInteger(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		return Object.IsValid() && Object->HasField(Field) ? static_cast<int32>(Num(Object, Field)) : -1;
	}

	int64 OptInt64(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		return Object.IsValid() && Object->HasField(Field) ? static_cast<int64>(Num(Object, Field)) : -1;
	}

	bool Flag(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool Fallback = false)
	{
		bool Value = false;
		return Object.IsValid() && Object->TryGetBoolField(Field, Value) ? Value : Fallback;
	}

	TArray<TSharedPtr<FJsonValue>> Arr(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Object.IsValid() && Object->TryGetArrayField(Field, Values) && Values)
		{
			return *Values;
		}
		return {};
	}

	TSharedPtr<FJsonObject> Obj(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		const TSharedPtr<FJsonObject>* Nested = nullptr;
		if (Object.IsValid() && Object->TryGetObjectField(Field, Nested) && Nested)
		{
			return *Nested;
		}
		return nullptr;
	}

	void PutString(const TSharedRef<FJsonObject>& Object, const TCHAR* Field, const FString& Value)
	{
		if (!Value.IsEmpty())
		{
			Object->SetStringField(Field, Value);
		}
	}

	/// An optional integer travels only when the caller moved it off the -1 sentinel.
	void PutIfSet(const TSharedRef<FJsonObject>& Object, const TCHAR* Field, int64 Value)
	{
		if (Value >= 0)
		{
			Object->SetNumberField(Field, static_cast<double>(Value));
		}
	}

	/// For fields where zero means nothing to the service either: a timestamp, a wait, a lifetime.
	void PutIfPositive(const TSharedRef<FJsonObject>& Object, const TCHAR* Field, int64 Value)
	{
		if (Value > 0)
		{
			Object->SetNumberField(Field, static_cast<double>(Value));
		}
	}

	// ── wire → structs ───────────────────────────────────────────────────────────────────

	FTopLeaderboard ReadBoard(const TSharedPtr<FJsonObject>& Json)
	{
		FTopLeaderboard Board;
		Board.Id = Str(Json, TEXT("id"));
		Board.Game = Str(Json, TEXT("game"));
		Board.Name = Str(Json, TEXT("name"));
		Board.Description = Str(Json, TEXT("description"));
		Board.Kind = Str(Json, TEXT("kind"));
		Board.Direction = Str(Json, TEXT("direction"));
		Board.Season = Str(Json, TEXT("season"));
		Board.TtlSeconds = OptInteger(Json, TEXT("ttl_seconds"));
		Board.CreatedAt = Str(Json, TEXT("created_at"));
		Board.UpdatedAt = Str(Json, TEXT("updated_at"));
		return Board;
	}

	FTopEntry ReadEntry(const TSharedPtr<FJsonObject>& Json)
	{
		FTopEntry Entry;
		Entry.PlayerId = Str(Json, TEXT("player_id"));
		Entry.Username = Str(Json, TEXT("username"));
		Entry.Value = Num(Json, TEXT("value"));
		Entry.Rank = Integer(Json, TEXT("rank"));
		Entry.Tier = Str(Json, TEXT("tier"));
		Entry.Wins = Integer(Json, TEXT("wins"));
		Entry.Losses = Integer(Json, TEXT("losses"));
		Entry.Draws = Integer(Json, TEXT("draws"));
		Entry.Streak = Integer(Json, TEXT("streak"));
		Entry.BestStreak = Integer(Json, TEXT("best_streak"));
		Entry.Games = Integer(Json, TEXT("games"));
		Entry.UpdatedAt = Str(Json, TEXT("updated_at"));
		return Entry;
	}

	FTopPlayerRank ReadRank(const TSharedPtr<FJsonObject>& Json)
	{
		FTopPlayerRank Rank;
		Rank.LeaderboardId = Str(Json, TEXT("leaderboard_id"));
		Rank.Game = Str(Json, TEXT("game"));
		Rank.Kind = Str(Json, TEXT("kind"));
		Rank.PlayerId = Str(Json, TEXT("player_id"));
		Rank.Username = Str(Json, TEXT("username"));
		Rank.Rank = Integer(Json, TEXT("rank"));
		Rank.Value = Num(Json, TEXT("value"));
		Rank.TotalPlayers = Integer(Json, TEXT("total_players"));
		Rank.Percentile = Num(Json, TEXT("percentile"));
		Rank.Tier = Str(Json, TEXT("tier"));
		Rank.Wins = Integer(Json, TEXT("wins"));
		Rank.Losses = Integer(Json, TEXT("losses"));
		Rank.Draws = Integer(Json, TEXT("draws"));
		Rank.Streak = Integer(Json, TEXT("streak"));
		Rank.BestStreak = Integer(Json, TEXT("best_streak"));
		Rank.Games = Integer(Json, TEXT("games"));
		return Rank;
	}

	FTopMatch ReadMatch(const TSharedPtr<FJsonObject>& Json)
	{
		FTopMatch Match;
		Match.Code = Str(Json, TEXT("code"));
		Match.Game = Str(Json, TEXT("game"));
		Match.QueueId = Str(Json, TEXT("queue_id"));

		for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("players")))
		{
			Match.Players.Add(Value->AsString());
		}

		for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("party_ids")))
		{
			Match.PartyIds.Add(Value->AsString());
		}

		Match.AvgRating = Num(Json, TEXT("avg_rating"));
		Match.WaitMs = static_cast<int64>(Num(Json, TEXT("wait_ms")));
		Match.CreatedAt = Str(Json, TEXT("created_at"));
		Match.ExpiresAt = Str(Json, TEXT("expires_at"));
		return Match;
	}

	FTopMatchStatus ReadStatus(const TSharedPtr<FJsonObject>& Json)
	{
		FTopMatchStatus Status;
		Status.Status = Str(Json, TEXT("status"));
		Status.QueueId = Str(Json, TEXT("queue_id"));
		Status.Position = OptInteger(Json, TEXT("position"));
		Status.QueueSize = OptInteger(Json, TEXT("queue_size"));
		Status.WaitMs = OptInt64(Json, TEXT("wait_ms"));

		TSharedPtr<FJsonObject> MatchJson = Obj(Json, TEXT("match"));
		if (MatchJson.IsValid())
		{
			Status.Match = ReadMatch(MatchJson);
			Status.bHasMatch = true;
		}

		return Status;
	}

	FTopQueueConfig ReadQueueConfig(const TSharedPtr<FJsonObject>& Json)
	{
		FTopQueueConfig Config;
		Config.QueueId = Str(Json, TEXT("queue_id"));
		Config.Game = Str(Json, TEXT("game"));
		Config.Name = Str(Json, TEXT("name"));
		Config.LeaderboardId = Str(Json, TEXT("leaderboard_id"));
		Config.MinPlayers = Integer(Json, TEXT("min_players"), 2);
		Config.MaxPlayers = Integer(Json, TEXT("max_players"), 2);
		Config.DefaultWaitMs = Integer(Json, TEXT("default_wait_ms"), 30000);
		Config.DefaultRatingRange = Integer(Json, TEXT("default_rating_range"), 100);
		Config.MaxRatingRange = Integer(Json, TEXT("max_rating_range"), 500);
		Config.CreatedAt = Str(Json, TEXT("created_at"));
		return Config;
	}

	FTopMatchResult ReadMatchResult(const TSharedPtr<FJsonObject>& Json)
	{
		FTopMatchResult Result;
		Result.LeaderboardId = Str(Json, TEXT("leaderboard_id"));
		Result.Game = Str(Json, TEXT("game"));
		Result.Winner = Str(Json, TEXT("winner"));
		Result.Duration = OptInteger(Json, TEXT("duration"));
		Result.Timestamp = Str(Json, TEXT("timestamp"));

		for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("players")))
		{
			Result.Players.Add(Value->AsString());
		}

		return Result;
	}

	/// A body worth keeping even when it is not JSON: a CDN page explains an outage better than a status.
	FString Brief(const FString& Text)
	{
		return Text.Len() <= 300 ? Text : Text.Left(300) + TEXT("...");
	}
}

UTopClient::UTopClient()
{
	bAutoRegister = true;
	bAutoActivate = true;
}

void UTopClient::EndPlay(const EEndPlayReason::Type Reason)
{
	// Nobody is left to hear about a match, so the callback stays silent, but the account should not
	// keep waiting in a queue that no one polls.
	if (bSearching)
	{
		const FString Queue = SearchQueueId;
		const FString Account = SearchPlayerId;

		ResetSearch();
		LeaveQueue(Queue, Account, FTopOnStatus());
	}

	Super::EndPlay(Reason);
}

FString UTopClient::ResolvePlayer(const FString& Explicit) const
{
	if (!Explicit.IsEmpty())
	{
		return Explicit;
	}

	if (!ApiKey.IsEmpty() && ApiKey.StartsWith(TEXT("tp1.")))
	{
		top::FDecodedToken Decoded;
		if (top::ParseToken(ToStd(ApiKey), &Decoded, true))
		{
			return ToFString(Decoded.PlayerId);
		}
	}

	return PlayerId;
}

void UTopClient::Send(const FString& Method, const FString& Path, const FString& Query, const FString& Body,
	const FString& Action, TFunction<void(const FTopReply&, const TSharedPtr<FJsonObject>&)> OnJson, bool bSendCredential)
{
	FTopReply Reply;
	Reply.Action = Action;

	const FString Root = TrimBaseUrl(BaseUrl);
	if (Root.IsEmpty())
	{
		Reply.bOk = false;
		Reply.Error = TEXT("BaseUrl must be set before calling Top");
		OnJson(Reply, nullptr);
		return;
	}

	// `/health` and `/v1/whoami` name no game, and the second is how a caller learns which one its
	// credential belongs to, so only the namespaced routes need `Game`.
	if (Path.StartsWith(TEXT("/v1/games/")) && !IsValidGame(Game))
	{
		Reply.bOk = false;
		Reply.Error = TEXT("Game must be set to a namespace matching [a-z0-9][a-z0-9_-]{0,31}");
		OnJson(Reply, nullptr);
		return;
	}

	const TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(Method);
	Request->SetURL(Root + Path + Query);
	Request->SetHeader(TEXT("Accept"), TEXT("application/json"));
	Request->SetTimeout(FMath::Max(1.0f, RequestTimeoutSeconds));

	if (bSendCredential && !ApiKey.IsEmpty())
	{
		Request->SetHeader(TEXT("X-API-Key"), ApiKey);
	}

	for (const TPair<FString, FString>& Header : ExtraHeaders)
	{
		Request->SetHeader(Header.Key, Header.Value);
	}

	if (!Body.IsEmpty())
	{
		Request->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Request->SetContentFromString(Body);
	}

	// A request that fails to start may or may not also run its completion delegate, so both paths
	// share one flag and the caller hears exactly once.
	const TSharedRef<bool> Delivered = MakeShared<bool>(false);

	const TWeakObjectPtr<UTopClient> Weak(this);
	Request->OnProcessRequestComplete().BindLambda(
		[Weak, Reply, OnJson, Delivered](FHttpRequestPtr /*Request*/, FHttpResponsePtr Response, bool bConnected)
		{
			if (*Delivered)
			{
				return;
			}
			*Delivered = true;

			if (!IsValid(Weak.Get()))
			{
				return; // the component went away mid-request; the answer has nowhere to land
			}

			FTopReply Local = Reply;

			if (!bConnected || !Response.IsValid())
			{
				Local.bOk = false;
				Local.bTransient = true;
				Local.Error = TEXT("Top never answered: the request failed before a response");
				OnJson(Local, nullptr);
				return;
			}

			const int32 Status = Response->GetResponseCode();
			const FString Text = Response->GetContentAsString(); // decoded as UTF-8, so a Persian name survives
			const TSharedPtr<FJsonObject> Json = ParseJson(Text);

			Local.StatusCode = Status;

			if (Status < 200 || Status >= 300)
			{
				Local.bOk = false;
				Local.bTransient = Status >= 500;
				Local.bAuth = Status == 401 || Status == 403;
				Local.Error = Json.IsValid() ? Str(Json, TEXT("error")) : Brief(Text);
				if (Local.Error.IsEmpty())
				{
					Local.Error = FString::Printf(TEXT("request failed with status %d"), Status);
				}
			}
			else if (!Json.IsValid())
			{
				// A proxy or a captive portal can answer 200 with a page of its own.
				Local.bOk = false;
				Local.Error = FString::Printf(TEXT("status %d carried no JSON object: %s"), Status, *Brief(Text));
			}

			OnJson(Local, Json);
		});

	if (!Request->ProcessRequest() && !*Delivered)
	{
		*Delivered = true;
		Reply.bOk = false;
		Reply.bTransient = true;
		Reply.Error = TEXT("the HTTP manager refused the request");
		OnJson(Reply, nullptr);
	}
}

// ── open calls ───────────────────────────────────────────────────────────────────────────────

void UTopClient::Health(const FTopOnStatus& OnDone)
{
	Send(TEXT("GET"), TEXT("/health"), FString(), FString(), TEXT("Health"),
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopStatus Status;
			Status.Status = Str(Json, TEXT("status"));
			OnDone.ExecuteIfBound(Reply, Status);
		},
		/*bSendCredential=*/false);
}

void UTopClient::WhoAmI(const FTopOnWhoAmI& OnDone)
{
	// Not under /v1/games/{game}: the answer reports which namespace the credential belongs to.
	Send(TEXT("GET"), TEXT("/v1/whoami"), FString(), FString(), TEXT("WhoAmI"),
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopWhoAmI Who;
			Who.bBound = Flag(Json, TEXT("bound"));
			Who.Game = Str(Json, TEXT("game"));
			Who.AccountId = OptInt64(Json, TEXT("account_id"));
			Who.Plan = Str(Json, TEXT("plan"));
			Who.Credential = Str(Json, TEXT("credential"));
			Who.PlayerId = Str(Json, TEXT("player_id"));
			Who.Scope = Str(Json, TEXT("scope"));
			OnDone.ExecuteIfBound(Reply, Who);
		});
}

// ── leaderboards ─────────────────────────────────────────────────────────────────────────────

void UTopClient::ListLeaderboards(const FTopOnBoards& OnDone)
{
	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/leaderboards"), *Game), FString(), FString(), TEXT("ListLeaderboards"),
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			TArray<FTopLeaderboard> Boards;
			for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("leaderboards")))
			{
				Boards.Add(ReadBoard(Value->AsObject()));
			}
			OnDone.ExecuteIfBound(Reply, Boards);
		});
}

void UTopClient::SaveLeaderboard(const FTopLeaderboardInput& Input, const FTopOnBoard& OnDone)
{
	const FString Action = TEXT("SaveLeaderboard");

	if (!IsValidId(Input.Id))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("leaderboard id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopLeaderboard());
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("id"), Input.Id);
	PutString(Body, TEXT("name"), Input.Name);
	PutString(Body, TEXT("description"), Input.Description);
	PutString(Body, TEXT("kind"), Input.Kind);
	PutString(Body, TEXT("direction"), Input.Direction);
	PutString(Body, TEXT("season"), Input.Season);
	PutIfSet(Body, TEXT("ttl_seconds"), Input.TtlSeconds);

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/leaderboards"), *Game), FString(), Serialize(Body), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			OnDone.ExecuteIfBound(Reply, ReadBoard(Json));
		});
}

void UTopClient::GetLeaderboard(const FString& LeaderboardId, const FTopOnBoard& OnDone)
{
	const FString Action = TEXT("GetLeaderboard");

	if (!IsValidId(LeaderboardId))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("leaderboard id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopLeaderboard());
		return;
	}

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/leaderboards/%s"), *Game, *LeaderboardId), FString(), FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			OnDone.ExecuteIfBound(Reply, ReadBoard(Json));
		});
}

void UTopClient::ResetLeaderboard(const FString& LeaderboardId, const FTopOnStatus& OnDone)
{
	const FString Action = TEXT("ResetLeaderboard");

	if (!IsValidId(LeaderboardId))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("leaderboard id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopStatus());
		return;
	}

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/leaderboards/%s/reset"), *Game, *LeaderboardId), FString(), FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopStatus Status;
			Status.Status = Str(Json, TEXT("status"));
			OnDone.ExecuteIfBound(Reply, Status);
		});
}

void UTopClient::GetRankings(const FString& LeaderboardId, int32 Offset, int32 Limit, const FTopOnRankings& OnDone)
{
	const FString Action = TEXT("GetRankings");

	if (!IsValidId(LeaderboardId))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("leaderboard id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopRankings());
		return;
	}

	const FString Query = MakeQuery({
		{ TEXT("offset"), Offset > 0 ? NumStr(Offset) : FString() },
		{ TEXT("limit"), Limit > 0 ? NumStr(Limit) : FString() },
	});

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/leaderboards/%s/rankings"), *Game, *LeaderboardId), Query, FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopRankings Page;
			Page.LeaderboardId = Str(Json, TEXT("leaderboard_id"));
			Page.Game = Str(Json, TEXT("game"));
			Page.Kind = Str(Json, TEXT("kind"));
			Page.Direction = Str(Json, TEXT("direction"));
			Page.Season = Str(Json, TEXT("season"));
			Page.Total = Integer(Json, TEXT("total"));
			Page.Page = Integer(Json, TEXT("page"));
			Page.PageSize = Integer(Json, TEXT("page_size"));

			for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("entries")))
			{
				Page.Entries.Add(ReadEntry(Value->AsObject()));
			}

			OnDone.ExecuteIfBound(Reply, Page);
		});
}

void UTopClient::GetPlayerRank(const FString& LeaderboardId, const FString& ForPlayerId, const FTopOnRank& OnDone)
{
	const FString Action = TEXT("GetPlayerRank");
	FString Account = ResolvePlayer(ForPlayerId);

	if (!IsValidId(LeaderboardId) || Account.IsEmpty() || !IsValidId(Account))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = Account.IsEmpty()
			? TEXT("player_id is required: set the component's PlayerId, use a player token, or pass one")
			: TEXT("leaderboard id and player_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopPlayerRank());
		return;
	}

	Send(TEXT("GET"),
		FString::Printf(TEXT("/v1/games/%s/leaderboards/%s/players/%s"), *Game, *LeaderboardId, *Encode(Account)),
		FString(), FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			OnDone.ExecuteIfBound(Reply, ReadRank(Json));
		});
}

void UTopClient::SubmitScore(const FString& LeaderboardId, const FTopScoreSubmission& Score, const FTopOnRank& OnDone)
{
	const FString Action = TEXT("SubmitScore");
	FString Account = ResolvePlayer(Score.PlayerId);

	if (!IsValidId(LeaderboardId) || (!Account.IsEmpty() && !IsValidId(Account)))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("leaderboard id and player_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopPlayerRank());
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	PutString(Body, TEXT("player_id"), Account);
	Body->SetNumberField(TEXT("value"), Score.Value);
	PutIfSet(Body, TEXT("streak"), Score.Streak);
	PutIfPositive(Body, TEXT("played_at"), Score.PlayedAt);
	PutString(Body, TEXT("username"), Score.Username);

	if (Score.Won >= 0)
	{
		Body->SetBoolField(TEXT("won"), Score.Won == 1);
	}

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/leaderboards/%s/scores"), *Game, *LeaderboardId), FString(), Serialize(Body), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			OnDone.ExecuteIfBound(Reply, ReadRank(Json));
		});
}

void UTopClient::ReportMatch(const FString& LeaderboardId, const FTopMatchSubmission& Match, const FTopOnMatchReport& OnDone)
{
	const FString Action = TEXT("ReportMatch");
	const int32 PlayerCount = Match.Players.Num();

	// handler.go:342 refuses the same range, so the refusal here saves a round trip and says why.
	if (!IsValidId(LeaderboardId) || PlayerCount < 2 || PlayerCount > 16)
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = PlayerCount < 2 || PlayerCount > 16
			? TEXT("a reported match needs 2 to 16 players")
			: TEXT("leaderboard id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopMatchReport());
		return;
	}

	for (const FString& Player : Match.Players)
	{
		if (!IsValidId(Player))
		{
			FTopReply Reply;
			Reply.Action = Action;
			Reply.bOk = false;
			Reply.Error = FString::Printf(TEXT("player_id \"%s\" must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}"), *Player);
			OnDone.ExecuteIfBound(Reply, FTopMatchReport());
			return;
		}
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();

	TArray<TSharedPtr<FJsonValue>> Players;
	for (const FString& Player : Match.Players)
	{
		Players.Add(MakeShared<FJsonValueString>(Player));
	}
	Body->SetArrayField(TEXT("players"), Players);

	PutString(Body, TEXT("winner"), Match.Winner);
	PutIfSet(Body, TEXT("duration"), Match.Duration);
	PutIfPositive(Body, TEXT("played_at"), Match.PlayedAt);

	if (Match.bHasDraw)
	{
		Body->SetBoolField(TEXT("draw"), Match.bDraw);
	}

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/leaderboards/%s/matches"), *Game, *LeaderboardId), FString(), Serialize(Body), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopMatchReport Report;
			Report.LeaderboardId = Str(Json, TEXT("leaderboard_id"));
			Report.Game = Str(Json, TEXT("game"));

			for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("ratings")))
			{
				const TSharedPtr<FJsonObject> Rating = Value->AsObject();
				FTopPlayerValue Player;
				Player.PlayerId = Str(Rating, TEXT("player_id"));
				Player.Value = Num(Rating, TEXT("value"));
				Report.Ratings.Add(Player);
			}

			OnDone.ExecuteIfBound(Reply, Report);
		});
}

void UTopClient::GetMatchHistory(const FString& LeaderboardId, const FString& ForPlayerId, int32 Limit, const FTopOnHistory& OnDone)
{
	const FString Action = TEXT("GetMatchHistory");

	if (!IsValidId(LeaderboardId))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("leaderboard id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopMatchHistory());
		return;
	}

	const FString Query = MakeQuery({
		{ TEXT("player_id"), ForPlayerId.IsEmpty() ? FString() : Encode(ForPlayerId) },
		{ TEXT("limit"), Limit > 0 ? NumStr(Limit) : FString() },
	});

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/leaderboards/%s/matches"), *Game, *LeaderboardId), Query, FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopMatchHistory History;
			History.LeaderboardId = Str(Json, TEXT("leaderboard_id"));
			History.Game = Str(Json, TEXT("game"));
			History.Total = Integer(Json, TEXT("total"));

			for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("matches")))
			{
				History.Matches.Add(ReadMatchResult(Value->AsObject()));
			}

			OnDone.ExecuteIfBound(Reply, History);
		});
}

void UTopClient::SetUsername(const FString& LeaderboardId, const FString& Username, const FString& ForPlayerId, const FTopOnStatus& OnDone)
{
	const FString Action = TEXT("SetUsername");
	FString Account = ResolvePlayer(ForPlayerId);

	if (!IsValidId(LeaderboardId) || !IsValidId(Account))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = IsValidId(LeaderboardId)
			? TEXT("player_id is required: set the component's PlayerId, use a player token, or pass one")
			: TEXT("leaderboard id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopStatus());
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("username"), Username);

	Send(TEXT("PUT"),
		FString::Printf(TEXT("/v1/games/%s/leaderboards/%s/players/%s/username"), *Game, *LeaderboardId, *Encode(Account)),
		FString(), Serialize(Body), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopStatus Status;
			Status.Status = Str(Json, TEXT("status"));
			OnDone.ExecuteIfBound(Reply, Status);
		});
}

// ── queues ───────────────────────────────────────────────────────────────────────────────────

void UTopClient::RegisterQueue(const FTopQueueInput& Input, const FTopOnQueue& OnDone)
{
	const FString Action = TEXT("RegisterQueue");

	if (!IsValidId(Input.QueueId))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("queue_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopQueueConfig());
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("queue_id"), Input.QueueId);
	PutString(Body, TEXT("name"), Input.Name);
	PutString(Body, TEXT("leaderboard_id"), Input.LeaderboardId);
	PutIfSet(Body, TEXT("min_players"), Input.MinPlayers);
	PutIfSet(Body, TEXT("max_players"), Input.MaxPlayers);
	PutIfSet(Body, TEXT("default_wait_ms"), Input.DefaultWaitMs);
	PutIfSet(Body, TEXT("default_rating_range"), Input.DefaultRatingRange);
	PutIfSet(Body, TEXT("max_rating_range"), Input.MaxRatingRange);

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/queues"), *Game), FString(), Serialize(Body), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			OnDone.ExecuteIfBound(Reply, ReadQueueConfig(Json));
		});
}

void UTopClient::ListQueues(const FTopOnQueues& OnDone)
{
	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/queues"), *Game), FString(), FString(), TEXT("ListQueues"),
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			TArray<FTopQueueConfig> Queues;
			for (const TSharedPtr<FJsonValue>& Value : Arr(Json, TEXT("queues")))
			{
				Queues.Add(ReadQueueConfig(Value->AsObject()));
			}
			OnDone.ExecuteIfBound(Reply, Queues);
		});
}

void UTopClient::GetQueue(const FString& QueueId, const FTopOnQueueDetail& OnDone)
{
	const FString Action = TEXT("GetQueue");

	if (!IsValidId(QueueId))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("queue_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopQueueDetail());
		return;
	}

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/queues/%s"), *Game, *QueueId), FString(), FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopQueueDetail Detail;
			Detail.Config = ReadQueueConfig(Obj(Json, TEXT("config")));
			Detail.QueueDepth = Integer(Json, TEXT("queue_depth"));
			OnDone.ExecuteIfBound(Reply, Detail);
		});
}

void UTopClient::GetQueueStats(const FString& QueueId, const FTopOnQueueStats& OnDone)
{
	const FString Action = TEXT("GetQueueStats");

	if (!IsValidId(QueueId))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("queue_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopQueueStats());
		return;
	}

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/queues/%s/stats"), *Game, *QueueId), FString(), FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopQueueStats Stats;
			Stats.Game = Str(Json, TEXT("game"));
			Stats.QueueId = Str(Json, TEXT("queue_id"));
			Stats.CurrentDepth = Integer(Json, TEXT("current_depth"));
			Stats.Window = Str(Json, TEXT("window"));
			Stats.AvgWaitMs = Num(Json, TEXT("avg_wait_ms"));
			Stats.MaxWaitMs = Num(Json, TEXT("max_wait_ms"));
			Stats.MatchesLastHour = Integer(Json, TEXT("matches_last_hour"));
			OnDone.ExecuteIfBound(Reply, Stats);
		});
}

void UTopClient::JoinQueue(const FString& QueueId, const FTopJoinRequest& Join, const FTopOnJoin& OnDone)
{
	const FString Action = TEXT("JoinQueue");
	FString Account = ResolvePlayer(Join.PlayerId);

	if (!IsValidId(QueueId) || (!Account.IsEmpty() && !IsValidId(Account)))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("queue_id and player_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopJoinResponse());
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	PutString(Body, TEXT("player_id"), Account);
	PutString(Body, TEXT("username"), Join.Username);
	PutString(Body, TEXT("party_id"), Join.PartyId);
	PutIfPositive(Body, TEXT("max_wait_ms"), Join.MaxWaitMs);
	PutIfSet(Body, TEXT("rating_range"), Join.RatingRange);
	PutIfSet(Body, TEXT("party_size"), Join.PartySize);

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/queues/%s/join"), *Game, *QueueId), FString(), Serialize(Body), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopJoinResponse Joined;
			Joined.Status = Str(Json, TEXT("status"));
			Joined.QueueId = Str(Json, TEXT("queue_id"));
			Joined.Position = Integer(Json, TEXT("position"));
			Joined.QueueSize = Integer(Json, TEXT("queue_size"));
			Joined.EstimatedWaitMs = Integer(Json, TEXT("estimated_wait_ms"));
			OnDone.ExecuteIfBound(Reply, Joined);
		});
}

void UTopClient::LeaveQueue(const FString& QueueId, const FString& ForPlayerId, const FTopOnStatus& OnDone)
{
	const FString Action = TEXT("LeaveQueue");
	FString Account = ResolvePlayer(ForPlayerId);

	if (!IsValidId(QueueId) || !IsValidId(Account))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = IsValidId(QueueId)
			? TEXT("player_id is required: set the component's PlayerId, use a player token, or pass one")
			: TEXT("queue_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopStatus());
		return;
	}

	const FString Query = MakeQuery({{ TEXT("player_id"), Encode(Account) }});

	Send(TEXT("DELETE"), FString::Printf(TEXT("/v1/games/%s/queues/%s/leave"), *Game, *QueueId), Query, FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopStatus Status;
			Status.Status = Str(Json, TEXT("status"));
			OnDone.ExecuteIfBound(Reply, Status);
		});
}

void UTopClient::GetMatchStatus(const FString& ForPlayerId, const FTopOnMatchStatus& OnDone)
{
	const FString Action = TEXT("GetMatchStatus");
	FString Account = ResolvePlayer(ForPlayerId);

	if (!IsValidId(Account))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("player_id is required: set the component's PlayerId, use a player token, or pass one");
		OnDone.ExecuteIfBound(Reply, FTopMatchStatus());
		return;
	}

	const FString Query = MakeQuery({{ TEXT("player_id"), Encode(Account) }});

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/match-status"), *Game), Query, FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			OnDone.ExecuteIfBound(Reply, ReadStatus(Json));
		});
}

void UTopClient::GetMatch(const FString& Code, const FTopOnMatch& OnDone)
{
	const FString Action = TEXT("GetMatch");

	if (!IsValidId(Code))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("match code must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Reply, FTopMatch());
		return;
	}

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/matches/%s"), *Game, *Encode(Code)), FString(), FString(), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			OnDone.ExecuteIfBound(Reply, ReadMatch(Json));
		});
}

// ── the search loop ──────────────────────────────────────────────────────────────────────────

void UTopClient::WaitForMatch(const FString& QueueId, const FTopJoinRequest& Join, float TimeoutSeconds,
	const FTopOnMatch& OnDone, const FTopOnMatchStatus& OnStatus)
{
	const FString Action = TEXT("WaitForMatch");
	const FString Account = ResolvePlayer(Join.PlayerId);

	FTopReply Failed;
	Failed.Action = Action;

	// The account is settled before anything is sent: a search cannot be aimed at nobody, and
	// learning that after the join would leave the account sitting in a queue no one polls.
	if (bSearching)
	{
		Failed.bOk = false;
		Failed.Error = TEXT("this component is already searching; call CancelMatchSearch first");
		OnDone.ExecuteIfBound(Failed, FTopMatch());
		return;
	}

	if (!IsValidId(QueueId) || !IsValidId(Account))
	{
		Failed.bOk = false;
		Failed.Error = IsValidId(QueueId)
			? TEXT("player_id is required: set the component's PlayerId, use a player token, or pass one")
			: TEXT("queue_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
		OnDone.ExecuteIfBound(Failed, FTopMatch());
		return;
	}

	double Budget = MatchWaitSeconds;
	if (TimeoutSeconds > 0.0f)
	{
		Budget = TimeoutSeconds;
	}
	else if (Join.MaxWaitMs > 0)
	{
		Budget = Join.MaxWaitMs / 1000.0;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("player_id"), Account);
	PutString(Body, TEXT("username"), Join.Username);
	PutString(Body, TEXT("party_id"), Join.PartyId);
	PutIfPositive(Body, TEXT("max_wait_ms"), Join.MaxWaitMs);
	PutIfSet(Body, TEXT("rating_range"), Join.RatingRange);
	PutIfSet(Body, TEXT("party_size"), Join.PartySize);

	// The search exists from here, before the join is answered, so it can be cancelled and cannot be
	// started twice while that answer is on its way.
	SearchCallback = OnDone;
	SearchStatusCallback = OnStatus;
	SearchQueueId = QueueId;
	SearchPlayerId = Account;
	SearchBudget = Budget;
	bSearching = true;
	const uint32 Generation = ++SearchGeneration;

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/queues/%s/join"), *Game, *QueueId), FString(), Serialize(Body), Action,
		[this, Generation, QueueId, Account](const FTopReply& Reply, const TSharedPtr<FJsonObject>& /*Json*/)
		{
			// The service may have queued the account even when its answer was lost.
			const bool bMayBeQueued = Reply.bOk || Reply.bTransient;

			if (Generation != SearchGeneration)
			{
				// Cancelled while the join was in flight. Leave the queue it just entered, unless a
				// newer search has since asked for the same place.
				const bool bWantedAgain = bSearching && SearchQueueId == QueueId && SearchPlayerId == Account;
				if (bMayBeQueued && !bWantedAgain)
				{
					LeaveQueue(QueueId, Account, FTopOnStatus());
				}
				return;
			}

			if (!Reply.bOk)
			{
				// A refused join is a refused join: the queue is missing, the party is too large, the
				// credential is wrong. Nothing about the next poll changes that. A lost answer or a
				// server error is less certain, so the queue is left in case the join went through.
				if (bMayBeQueued)
				{
					LeaveQueue(QueueId, Account, FTopOnStatus());
				}
				if (Generation == SearchGeneration)
				{
					EndSearch(Reply, FTopMatch());
				}
				return;
			}

			BeginSearch();
		});
}

void UTopClient::BeginSearch()
{
	SearchDeadline = FPlatformTime::Seconds() + SearchBudget;

	const TWeakObjectPtr<UTopClient> Weak(this);
	const uint32 Generation = SearchGeneration;
	const double Interval = FMath::Max(0.1, static_cast<double>(PollIntervalSeconds));

	// Seeded to the interval so the first tick polls at once: the join was just accepted and a
	// caller watching the search wants a position within a frame, not after a full wait.
	const TSharedRef<double> Elapsed = MakeShared<double>(Interval);

	SearchTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
		[Weak, Generation, Elapsed, Interval](float Delta) -> bool
		{
			UTopClient* Self = Weak.Get();
			if (!IsValid(Self) || Self->SearchGeneration != Generation)
			{
				return false;
			}

			*Elapsed += Delta;

			// A poll slower than the interval is waited for, not joined by a second one.
			if (*Elapsed < Interval || Self->bPollInFlight)
			{
				return true;
			}

			*Elapsed = 0.0;
			Self->PollSearch();

			return Self->SearchGeneration == Generation;
		}),
		0.0f);
}

void UTopClient::PollSearch()
{
	const FString Action = TEXT("WaitForMatch");
	const FString Query = MakeQuery({{ TEXT("player_id"), Encode(SearchPlayerId) }});

	const uint32 Generation = SearchGeneration;
	bPollInFlight = true;

	Send(TEXT("GET"), FString::Printf(TEXT("/v1/games/%s/match-status"), *Game), Query, FString(), Action,
		[this, Action, Generation](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			if (Generation != SearchGeneration)
			{
				return; // this answer belongs to a search that is already over
			}
			bPollInFlight = false;

			if (!Reply.bOk)
			{
				// Only an outage is waited out: a refused call will not succeed on the next tick.
				const bool bOutOfTime = FPlatformTime::Seconds() + PollIntervalSeconds >= SearchDeadline;
				if (!Reply.bTransient || bOutOfTime)
				{
					LeaveQueue(SearchQueueId, SearchPlayerId, FTopOnStatus());
					EndSearch(Reply, FTopMatch());
				}
				return;
			}

			const FTopMatchStatus Status = ReadStatus(Json);

			// Run from a copy: the handler may cancel this search, or start another in its place.
			const FTopOnMatchStatus OnStatus = SearchStatusCallback;
			OnStatus.ExecuteIfBound(Reply, Status);
			if (Generation != SearchGeneration)
			{
				return;
			}

			if (Status.Status == TEXT("matched") && Status.bHasMatch)
			{
				EndSearch(Reply, Status.Match);
				return;
			}

			// The service no longer has this search: its own deadline passed, or the account left the
			// queue. One idle answer is not proof, since it can fall between a pairing leaving the queue
			// and its match being readable, so a second one in a row has to agree.
			IdlePolls = Status.Status == TEXT("idle") ? IdlePolls + 1 : 0;
			const bool bSearchGone = IdlePolls >= 2;

			if (bSearchGone || FPlatformTime::Seconds() >= SearchDeadline)
			{
				FTopReply Timeout;
				Timeout.Action = Action;
				Timeout.bOk = false;
				Timeout.StatusCode = 408;
				Timeout.Error = bSearchGone
					? FString::Printf(TEXT("no match in %s: the service is no longer searching for this player"), *SearchQueueId)
					: FString::Printf(TEXT("no match in %s within %dms"), *SearchQueueId,
						FMath::CeilToInt32(SearchBudget * 1000.0));

				// A queue that will not take the leave is not worth a second error, but a player who
				// stopped looking should not stay in the pool.
				LeaveQueue(SearchQueueId, SearchPlayerId, FTopOnStatus());
				EndSearch(Timeout, FTopMatch());
			}
		});
}

void UTopClient::ResetSearch()
{
	if (SearchTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(SearchTicker);
	}
	SearchTicker.Reset();

	// Every answer still in flight carries the old number and is ignored when it lands.
	++SearchGeneration;
	bSearching = false;
	bPollInFlight = false;
	IdlePolls = 0;

	SearchCallback = FTopOnMatch();
	SearchStatusCallback = FTopOnMatchStatus();
	SearchQueueId.Empty();
	SearchPlayerId.Empty();
}

void UTopClient::EndSearch(const FTopReply& Reply, const FTopMatch& Match)
{
	// Cleared first, so the handler is free to start the next search.
	const FTopOnMatch Callback = SearchCallback;
	ResetSearch();
	Callback.ExecuteIfBound(Reply, Match);
}

void UTopClient::CancelMatchSearch()
{
	if (!bSearching)
	{
		return;
	}

	// Before the callback, so a handler that searches again is not undone by this leave. A join
	// that has not been answered yet is left when its answer arrives.
	if (SearchTicker.IsValid())
	{
		LeaveQueue(SearchQueueId, SearchPlayerId, FTopOnStatus());
	}

	FTopReply Cancelled;
	Cancelled.Action = TEXT("WaitForMatch");
	Cancelled.bOk = false;
	Cancelled.StatusCode = 499;
	Cancelled.Error = TEXT("the search was cancelled by the caller");

	EndSearch(Cancelled, FTopMatch());
}

// ── tokens ───────────────────────────────────────────────────────────────────────────────────

FString UTopClient::MintPlayerToken(const FString& Secret, const FString& InGame, const FString& InPlayerId,
	const FString& Scope, int32 TtlSeconds, FString& OutError)
{
	std::string Error;
	const std::string Token = top::MintToken(ToStd(Secret), ToStd(InGame), ToStd(InPlayerId),
		Scope.IsEmpty() ? std::string("write") : ToStd(Scope),
		TtlSeconds > 0 ? TtlSeconds : static_cast<int32>(top::DefaultTtlSeconds), 0, 0, &Error);

	OutError = Token.empty() ? ToFString(Error) : FString();
	return ToFString(Token);
}

void UTopClient::MintTokenAsync(const FString& ForPlayerId, const FString& Scope, int32 TtlSeconds, const FTopOnToken& OnDone)
{
	const FString Action = TEXT("MintTokenAsync");
	FString Account = ResolvePlayer(ForPlayerId);

	if (!IsValidId(Account))
	{
		FTopReply Reply;
		Reply.Action = Action;
		Reply.bOk = false;
		Reply.Error = TEXT("player_id is required: set the component's PlayerId or pass one");
		OnDone.ExecuteIfBound(Reply, FTopMintedToken());
		return;
	}

	const TSharedRef<FJsonObject> Body = MakeShared<FJsonObject>();
	Body->SetStringField(TEXT("player_id"), Account);
	PutString(Body, TEXT("scope"), Scope);
	PutIfPositive(Body, TEXT("ttl_seconds"), TtlSeconds);

	Send(TEXT("POST"), FString::Printf(TEXT("/v1/games/%s/tokens"), *Game), FString(), Serialize(Body), Action,
		[OnDone](const FTopReply& Reply, const TSharedPtr<FJsonObject>& Json)
		{
			FTopMintedToken Token;
			Token.Token = Str(Json, TEXT("token"));
			Token.Scope = Str(Json, TEXT("scope"));
			Token.PlayerId = Str(Json, TEXT("player_id"));
			Token.ExpiresAt = Str(Json, TEXT("expires_at"));
			OnDone.ExecuteIfBound(Reply, Token);
		});
}

FTopDecodedToken UTopClient::ParsePlayerToken(const FString& Token, bool& bValid)
{
	top::FDecodedToken Decoded;
	bValid = top::ParseToken(ToStd(Token), &Decoded, /*ignoreExpiry=*/true);

	FTopDecodedToken Out;
	if (bValid)
	{
		Out.Game = ToFString(Decoded.Game);
		Out.PlayerId = ToFString(Decoded.PlayerId);
		Out.Scope = ToFString(Decoded.Scope);
		Out.Expires = Decoded.Expires;
	}

	return Out;
}

// ── identifier rules ─────────────────────────────────────────────────────────────────────────

FString UTopClient::CleanUsername(const FString& Name)
{
	return ToFString(top::CleanUsername(ToStd(Name)));
}

bool UTopClient::IsValidId(const FString& Value)
{
	return top::IsValidId(ToStd(Value));
}

bool UTopClient::IsValidGame(const FString& Value)
{
	return top::IsValidGame(ToStd(Value));
}
