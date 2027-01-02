$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Path OBJ/ui -Force | Out-Null
    $src = Get-ChildItem -Path APP\*.c, PROTOCOL\*.c | ForEach-Object { $_.FullName }
    & gcc -DUI_VERIFY -std=c99 -Wall -Wextra -Werror -O2 -ITEST -IAPP -IUSER -IHARDWARE -IPROTOCOL -ISYSTEM/usart -IFATFS TEST/test_gateway.c @src FATFS/ff.c -o OBJ/gateway_test.exe
    if ($LASTEXITCODE -ne 0) { throw "Host build failed" }
    & .\OBJ\gateway_test.exe | Tee-Object -FilePath OBJ/test-results.txt
    if ($LASTEXITCODE -ne 0) { throw "Tests failed" }
} finally {
    Pop-Location
}
