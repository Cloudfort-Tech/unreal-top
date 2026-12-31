// Top wire format, engine-free on purpose: SHA-256, HMAC, base64url, the player-token format and
// the identifier rules the service enforces. No Unreal headers here, so the same translation unit
// compiles inside the plugin and under tests-standalone/build-and-test.bat with nothing but MSVC,
// which is how the token format is proven byte-compatible with the Go verifier.
//
// All strings are UTF-8. The namespace is `top`, not `Top`, to stay clear of Unreal's type names.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace top
{
    /// What a player token proves. Mirrors `internal/api/playertoken.go`.
    struct FDecodedToken
    {
        std::string Game;
        std::string PlayerId;
        std::string Scope;    // "read" or "write"
        long long Expires = 0; // unix seconds; the last usable second is the one before it
    };

    inline constexpr const char* TokenVersion = "tp1";

    /// What the service mints when a request omits ttl_seconds.
    inline constexpr long long DefaultTtlSeconds = 43200;

    /// The ceiling POST /v1/games/{game}/tokens will sign; local minting is not capped.
    inline constexpr long long MaxServiceTtlSeconds = 2592000;

    /// FIPS 180-4 SHA-256 over one buffer.
    void Sha256(const uint8_t* data, size_t len, uint8_t out[32]);

    /// HMAC-SHA256 (RFC 2104), key and message as raw bytes.
    void HmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t out[32]);

    /// base64url without padding, which is Go's `base64.RawURLEncoding`: no '=', and -_ instead of +/.
    std::string Base64UrlEncode(const uint8_t* data, size_t len);

    /// HMAC-SHA256 of the signed body, as the token carries it.
    std::string Sign(const std::string& body, const std::string& secret);

    /**
     * `tp1.<game>.<player_id>.<scope>.<expires_unix>.<signature>`, signed with the service's
     * TOP_TOKEN_SECRET.
     *
     * @param expiresAt  Absolute unix expiry; 0 means "now + ttlSeconds".
     * @param now        Wall clock override for tests; 0 means the real clock.
     * @param error      Filled with the reason when the format cannot carry the input.
     * @return           The token, or an empty string with `error` set.
     */
    std::string MintToken(const std::string& secret, const std::string& game, const std::string& playerId,
        const std::string& scope = "write", long long ttlSeconds = DefaultTtlSeconds, long long expiresAt = 0,
        long long now = 0, std::string* error = nullptr);

    /// Fields of a token without touching the signature: enough to know who it names, proof of nothing.
    bool ParseToken(const std::string& token, FDecodedToken* out, bool ignoreExpiry = false, long long now = 0);

    /// The identity a token proves, or false when the format, the signature or the clock refuses it.
    bool VerifyToken(const std::string& token, const std::string& secret, FDecodedToken* out,
        bool ignoreExpiry = false, long long now = 0);

    /// Player, leaderboard, queue and match-code ids: 1-128 chars, `[A-Za-z0-9][A-Za-z0-9_.-]*` (`scope.go:17`).
    bool IsValidId(const std::string& value);

    /// Game namespaces: 1-32 chars, `[a-z0-9][a-z0-9_-]*` (`scope.go:18`).
    bool IsValidGame(const std::string& value);

    /**
     * What the service stores for a name (`scope.go:26-37`): control characters dropped, edges
     * trimmed, at most 32 characters. The character tests follow Go, not the C locale: only U+0000…
     * U+001F and U+007F are dropped (C1 stays), U+0085 and U+00A0 count as edge space, U+200B is not
     * a space, and a byte sequence Go cannot decode becomes U+FFFD, the way `strings.Map` leaves it.
     */
    std::string CleanUsername(const std::string& utf8);

    /// Unix seconds, so a caller can pass 0 and get the real clock.
    long long UtcNowSeconds();
}
