#include "TopWire.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>

namespace top
{
    namespace
    {
        const uint32_t K[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
        };

        inline uint32_t Rotr(uint32_t x, unsigned n) { return (x >> n) | (x << (32u - n)); }

        struct FSha256
        {
            uint32_t H[8];
            uint64_t Length = 0;
            uint8_t Block[64];
            size_t Fill = 0;

            FSha256()
            {
                const uint32_t seeds[8] = {
                    0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au, 0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u,
                };
                std::memcpy(H, seeds, sizeof(seeds));
            }

            void Transform(const uint8_t* p)
            {
                uint32_t w[64];

                for (int i = 0; i < 16; ++i)
                {
                    w[i] = (uint32_t(p[i * 4]) << 24) | (uint32_t(p[i * 4 + 1]) << 16) | (uint32_t(p[i * 4 + 2]) << 8)
                        | uint32_t(p[i * 4 + 3]);
                }

                for (int i = 16; i < 64; ++i)
                {
                    const uint32_t s0 = Rotr(w[i - 15], 7) ^ Rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
                    const uint32_t s1 = Rotr(w[i - 2], 17) ^ Rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
                    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
                }

                uint32_t a = H[0], b = H[1], c = H[2], d = H[3], e = H[4], f = H[5], g = H[6], h = H[7];

                for (int i = 0; i < 64; ++i)
                {
                    const uint32_t s1 = Rotr(e, 6) ^ Rotr(e, 11) ^ Rotr(e, 25);
                    const uint32_t ch = (e & f) ^ (~e & g);
                    const uint32_t temp1 = h + s1 + ch + K[i] + w[i];
                    const uint32_t s0 = Rotr(a, 2) ^ Rotr(a, 13) ^ Rotr(a, 22);
                    const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
                    const uint32_t temp2 = s0 + maj;

                    h = g;
                    g = f;
                    f = e;
                    e = d + temp1;
                    d = c;
                    c = b;
                    b = a;
                    a = temp1 + temp2;
                }

                H[0] += a;
                H[1] += b;
                H[2] += c;
                H[3] += d;
                H[4] += e;
                H[5] += f;
                H[6] += g;
                H[7] += h;
            }

            void Update(const uint8_t* data, size_t len)
            {
                Length += uint64_t(len) * 8u;

                while (len > 0)
                {
                    const size_t take = std::min(len, 64u - Fill);
                    std::memcpy(Block + Fill, data, take);
                    Fill += take;
                    data += take;
                    len -= take;

                    if (Fill == 64)
                    {
                        Transform(Block);
                        Fill = 0;
                    }
                }
            }

            void Finish(uint8_t out[32])
            {
                const uint64_t bits = Length;
                uint8_t pad = 0x80;
                Update(&pad, 1);

                const uint8_t zero = 0;
                while (Fill != 56)
                {
                    Update(&zero, 1);
                }

                uint8_t tail[8];
                for (int i = 0; i < 8; ++i)
                {
                    tail[i] = uint8_t(bits >> (56 - 8 * i));
                }
                Update(tail, 8);

                for (int i = 0; i < 8; ++i)
                {
                    out[i * 4] = uint8_t(H[i] >> 24);
                    out[i * 4 + 1] = uint8_t(H[i] >> 16);
                    out[i * 4 + 2] = uint8_t(H[i] >> 8);
                    out[i * 4 + 3] = uint8_t(H[i]);
                }
            }
        };

        const char Base64Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

        /// Go splits the token on every dot, so a field separator anywhere else is a malformed token.
        std::vector<std::string> SplitDots(const std::string& value)
        {
            std::vector<std::string> parts;
            size_t start = 0;

            while (true)
            {
                const size_t dot = value.find('.', start);
                if (dot == std::string::npos)
                {
                    parts.push_back(value.substr(start));
                    break;
                }
                parts.push_back(value.substr(start, dot - start));
                start = dot + 1;
            }

            return parts;
        }

        bool IsAsciiDigit(char c) { return c >= '0' && c <= '9'; }

        /// Next code point at `i`, advancing `i` the way Go's `utf8.DecodeRune` does, because
        /// `strings.Map` runs that over the name before the trim. An undecodable sequence yields
        /// U+FFFD and consumes **one byte**, so a 3-byte overlong becomes three replacement
        /// characters, not one — the count is visible in what the board stores.
        uint32_t NextRune(const std::string& value, size_t& i)
        {
            const uint8_t c = uint8_t(value[i]);
            constexpr uint32_t RuneError = 0xFFFD;

            auto one = [&](uint32_t r) {
                i += 1;
                return r;
            };

            auto cont = [&](size_t need) -> bool {
                if (i + need >= value.size())
                {
                    return false;
                }
                for (size_t k = 1; k <= need; ++k)
                {
                    if ((uint8_t(value[i + k]) & 0xC0) != 0x80)
                    {
                        return false;
                    }
                }
                return true;
            };

            if (c < 0x80)
            {
                return one(c);
            }
            if ((c & 0xE0) == 0xC0 && cont(1))
            {
                const uint32_t r = ((c & 0x1Fu) << 6) | (uint8_t(value[i + 1]) & 0x3Fu);
                if (r < 0x80)
                {
                    return one(RuneError);
                }
                i += 2;
                return r;
            }
            if ((c & 0xF0) == 0xE0 && cont(2))
            {
                const uint32_t r = ((c & 0x0Fu) << 12) | ((uint8_t(value[i + 1]) & 0x3Fu) << 6) | (uint8_t(value[i + 2]) & 0x3Fu);
                if (r < 0x800 || (r >= 0xD800 && r <= 0xDFFF))
                {
                    return one(RuneError);
                }
                i += 3;
                return r;
            }
            if ((c & 0xF8) == 0xF0 && cont(3))
            {
                const uint32_t r = ((c & 0x07u) << 18) | ((uint8_t(value[i + 1]) & 0x3Fu) << 12)
                    | ((uint8_t(value[i + 2]) & 0x3Fu) << 6) | (uint8_t(value[i + 3]) & 0x3Fu);
                if (r < 0x10000 || r > 0x10FFFF)
                {
                    return one(RuneError);
                }
                i += 4;
                return r;
            }

            return one(RuneError);
        }

        void AppendRune(std::string& out, uint32_t r)
        {
            if (r < 0x80)
            {
                out.push_back(char(r));
            }
            else if (r < 0x800)
            {
                out.push_back(char(0xC0 | (r >> 6)));
                out.push_back(char(0x80 | (r & 0x3F)));
            }
            else if (r < 0x10000)
            {
                out.push_back(char(0xE0 | (r >> 12)));
                out.push_back(char(0x80 | ((r >> 6) & 0x3F)));
                out.push_back(char(0x80 | (r & 0x3F)));
            }
            else
            {
                out.push_back(char(0xF0 | (r >> 18)));
                out.push_back(char(0x80 | ((r >> 12) & 0x3F)));
                out.push_back(char(0x80 | ((r >> 6) & 0x3F)));
                out.push_back(char(0x80 | (r & 0x3F)));
            }
        }

        // Go drops exactly `r < 0x20 || r == 0x7f` (scope.go:29-33); U+0080…U+009F are kept.
        bool IsControlRune(uint32_t r) { return r < 0x20 || r == 0x7F; }

        // Go's unicode.IsSpace: the ASCII blanks, NEL, NBSP, and the Zs category.
        bool IsSpaceRune(uint32_t r)
        {
            switch (r)
            {
            case 0x09:
            case 0x0A:
            case 0x0B:
            case 0x0C:
            case 0x0D:
            case 0x20:
            case 0x85:
            case 0xA0:
            case 0x1680:
            case 0x2028:
            case 0x2029:
            case 0x202F:
            case 0x205F:
            case 0x3000:
                return true;
            default:
                return r >= 0x2000 && r <= 0x200A;
            }
        }

        bool FirstIdChar(char c)
        {
            return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        }

        bool IsLowerOrDigit(char c)
        {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        }

        bool RestIdChar(char c)
        {
            return FirstIdChar(c) || c == '_' || c == '.' || c == '-';
        }
    }

    void Sha256(const uint8_t* data, size_t len, uint8_t out[32])
    {
        FSha256 state;
        state.Update(data, len);
        state.Finish(out);
    }

    void HmacSha256(const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t out[32])
    {
        uint8_t block[64] = { 0 };
        uint8_t inner[32];

        if (keyLen > 64)
        {
            Sha256(key, keyLen, block);
        }
        else
        {
            std::memcpy(block, key, keyLen);
        }

        uint8_t ipad[64];
        uint8_t opad[64];
        for (int i = 0; i < 64; ++i)
        {
            ipad[i] = uint8_t(block[i] ^ 0x36);
            opad[i] = uint8_t(block[i] ^ 0x5C);
        }

        FSha256 state;
        state.Update(ipad, 64);
        state.Update(msg, msgLen);
        state.Finish(inner);

        FSha256 outer;
        outer.Update(opad, 64);
        outer.Update(inner, 32);
        outer.Finish(out);
    }

    std::string Base64UrlEncode(const uint8_t* data, size_t len)
    {
        std::string out;
        out.reserve(((len + 2) / 3) * 4);

        for (size_t i = 0; i < len; i += 3)
        {
            const uint32_t v = uint32_t(data[i]) << 16
                | (i + 1 < len ? uint32_t(data[i + 1]) << 8 : 0)
                | (i + 2 < len ? uint32_t(data[i + 2]) : 0);
            const size_t remaining = len - i;

            out.push_back(Base64Alphabet[(v >> 18) & 0x3F]);
            out.push_back(Base64Alphabet[(v >> 12) & 0x3F]);
            if (remaining > 1)
            {
                out.push_back(Base64Alphabet[(v >> 6) & 0x3F]);
            }
            if (remaining > 2)
            {
                out.push_back(Base64Alphabet[v & 0x3F]);
            }
        }

        return out;
    }

    std::string Sign(const std::string& body, const std::string& secret)
    {
        uint8_t mac[32];
        HmacSha256(reinterpret_cast<const uint8_t*>(secret.data()), secret.size(),
            reinterpret_cast<const uint8_t*>(body.data()), body.size(), mac);

        return Base64UrlEncode(mac, sizeof(mac));
    }

    bool IsValidId(const std::string& value)
    {
        if (value.empty() || value.size() > 128 || !FirstIdChar(value.front()))
        {
            return false;
        }

        for (size_t i = 1; i < value.size(); ++i)
        {
            if (!RestIdChar(value[i]))
            {
                return false;
            }
        }

        return true;
    }

    bool IsValidGame(const std::string& value)
    {
        // `^[a-z0-9][a-z0-9_-]{0,31}$`: unlike an id, a namespace may not start with an uppercase letter.
        if (value.empty() || value.size() > 32 || !IsLowerOrDigit(value.front()))
        {
            return false;
        }

        for (size_t i = 1; i < value.size(); ++i)
        {
            const char c = value[i];
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-'))
            {
                return false;
            }
        }

        return true;
    }

    long long UtcNowSeconds()
    {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    std::string MintToken(const std::string& secret, const std::string& game, const std::string& playerId,
        const std::string& scope, long long ttlSeconds, long long expiresAt, long long now, std::string* error)
    {
        auto fail = [&](const std::string& message) -> std::string {
            if (error)
            {
                *error = message;
            }
            return std::string();
        };

        if (secret.empty())
        {
            return fail("mint: secret is required");
        }
        if (!IsValidGame(game))
        {
            return fail("mint: game must be 1-32 characters of [a-z0-9_-], starting alphanumeric");
        }
        if (!IsValidId(playerId))
        {
            return fail("mint: player_id must match [A-Za-z0-9][A-Za-z0-9_.-]{0,127}");
        }
        // Dots separate the fields, so an id that carries one cannot be represented.
        if (playerId.find('.') != std::string::npos)
        {
            return fail("mint: player_id must not contain a dot, which is the token separator");
        }
        if (scope != "read" && scope != "write")
        {
            return fail("mint: scope must be read or write");
        }
        if (ttlSeconds <= 0)
        {
            return fail("mint: ttlSeconds must be positive");
        }

        const long long clock = now != 0 ? now : UtcNowSeconds();
        const long long expires = expiresAt != 0 ? expiresAt : clock + ttlSeconds;

        const std::string body = std::string(TokenVersion) + "." + game + "." + playerId + "." + scope + "." + std::to_string(expires);

        return body + "." + Sign(body, secret);
    }

    bool ParseToken(const std::string& token, FDecodedToken* out, bool ignoreExpiry, long long now)
    {
        const std::vector<std::string> parts = SplitDots(token);
        if (parts.size() != 6 || parts[0] != TokenVersion)
        {
            return false;
        }

        const std::string& game = parts[1];
        const std::string& playerId = parts[2];
        const std::string& scope = parts[3];
        const std::string& expires = parts[4];
        const std::string& signature = parts[5];

        if (signature.empty() || !IsValidGame(game) || !IsValidId(playerId))
        {
            return false;
        }
        if (scope != "read" && scope != "write")
        {
            return false;
        }
        // The service compares `expires <= now`, so an unsigned integer and nothing else.
        if (expires.empty() || !std::all_of(expires.begin(), expires.end(), IsAsciiDigit))
        {
            return false;
        }

        const long long expiresAt = std::strtoll(expires.c_str(), nullptr, 10);
        const long long clock = now != 0 ? now : UtcNowSeconds();
        if (!ignoreExpiry && expiresAt <= clock)
        {
            return false;
        }

        if (out)
        {
            out->Game = game;
            out->PlayerId = playerId;
            out->Scope = scope;
            out->Expires = expiresAt;
        }

        return true;
    }

    bool VerifyToken(const std::string& token, const std::string& secret, FDecodedToken* out, bool ignoreExpiry, long long now)
    {
        FDecodedToken decoded;
        if (!ParseToken(token, &decoded, ignoreExpiry, now))
        {
            return false;
        }

        const std::vector<std::string> parts = SplitDots(token);
        const std::string body = parts[0] + "." + parts[1] + "." + parts[2] + "." + parts[3] + "." + parts[4];
        const std::string expected = Sign(body, secret);

        // Constant time in the length as well as the bytes, so a wrong secret is not faster.
        if (expected.size() != parts[5].size())
        {
            return false;
        }

        uint8_t diff = 0;
        for (size_t i = 0; i < expected.size(); ++i)
        {
            diff |= uint8_t(expected[i] ^ parts[5][i]);
        }
        if (diff != 0)
        {
            return false;
        }

        if (out)
        {
            *out = decoded;
        }

        return true;
    }

    std::string CleanUsername(const std::string& utf8)
    {
        std::vector<uint32_t> runes;
        size_t i = 0;

        while (i < utf8.size())
        {
            const uint32_t r = NextRune(utf8, i);
            if (!IsControlRune(r))
            {
                runes.push_back(r);
            }
        }

        size_t start = 0;
        size_t end = runes.size();

        while (start < end && IsSpaceRune(runes[start]))
        {
            ++start;
        }
        while (end > start && IsSpaceRune(runes[end - 1]))
        {
            --end;
        }

        // The cut happens after the trim, and counts characters rather than bytes.
        const size_t kept = std::min(end - start, size_t(32));
        std::string out;
        for (size_t k = start; k < start + kept; ++k)
        {
            AppendRune(out, runes[k]);
        }

        return out;
    }
}
