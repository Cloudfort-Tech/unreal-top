// Command-line seam over the engine-free core, used by scripts/verify-token-parity.ps1 to check
// this implementation against the Go service's own verifier. Kept out of the plugin sources: it
// is a build-time tool, not something a shipped game links against.
#include "TopWire.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace
{
    void Usage()
    {
        std::printf("usage:\n"
            "  top-token-tool mint <secret> <game> <player_id> <scope> <ttl_seconds> <unix_now>\n"
            "  top-token-tool verify <secret> <token>...\n"
            "  top-token-tool clean <hex-utf8>...\n");
    }

    std::vector<std::string> Args(int argc, char** argv)
    {
        return std::vector<std::string>(argv + 1, argv + argc);
    }

    int HexNibble(char c)
    {
        if (c >= '0' && c <= '9')
        {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f')
        {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F')
        {
            return c - 'A' + 10;
        }
        return -1;
    }

    bool FromHex(const std::string& text, std::string& out)
    {
        if (text.size() % 2 != 0)
        {
            return false;
        }

        out.clear();
        for (size_t i = 0; i < text.size(); i += 2)
        {
            const int hi = HexNibble(text[i]);
            const int lo = HexNibble(text[i + 1]);
            if (hi < 0 || lo < 0)
            {
                return false;
            }
            out.push_back(char((hi << 4) | lo));
        }

        return true;
    }

    std::string ToHex(const std::string& bytes)
    {
        static const char Digits[] = "0123456789abcdef";
        std::string out;
        out.reserve(bytes.size() * 2);
        for (const char c : bytes)
        {
            const uint8_t b = uint8_t(c);
            out.push_back(Digits[b >> 4]);
            out.push_back(Digits[b & 0x0F]);
        }
        return out;
    }
}

int main(int argc, char** argv)
{
    const std::vector<std::string> rest = Args(argc, argv);
    if (rest.size() < 2)
    {
        Usage();
        return 2;
    }

    const std::string& command = rest[0];

    if (command == "clean")
    {
        // Hex in, hex out, so a shell never has to carry a byte the name is made of.
        for (size_t i = 1; i < rest.size(); ++i)
        {
            std::string input;
            if (!FromHex(rest[i], input))
            {
                std::printf("BAD_HEX %s\n", rest[i].c_str());
                return 1;
            }

            std::printf("%s\n", ToHex(top::CleanUsername(input)).c_str());
        }

        return 0;
    }

    const std::string& secret = rest[1];

    if (command == "mint")
    {
        if (rest.size() != 7)
        {
            Usage();
            return 2;
        }

        std::string error;
        const std::string token = top::MintToken(secret, rest[2], rest[3], rest[4],
            std::strtoll(rest[5].c_str(), nullptr, 10), 0, std::strtoll(rest[6].c_str(), nullptr, 10), &error);

        if (token.empty())
        {
            std::printf("MINT_FAIL %s\n", error.c_str());
            return 1;
        }

        std::printf("%s\n", token.c_str());
        return 0;
    }

    if (command == "verify")
    {
        // Verdicts print on stdout, one per token, and the exit code stays 0: the parity script
        // reads the words, and a refusal is an answer rather than a tool failure.
        for (size_t i = 2; i < rest.size(); ++i)
        {
            top::FDecodedToken decoded;
            if (top::VerifyToken(rest[i], secret, &decoded))
            {
                std::printf("VALID %s %s %s %lld\n", decoded.Game.c_str(), decoded.PlayerId.c_str(),
                    decoded.Scope.c_str(), decoded.Expires);
            }
            else
            {
                std::printf("INVALID\n");
            }
        }

        return 0;
    }

    Usage();
    return 2;
}
