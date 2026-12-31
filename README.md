# Top Unreal SDK

Native Unreal Engine 5 plugin (`com.top.client`) for the **Top leaderboard, ranking and
matchmaking service** (<https://top.cloudfort.ir>) — the same wire format the Go service,
the [JS SDK](https://www.npmjs.com/package/@cloudfort/top-sdk), the PHP, .NET and Godot/Summer
SDKs speak, over the engine's own HTTP and JSON stacks.

- **Blueprint ready** — `UTopClient` actor component, one call per service endpoint, every answer
  delivered as `(Reply, Payload)` so a single bound event can log a failure and read a result.
- **Two ways to search for a match** — `JoinQueue` for a caller that runs its own poll, and
  `WaitForMatch`, which joins, polls on a ticker, reports progress, and hands back the match.
- **Two credentials, one property** — `ApiKey` holds either the game key or a `tp1.…` player token,
  sent as `X-API-Key`. Player-scoped calls read the account out of a token themselves.
- **Tokens mintable in-engine** — `MintPlayerToken` signs a player token with no server round trip
  (backend-owned secret), `MintTokenAsync` asks the service instead so no secret ships in a build.
- **Nothing to link** — no prebuilt native library and no third-party dependency, so the plugin
  builds for every platform the engine ships HTTP for.

## Layout

| Path | Contents |
| --- | --- |
| `com.top.client/` | The UE 5.3+ plugin (copy into `YourProject/Plugins/`) |
| `com.top.client/Source/TopClient/Public/TopWire.h` | Engine-free core: SHA-256, HMAC, base64url, the token format, the identifier rules |
| `com.top.client/Source/TopClient/Public/TopClientComponent.h` | The `UTopClient` Blueprint surface |
| `tests-standalone/` | MSVC build + 84 assertions for the core, no engine needed (`build-and-test.bat`) |
| `tools/top-token-tool.cpp` | `mint` / `verify` CLI over the same core, for shell checks and fixtures |
| `scripts/verify-token-parity.ps1` | Proves the C++ tokens against the real Go verifier, in both directions |

## Install

1. Copy `com.top.client/` into `YourProject/Plugins/`.
2. `Edit -> Plugins -> Networking -> Top Leaderboards Client`, enable, restart.
3. Add the component to an actor (or spawn it from Blueprint) and set `Game` before `BeginPlay`.

No `Build.cs` change and no target-rule entry are needed: the module pulls only `Core`,
`CoreUObject`, `Engine`, `HTTP` and `Json`.

## Quick start

### A player client, holding a token

```cpp
#include "TopClient.h"           // LogTopClient
#include "TopClientComponent.h"

UTopClient* Top = NewObject<UTopClient>(this);
Top->BaseUrl = TEXT("https://top.cloudfort.ir");
Top->Game = TEXT("piole");
Top->ApiKey = PlayerTokenFromYourBackend; // tp1.piole.uid-alice.write.…
Top->RegisterComponent();

FTopScoreSubmission Score;
Score.Value = 1240;
Score.Streak = 3; // -1 left alone means "not sent"

FTopOnRank OnRank;
OnRank.BindDynamic(this, &AMyActor::HandleRank);
Top->SubmitScore(TEXT("weekly-2026-49"), Score, OnRank);

// Declared in AMyActor's header with UFUNCTION(), which a dynamic delegate needs to find it.
void AMyActor::HandleRank(const FTopReply& Reply, const FTopPlayerRank& Rank)
{
    if (!Reply.bOk)
    {
        UE_LOG(LogTopClient, Warning, TEXT("%s: %s"), *Reply.Action, *Reply.Error);
        return;
    }
    UE_LOG(LogTopClient, Display, TEXT("rank %d of %d"), Rank.Rank, Rank.TotalPlayers);
}
```

Blueprint does the same thing by binding a custom event to the node's `OnDone` pin — the callbacks
are dynamic delegates, so C++ binds a `UFUNCTION()` of a `UObject` (`BindDynamic`) rather than a lambda.
`Reply.bOk` is true only for a 2xx that carried JSON: a 4xx, a 5xx, a call refused locally, a request
that never answered and a proxy page behind a 200 all leave it false;
`bTransient` marks the ones worth retrying, `bAuth` the ones that need a fresh token.

### A backend-in-the-loop search

```cpp
FTopJoinRequest Join;
Join.PlayerId = TEXT("uid-alice");
Join.Username = TEXT("Alice");
Join.MaxWaitMs = 30000;

// -1 as the timeout: the join's MaxWaitMs, else the component's MatchWaitSeconds.
FTopOnMatch OnMatched;
OnMatched.BindDynamic(this, &AMyActor::HandleMatched);
FTopOnMatchStatus OnTick; // optional: leave it unbound when no search timer is shown
OnTick.BindDynamic(this, &AMyActor::HandleSearchTick);

Top->WaitForMatch(TEXT("ranked-1v1"), Join, -1.0f, OnMatched, OnTick);
```

`HandleMatched` fires once: with a `FTopMatch`, or with `StatusCode` 408 when the budget ran out,
499 when `CancelMatchSearch` stopped it, or the service's own refusal. The queue is left on the way
out of every search that did not find a match, so a timeout does not strand the account in the pool.

### Minting where the secret is not the game's

```cpp
FString Error;
const FString Token = UTopClient::MintPlayerToken(
    Secret, TEXT("piole"), TEXT("uid-alice"), TEXT("write"), 43200, Error);
if (Error.IsEmpty())
{
    Request->SetHeader(TEXT("X-API-Key"), Token);
}
```

`ParsePlayerToken` reads the fields back without checking the signature; only the service can
confirm a signature, so use this to know whose token it is, never to trust one.

## The trust line

A shipped build must not carry the game key: it can rewrite any player's score in the namespace.
Ship a player token and keep the key on your backend. What the SDK offers both ways is deliberate —
`MintPlayerToken` needs the secret, so it belongs in a server-side build or a development tool, and
`MintTokenAsync` exists for the case where the backend can be asked instead.

## Validation status

- **Core: compiled and run.** `tests-standalone/build-and-test.bat` builds `TopWire.cpp` with MSVC
  x64 (`cl 19.44`, `/W4`, zero warnings) and runs 84 assertions: FIPS 180-4 SHA-256 vectors, RFC 4231
  HMAC cases plus a derived long-key identity, RFC 4648 base64url vectors, the golden token, expiry
  and tamper refusals, the identifier rules, and 27 `cleanUsername` pairs measured against the
  service's own Go function — malformed byte sequences included, where Go yields one U+FFFD per
  undecodable byte.
- **Token: byte-compatible with the service.** `scripts/verify-token-parity.ps1` mints in C++ and
  verifies with Go's `api.NewTokenVerifier`, then the other way round, and checks the shared golden
  vector that the JS, PHP and .NET SDKs also assert.
- **Engine integration: not compiled here.** The build box has no Unreal Engine installed, so
  `TopClientComponent.cpp`, `TopClientTypes.h` and the UHT macros are statically reviewed against
  the engine API rather than built. Compiling inside a real UE 5.3+ project is the remaining gate;
  an error there is most likely a macro or a header-path detail, not the wire format, which is
  already proven.

## Documentation

- `com.top.client/README.md` — the plugin reference: every method, the reply fields, and the
  sentinel conventions Blueprint needs (`-1` for "not sent", empty string for "absent").
- Service, routes and limits: <https://top.cloudfort.ir/docs> and its
  [`/openapi.json`](https://top.cloudfort.ir/openapi.json); the routes are the same ones the Go,
  JS, PHP, .NET and Godot/Summer SDKs document, and each of them that mints a token does it
  byte-identically.

## Requirements

| | |
| --- | --- |
| Engine | Unreal Engine 5.3 or newer |
| Modules | public deps are `Core`, `CoreUObject`, `Engine`; `HTTP` and `Json` are private — nothing to link, no third-party module |
| Platforms | anything the engine ships HTTP for — the plugin links no prebuilt native library |
| C++ core | `TopWire.h`/`TopWire.cpp` are engine-free, so they also build outside a project (`tests-standalone/`) |

MIT License
