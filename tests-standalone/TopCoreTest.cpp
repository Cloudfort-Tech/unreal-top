// Engine-free proof for the Top wire format: compiles TopWire.cpp with nothing but a C++
// compiler, asserts the token vector the Go verifier signs, and exits non-zero on a mismatch.
// Run through tests-standalone/build-and-test.bat.
#include "TopWire.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace
{
    int Failures = 0;
    int Checks = 0;

    void Check(bool ok, const char* what)
    {
        ++Checks;
        if (!ok)
        {
            ++Failures;
            std::printf("FAIL  %s\n", what);
        }
    }

    void CheckStr(const std::string& got, const std::string& want, const char* what)
    {
        ++Checks;
        if (got == want)
        {
            return;
        }

        ++Failures;
        std::printf("FAIL  %s\n      got  %s\n      want %s\n", what, got.c_str(), want.c_str());
    }

    void CheckNum(long got, long want, const char* what)
    {
        ++Checks;
        if (got == want)
        {
            return;
        }

        ++Failures;
        std::printf("FAIL  %s\n      got  %ld\n      want %ld\n", what, got, want);
    }

    std::string Hex(const uint8_t* bytes, size_t len)
    {
        static const char* digits = "0123456789abcdef";
        std::string out;
        out.reserve(len * 2);
        for (size_t i = 0; i < len; ++i)
        {
            out.push_back(digits[bytes[i] >> 4]);
            out.push_back(digits[bytes[i] & 0x0F]);
        }
        return out;
    }

    void CheckSha256(const std::string& input, const std::string& wantHex, const char* what)
    {
        uint8_t out[32];
        top::Sha256(reinterpret_cast<const uint8_t*>(input.data()), input.size(), out);
        CheckStr(Hex(out, sizeof(out)), wantHex, what);
    }

    void CheckHmac(const std::string& key, const std::string& msg, const std::string& wantHex, const char* what)
    {
        uint8_t out[32];
        top::HmacSha256(reinterpret_cast<const uint8_t*>(key.data()), key.size(),
            reinterpret_cast<const uint8_t*>(msg.data()), msg.size(), out);
        CheckStr(Hex(out, sizeof(out)), wantHex, what);
    }

    std::string B64(const std::string& raw)
    {
        return top::Base64UrlEncode(reinterpret_cast<const uint8_t*>(raw.data()), raw.size());
    }

    std::string FromHex(const char* text)
    {
        auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9')
            {
                return c - '0';
            }
            if (c >= 'a' && c <= 'f')
            {
                return c - 'a' + 10;
            }
            return c - 'A' + 10;
        };

        std::string out;
        const size_t len = std::strlen(text);
        for (size_t i = 0; i + 1 < len; i += 2)
        {
            out.push_back(char((nibble(text[i]) << 4) | nibble(text[i + 1])));
        }
        return out;
    }
}

int main()
{
    // FIPS 180-4 examples: the empty message, a short one, and a 56-byte message whose padding
    // spills into a second block.
    CheckSha256("", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "sha256 empty");
    CheckSha256("abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "sha256 abc");
    CheckSha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "sha256 56 bytes");

    // RFC 4231 test cases 1 and 2.
    CheckHmac(std::string(20, char(0x0b)), "Hi There",
        "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7", "hmac rfc4231 case 1");
    CheckHmac("Jefe", "what do ya want for nothing?",
        "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843", "hmac rfc4231 case 2");

    {
        // RFC 2104 says an oversized key is hashed first, so that branch is checked against its own
        // rule rather than a second hand-copied digest.
        const std::string longKey(131, char(~0x55));
        const std::string msg = "Test Using Larger Than Block-Size Key - Hash Key First";

        uint8_t hashed[32];
        top::Sha256(reinterpret_cast<const uint8_t*>(longKey.data()), longKey.size(), hashed);
        const std::string shortKey(reinterpret_cast<const char*>(hashed), sizeof(hashed));

        uint8_t a[32];
        uint8_t b[32];
        top::HmacSha256(reinterpret_cast<const uint8_t*>(longKey.data()), longKey.size(),
            reinterpret_cast<const uint8_t*>(msg.data()), msg.size(), a);
        top::HmacSha256(reinterpret_cast<const uint8_t*>(shortKey.data()), shortKey.size(),
            reinterpret_cast<const uint8_t*>(msg.data()), msg.size(), b);
        Check(std::memcmp(a, b, sizeof(a)) == 0, "hmac hashes a key over 64 bytes");
    }

    // RFC 4648 vectors without padding (Go's base64.RawURLEncoding), plus the alphabet's two edges.
    CheckStr(B64("f"), "Zg", "base64url f");
    CheckStr(B64("fo"), "Zm8", "base64url fo");
    CheckStr(B64("foo"), "Zm9v", "base64url foo");
    CheckStr(B64("foob"), "Zm9vYg", "base64url foob");
    CheckStr(B64("fooba"), "Zm9vYmE", "base64url fooba");
    CheckStr(B64("foobar"), "Zm9vYmFy", "base64url foobar");
    CheckStr(B64(std::string("\xfb\xff", 2)), "-_8", "base64url uses - and _");

    {
        // Signed by the Go verifier for TOP_TOKEN_SECRET=parity-secret-0123456789abcdef, and
        // re-signed here, so the native path is tied to the service's byte output.
        const std::string secret = "parity-secret-0123456789abcdef";
        const std::string golden =
            "tp1.piole.uid-alice.write.1779267600.x1YZhgVbK_v4kuachu_S5P8Ew_BQolKEbKjj57QTkHw";
        const long long live = 1779267599;

        std::string error;
        CheckStr(top::MintToken(secret, "piole", "uid-alice", "write", 3600, 1779267600, 1779264000, &error),
            golden, "mint equals the golden token");
        CheckStr(error, "", "mint reports no error");

        top::FDecodedToken decoded;
        Check(top::VerifyToken(golden, secret, &decoded, false, live), "verify the golden token");
        CheckStr(decoded.Game, "piole", "decoded game");
        CheckStr(decoded.PlayerId, "uid-alice", "decoded player");
        CheckStr(decoded.Scope, "write", "decoded scope");
        CheckNum(long(decoded.Expires), 1779267600L, "decoded expiry");

        // Go compares `expires <= now`, so the expiry second itself is already too late.
        Check(!top::VerifyToken(golden, secret, &decoded, false, 1779267600), "verify refuses the expiry second");
        Check(top::VerifyToken(golden, secret, &decoded, true, 1796457600), "verify reads an expired token on request");
        Check(!top::VerifyToken(golden, "other-secret", &decoded, false, live), "verify refuses another secret");

        const std::string sigBad = golden.substr(0, golden.size() - 1) + "x";
        Check(!top::VerifyToken(sigBad, secret, &decoded, false, live), "verify refuses a changed signature");

        const std::string bodyBad = "tp1.piole.uid-bob.write.1779267600." + golden.substr(golden.rfind('.') + 1);
        Check(!top::VerifyToken(bodyBad, secret, &decoded, false, live), "verify refuses a renamed player");

        Check(!top::VerifyToken("tp2.piole.uid-alice.write.1779267600.aaaa", secret, &decoded, false, live),
            "verify refuses another version");
        Check(!top::VerifyToken("tp1.piole.uid-alice.write.1779267600", secret, &decoded, false, live),
            "verify refuses five parts");
        Check(!top::VerifyToken("tp1.piole.uid-alice.write.1779267600.aaa.bbb", secret, &decoded, false, live),
            "verify refuses seven parts");
        Check(!top::VerifyToken("tp1.piole.uid-alice.admin.1779267600.aaa", secret, &decoded, false, live),
            "verify refuses an unknown scope");
        Check(!top::VerifyToken("tp1.piole.uid-alice.write.0x1.aaa", secret, &decoded, false, live),
            "verify refuses a non-decimal expiry");

        Check(top::ParseToken(sigBad, &decoded, true, live), "parse ignores the signature");
        CheckNum(long(decoded.Expires), 1779267600L, "parse reads the expiry");
        Check(!top::ParseToken("tp1.piole.x--!.write.1779267600.aaa", &decoded, true, live),
            "parse refuses a malformed player id");
    }

    {
        std::string error;
        Check(top::MintToken("", "piole", "uid-alice", "write", 3600, 0, 1779264000, &error).empty(),
            "mint needs a secret");
        Check(!error.empty(), "mint explains the missing secret");
        error.clear();
        Check(top::MintToken("s", "Piole", "uid-alice", "write", 3600, 0, 1779264000, &error).empty(),
            "mint refuses an uppercase game");
        error.clear();
        Check(top::MintToken("s", "piole", "uid.alice", "write", 3600, 0, 1779264000, &error).empty(),
            "mint refuses a dotted player id");
        Check(error.find("separator") != std::string::npos, "mint names the separator as the reason");
        error.clear();
        Check(top::MintToken("s", "piole", "uid-alice", "admin", 3600, 0, 1779264000, &error).empty(),
            "mint refuses an unknown scope");
        error.clear();
        Check(top::MintToken("s", "piole", "uid-alice", "write", 0, 0, 1779264000, &error).empty(),
            "mint refuses a non-positive ttl");
        CheckStr(top::MintToken("s", "piole", "uid-alice", "read", 60, 0, 1779264000, &error),
            top::MintToken("s", "piole", "uid-alice", "read", 120, 1779264060, 1779264000, &error),
            "an absolute expiry wins over the ttl");
    }

    Check(top::IsValidId("a"), "id: one character");
    Check(top::IsValidId("uid-alice"), "id: letters, digits and dash");
    Check(top::IsValidId("A_1.-z"), "id: underscore dot dash");
    Check(top::IsValidId(std::string(128, 'a')), "id: 128 characters");
    Check(!top::IsValidId(std::string(129, 'a')), "id: 129 characters refused");
    Check(!top::IsValidId(""), "id: empty refused");
    Check(!top::IsValidId("-lead"), "id: must not start with punctuation");
    Check(!top::IsValidId("has space"), "id: space refused");
    Check(!top::IsValidId("has#hash"), "id: symbol refused");

    Check(top::IsValidGame("piole"), "game: lower case");
    Check(top::IsValidGame("a_b-c9"), "game: underscore dash digit");
    Check(top::IsValidGame(std::string(32, 'a')), "game: 32 characters");
    Check(!top::IsValidGame(std::string(33, 'a')), "game: 33 characters refused");
    Check(!top::IsValidGame("Piole"), "game: uppercase refused");
    Check(!top::IsValidGame("-piole"), "game: must not start with punctuation");
    Check(!top::IsValidGame("pio.le"), "game: dot refused");

    {
        // Every pair below is measured rather than reasoned out: the inputs and the answers are what
        // the service's own cleanUsername returns (internal/api/scope.go:26-37), read through a
        // temporary in-package probe over the Go source on 2026-12-05. Hex, so no shell has to carry
        // the bytes a name is made of — including the ones no decoder accepts. Go's utf8.DecodeRune
        // reports one U+FFFD per undecodable **byte**, so a 3-byte overlong is three replacement
        // characters, and the trim is unicode.IsSpace, which leaves C1, U+200B and U+FEFF alone.
        // To re-derive them: a temporary in-package probe next to scope.go printing cleanUsername
        // over these inputs, diffed against `top-token-tool clean <hex>` (see tools/top-token-tool.cpp).
        struct FCleanCase
        {
            const char* InputHex;
            const char* WantHex;
        };

        const FCleanCase Cases[] = {
            { "2020416c690a6301652020", "416c696365" }, // spaces, a newline and a control byte
            { "61616161616161616161616161616161616161616161616161616161616161616161616161616161", "6161616161616161616161616161616161616161616161616161616161616161" }, // 40 ascii characters cut to 32
            { "d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4" "d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4", "d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4" "d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4d8b4" }, // 40 persian characters cut to 32 runes, not 32 bytes
            { "74616209736570", "746162736570" }, // a tab dropped from the middle
            { "62656c6c07686f70", "62656c6c686f70" }, // a bell dropped from the middle
            { "64656c7f7465", "64656c7465" }, // U+007F dropped
            { "c2a0416e6ec2a0", "416e6e" }, // nbsp trimmed at both edges
            { "c285416e6ec285", "416e6e" }, // NEL trimmed at both edges
            { "e38080416e6ee38080", "416e6e" }, // ideographic space trimmed at both edges
            { "61c28062", "61c28062" }, // C1 U+0080 kept
            { "c29f416e6ec29f", "c29f416e6ec29f" }, // C1 U+009F kept
            { "61e2808b62", "61e2808b62" }, // U+200B kept: not in Go's space set
            { "202020", "" }, // spaces only
            { "efbbbf416e6e", "efbbbf416e6e" }, // BOM kept: not in Go's space set
            { "e2808b20c2a0", "e2808b" }, // U+200B survives an edge trim that takes the space and the nbsp
            { "f09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eae" "f09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eae" "f09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eae" "f09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eae", "f09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eae" "f09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eae" "f09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eaef09f8eae" "f09f8eaef09f8eae" }, // 40 emoji cut to 32 runes
            { "fffe416e6e", "efbfbdefbfbd416e6e" }, // two invalid lead bytes each become one U+FFFD
            { "618062", "61efbfbd62" }, // a stray continuation byte becomes one U+FFFD
            { "e0808078", "efbfbdefbfbdefbfbd78" }, // a 3-byte overlong becomes three U+FFFD, one per byte
            { "eda08078", "efbfbdefbfbdefbfbd78" }, // an encoded surrogate becomes three U+FFFD
            { "f490808078", "efbfbdefbfbdefbfbdefbfbd78" }, // past U+10FFFF becomes four U+FFFD
            { "f09f8e", "efbfbdefbfbdefbfbd" }, // a truncated 4-byte sequence becomes three U+FFFD
            { "c2", "efbfbd" }, // a truncated 2-byte sequence becomes one U+FFFD
            { "20200120c280200b2020", "c280" }, // controls dropped, and the C1 that survives is kept through the trim
            { "d9bed8a7d8b1d8b320d986d8a7d985", "d9bed8a7d8b1d8b320d986d8a7d985" }, // a persian name with an inner space kept as is
            { "78787878787878787878787878787878787878787878787878787878787878e38080", "78787878787878787878787878787878787878787878787878787878787878" }, // the trailing trim happens before the 32 rune cap
            { "e38080787878787878787878787878787878787878787878787878787878787878787878", "7878787878787878787878787878787878787878787878787878787878787878" }, // the leading trim happens before the 32 rune cap
        };

        for (const FCleanCase& Item : Cases)
        {
            const std::string got = top::CleanUsername(FromHex(Item.InputHex));
            CheckStr(Hex(reinterpret_cast<const uint8_t*>(got.data()), got.size()), Item.WantHex,
                (std::string("clean: ") + Item.InputHex).c_str());

        }
    }

    std::printf("Top core: %d check(s), %d failure(s)\n", Checks, Failures);
    return Failures == 0 ? 0 : 1;
}
