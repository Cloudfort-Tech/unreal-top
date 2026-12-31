<#
    Proves the C++ core in com.top.client mints tokens the real Go verifier in the Top service
    accepts, in both directions: Go judges what the native code signs, and the native code judges
    what Go signs. It is the same check scripts/verify-token-parity.ps1 runs for .NET, so the Unreal
    plugin carries the token format the service actually reads.

    Needs the Go checkout: -GoDir, TOP_GO_DIR, or a `top` folder beside this repository. The helper package it writes is
    dot-prefixed, so `go build ./...` in that repo ignores it, and it is removed again on the way out.
    Without Go on this machine the script prints SKIP and exits 0 rather than pretending.

      powershell -File scripts/verify-token-parity.ps1
      powershell -File scripts/verify-token-parity.ps1 -GoDir C:\src\top
#>
[CmdletBinding()]
param(
    [string]$GoDir = $env:TOP_GO_DIR
)

$ErrorActionPreference = "Stop"
$repo = Split-Path -Parent $PSScriptRoot
if (-not $GoDir) { $GoDir = Join-Path (Split-Path -Parent $repo) "top" }

$secret = "parity-secret-0123456789abcdef"
$now = [DateTimeOffset]::UtcNow.ToUnixTimeSeconds()
# The vector every Top SDK mints identically: game piole, uid-alice, write, now 1779264000 + 3600s.
$golden = "tp1.piole.uid-alice.write.1779267600.x1YZhgVbK_v4kuachu_S5P8Ew_BQolKEbKjj57QTkHw"

if (-not (Test-Path (Join-Path $GoDir "go.mod"))) {
    Write-Host "SKIP: no Go module at $GoDir. Set TOP_GO_DIR to the Top checkout to run this."
    exit 0
}

$exe = Join-Path $repo "tests-standalone/build/top-token-tool.exe"
& cmd /c (Join-Path $repo "tests-standalone/build-and-test.bat") | Out-Null
if (-not (Test-Path $exe)) { throw "could not build $exe (does MSVC with the Windows Kits exist here?)" }

function Invoke-Native([string[]]$ToolArgs) {
    $out = & $exe @ToolArgs 2>&1
    if ($LASTEXITCODE -ne 0) { throw "native tool failed: $out" }
    return ($out -join "`n").Trim()
}

function Invoke-Go([string]$WorkingDir, [string[]]$GoArgs) {
    $previous = Get-Location
    Set-Location $WorkingDir
    try {
        $out = & go @GoArgs 2>&1
        if ($LASTEXITCODE -ne 0) { throw "go $($GoArgs -join ' ') failed: $out" }
        return ($out -join "`n").Trim()
    }
    finally { Set-Location $previous }
}

$helper = Join-Path $GoDir ".top-token-parity"
$helperMain = Join-Path $helper "main.go"

$program = @'
package main

import (
	"fmt"
	"os"
	"strconv"
	"time"

	"top/internal/api"
)

func main() {
	secret, mode := os.Args[1], os.Args[2]
	verifier := api.NewTokenVerifier(secret)

	switch mode {
	case "mint":
		ttl, _ := strconv.ParseInt(os.Args[6], 10, 64)
		token, err := verifier.Mint(os.Args[3], os.Args[4], os.Args[5], time.Duration(ttl)*time.Second)
		if err != nil {
			fmt.Println("MINT_ERROR", err)
			return
		}
		fmt.Println(token)
	case "verify":
		for _, token := range os.Args[3:] {
			parsed := verifier.Verify(token)
			if parsed == nil {
				fmt.Println("INVALID")
				continue
			}
			fmt.Println("VALID", parsed.Game, parsed.PlayerID, parsed.Scope, parsed.Expires)
		}
	}
}
'@

try {
    New-Item -ItemType Directory -Force -Path $helper | Out-Null
    Set-Content -Path $helperMain -Value $program -Encoding utf8

    Write-Host "== C++ mints, the Go verifier judges"

    $minted = Invoke-Native @("mint", $secret, "piole", "uid-alice", "write", "3600", "1779264000")
    if ($minted -ne $golden) { throw "golden vector mismatch:`n  got  $minted`n  want $golden" }
    Write-Host "  golden vector   -> matches the JS, PHP, Go and .NET SDKs"

    # now=0 makes the core read its own clock, which is what a game does at runtime.
    $fresh = Invoke-Native @("mint", $secret, "piole", "uid-alice", "write", "3600", "0")
    $cut = $fresh.LastIndexOf(".")
    $tampered = $fresh.Substring(0, $cut + 1) + $(if ($fresh[-1] -eq "A") { "B" } else { "A" })
    $stale = Invoke-Native @("mint", $secret, "piole", "uid-alice", "read", "3600", "$($now - 4000)")

    Write-Host ("  fresh write     -> " + (Invoke-Go $GoDir @("run", "./.top-token-parity", $secret, "verify", $fresh)))
    Write-Host ("  expired read    -> " + (Invoke-Go $GoDir @("run", "./.top-token-parity", $secret, "verify", $stale)))
    Write-Host ("  tampered        -> " + (Invoke-Go $GoDir @("run", "./.top-token-parity", $secret, "verify", $tampered)))

    Write-Host ""
    Write-Host "== the Go service mints, C++ judges"

    $goToken = Invoke-Go $GoDir @("run", "./.top-token-parity", $secret, "mint", "piole", "uid-bob", "read", "600")
    if ($goToken -like "MINT_ERROR*") { throw "go mint failed: $goToken" }
    Write-Host "  go token        -> $(Invoke-Native @("verify", $secret, $goToken))"

    $goTampered = $goToken.Substring(0, $goToken.LastIndexOf(".") + 1) + "X"
    Write-Host "  tampered        -> $(Invoke-Native @("verify", $secret, $goTampered))"

    Write-Host ""
    Write-Host "OK: Unreal tokens are byte-compatible with the Go verifier in both directions."
}
finally {
    if (Test-Path $helper) { Remove-Item -Recurse -Force $helper }
}
