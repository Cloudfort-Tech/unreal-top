# Top Client — Unreal Engine plugin

`com.top.client` is the Blueprint and C++ client for the [Top](https://top.cloudfort.ir) service:
leaderboards, ELO ratings and matchmaking over plain HTTP/JSON. UE 5.3+.

```
com.top.client/
├── TopClient.uplugin
└── Source/TopClient/
    ├── Public/TopWire.h            engine-free core: hashes, base64url, the token format
    ├── Public/TopClientTypes.h     the USTRUCTs every callback carries
    ├── Public/TopClientComponent.h UTopClient: config, methods, delegate signatures
    └── Private/…                   implementations (HTTP via FHttpModule, JSON via FJsonSerializer)
```

The core has no engine includes at all, which is what lets it be compiled and tested outside the
engine (`../tests-standalone/build-and-test.bat`) while still being the code the component calls.

## Set up

Add the component to any actor and set these before it is used. `Game` is required by every call
except `Health` and `WhoAmI`; a missing `BaseUrl`, or a missing or malformed `Game`, fails the call
locally, without a request.

| Property | Default | Notes |
| --- | --- | --- |
| `BaseUrl` | `https://top.cloudfort.ir` | Trailing slashes are stripped |
| `Game` | — | `[a-z0-9][a-z0-9_-]{0,31}` |
| `ApiKey` | — | Game key **or** a `tp1.` player token, sent as `X-API-Key` |
| `PlayerId` | — | The account player-scoped calls default to |
| `RequestTimeoutSeconds` | `10` | Per request |
| `PollIntervalSeconds` | `1` | `WaitForMatch` only; the endpoint is built for one a second |
| `MatchWaitSeconds` | `60` | Search budget when neither the join nor the call names one |
| `ExtraHeaders` | empty | For a caller that fronts Top with its own auth |

`ApiKey` decides what the caller may do. A game key may create boards, report matches, register
queues and mint tokens. A player token may read, submit its own score, rename itself, and search —
and a token whose `scope` is `read` is refused even those writes. When `ApiKey` is a token, the
account for player-scoped calls is taken from the token itself, so `PlayerId` only matters for a
game key.

## The reply contract

Every callback is `(FTopReply Reply, <Payload> Payload)`.

| Field | Meaning |
| --- | --- |
| `bOk` | The call produced a 2xx body worth mapping |
| `StatusCode` | HTTP status, or `0` when the request never reached Top |
| `Error` | The service's own `error` sentence, a transport explanation, or empty |
| `Action` | Which method was called, so one handler can serve several |
| `bTransient` | Worth retrying: no answer, a timeout, or a 5xx |
| `bAuth` | 401 or 403: mint or refresh the credential, then call again |

Payloads are filled even when `bOk` is false — the fields that arrived are still there, and the
unset ones carry their sentinel. A non-JSON error body (a CDN page, an empty 502) is kept in
`Error`, truncated at 300 characters, rather than reported as a parse failure.

### Sentinels, because Blueprint has no null

Optional fields use a documented "not sent" value instead of a null, so an unset field never becomes
a `0` the server reads as a real value:

| Kind | Sentinel | Example |
| --- | --- | --- |
| `FString` | `""` | `FTopScoreSubmission::Username` |
| optional int | `-1` | `FTopJoinRequest::MaxWaitMs`, `FTopQueueInput::MinPlayers` |
| optional timestamp | `0` | `FTopScoreSubmission::PlayedAt` |
| optional bool | separate `bHas…` flag | `FTopMatchSubmission::bDraw` + `bHasDraw` |

## Methods

| Method | Route | Credential |
| --- | --- | --- |
| `Health` | `GET /health` | none |
| `WhoAmI` | `GET /v1/whoami` | any |
| `ListLeaderboards` | `GET /v1/games/{game}/leaderboards` | any |
| `SaveLeaderboard` | `POST /v1/games/{game}/leaderboards` | key |
| `GetLeaderboard` | `GET /v1/games/{game}/leaderboards/{id}` | any |
| `ResetLeaderboard` | `POST /v1/games/{game}/leaderboards/{id}/reset` | key |
| `GetRankings` | `GET /v1/games/{game}/leaderboards/{id}/rankings` | any |
| `GetPlayerRank` | `GET /v1/games/{game}/leaderboards/{id}/players/{player_id}` | any |
| `SubmitScore` | `POST /v1/games/{game}/leaderboards/{id}/scores` | any |
| `ReportMatch` | `POST /v1/games/{game}/leaderboards/{id}/matches` | key |
| `GetMatchHistory` | `GET /v1/games/{game}/leaderboards/{id}/matches` | any |
| `SetUsername` | `PUT /v1/games/{game}/leaderboards/{id}/players/{player_id}/username` | any¹ |
| `RegisterQueue` | `POST /v1/games/{game}/queues` | key |
| `ListQueues` | `GET /v1/games/{game}/queues` | any |
| `GetQueue` | `GET /v1/games/{game}/queues/{queue_id}` | any |
| `GetQueueStats` | `GET /v1/games/{game}/queues/{queue_id}/stats` | any |
| `JoinQueue` | `POST /v1/games/{game}/queues/{queue_id}/join` | any |
| `LeaveQueue` | `DELETE /v1/games/{game}/queues/{queue_id}/leave` | any¹ |
| `GetMatchStatus` | `GET /v1/games/{game}/match-status` | any¹ |
| `GetMatch` | `GET /v1/games/{game}/matches/{code}` | any¹ |
| `MintTokenAsync` | `POST /v1/games/{game}/tokens` | key |

¹ A player token may only name itself: `samePlayer` refuses another account, and `GetMatch` refuses
a caller who is not in the roster.

Limit semantics come from the service and are worth knowing: a rankings `Limit` outside 1…100 is
answered as **50**, a match-history `Limit` outside 1…100 as **20**. Both are `int32` fields where
`0` (the Blueprint default) means "omit the parameter entirely".

`WaitForMatch`, `CancelMatchSearch` and `IsSearching` are not routes: they are the join-then-poll
loop described below, built from `JoinQueue`, `GetMatchStatus` and `LeaveQueue`.

## Matchmaking

`WaitForMatch(QueueId, Join, TimeoutSeconds, OnDone, OnStatus)`:

1. Resolves the account **before** sending anything. A search cannot be aimed at nobody, and
   learning that after the join would leave the account in a queue nobody polls.
2. Joins. A refusal ends the search at once with that refusal — a missing queue, a party that is too
   large or a wrong credential does not change on the next poll.
3. Polls `GetMatchStatus` on the core ticker, every `PollIntervalSeconds`, starting on the next
   frame rather than after a full interval.
4. Reports every *successful* poll to `OnStatus`, so a search timer can show position and queue size.
5. Splits failures by kind: a 5xx or a dropped connection is waited out (the player stays queued
   while Top is briefly unreachable) until the deadline, any 4xx leaves the queue and ends the search
   as itself. A poll slower than the interval is waited for; two never overlap.
6. At the deadline: leaves the queue, then reports `StatusCode 408` with `no match in <queue> within
   <ms>`.
7. On two `idle` answers in a row: the service has stopped searching for this player, usually because
   the join's `MaxWaitMs` passed. Leaves the queue and reports `StatusCode 408` without waiting for
   the rest of the budget. A single `idle` is not enough, since a pairing can cause one.
8. On `matched` with a match: ends with that `FTopMatch`.

`CancelMatchSearch` ends the same way but with `499` and "the search was cancelled by the caller",
and also leaves the queue. It works while the join is still unanswered too: the queue is then left as
soon as the answer arrives. `IsSearching()` is true from the call to `WaitForMatch` until its callback.
Destroying the component leaves the queue without running the callback. One search at a time per
component — a second `WaitForMatch` while one runs is refused locally.

`TimeoutSeconds` of `-1` (or `0`) means: the join's `MaxWaitMs` if it is above zero, else `MatchWaitSeconds`.

A `PartyId` lets whoever knows it join that party, so generate a random one and share it with the
members only, and send the same `PartySize` from every member. Newer versions of the service answer
409 to a member who sends another size or finds the party full. With a player token they also show
other parties in `FTopMatch::PartyIds` as `other-party-1`, `other-party-2` and so on.

## Match results

Report a draw with an empty `Winner`, or with `bDraw` and `bHasDraw` set. Newer versions of the
service refuse with 400 a winner who is not in `Players`, a player listed twice, and a draw that
names a winner. They also count draws, in `Draws` on `FTopEntry` and `FTopPlayerRank`; it stays 0
when the service does not send it.

A leaderboard with a `TtlSeconds` expires that long after it was last announced with
`CreateLeaderboard`; scores do not extend it. On newer versions its values, counters and history
expire with it.

## Tokens and identifiers

| Call | What it is for |
| --- | --- |
| `MintPlayerToken(Secret, Game, PlayerId, Scope, TtlSeconds, Error)` | Signs `tp1.<game>.<player_id>.<scope>.<expires_unix>.<sig>` locally |
| `MintTokenAsync(PlayerId, Scope, TtlSeconds, OnDone)` | Asks the service instead, so no signing secret ships |
| `ParsePlayerToken(Token, bValid)` | The fields, signature unchecked: enough to know whose token it is, proof of nothing |
| `CleanUsername(Name)` | What the service will store: runes below `0x20` and `0x7f` dropped (C1 stays), edges trimmed on Go's space set, 32 characters counted as code points |
| `IsValidId(Value)` / `IsValidGame(Value)` | The identifier rules the service enforces |

`MintPlayerToken` refuses, in `Error`, anything the format cannot carry: an empty secret, a bad
namespace, a bad or dotted `player_id`, a scope other than `read`/`write`, a non-positive TTL.
Local minting is not capped; the service caps `ttl_seconds` at 30 days.

## Notes for C++ callers

- Requests are asynchronous and answers arrive on the game thread. A request already in flight when
  its component is destroyed simply drops: no callback runs against a dead object.
- The callbacks are dynamic delegates, so C++ declares an `FTopOnRank`, calls
  `BindDynamic(this, &AMyActor::Handle)` on it and passes it in. `Handle` must be a `UFUNCTION()`; a
  lambda cannot be bound. Blueprint binds a custom event to the node's pin.
- `TopWire.h` is usable on its own (`namespace top`) for a backend build or a tool that needs no
  engine. `../tools/top-token-tool.cpp` is an example.

## Validation status

The core is compiled, run and proven against the service (`../README.md` states how, and the tests
and parity scripts are one directory up). The component layer follows standard UE 5.3 plugin
patterns but has not been compiled here: the machine that built the core has no engine installed.
Building the plugin inside a real project is the remaining gate.
