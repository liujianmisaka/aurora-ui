# End-to-end smoke test for aurora_lsp: sends JSON-RPC messages over stdio and
# verifies hover, document symbols, formatting and definition responses.
param(
    [string]$Exe = "build/msvc-release/bin/aurora_lsp.exe"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
Set-Location $root
if (-not (Test-Path $Exe)) {
    throw "aurora_lsp executable not found: $Exe"
}

function Frame([string]$json) {
    return "Content-Length: $([Text.Encoding]::UTF8.GetByteCount($json))`r`n`r`n$json"
}

$uri = "file:///aurora-lsp-test.aurora.ui"
$text = "panel name=root width=400 height=200\n  label text=Hello\n"
$requests = @(
    '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}',
    '{"jsonrpc":"2.0","method":"initialized","params":{}}',
    ('{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"' + $uri + '","languageId":"aurora-ui","version":1,"text":"' + ($text -replace "`n", '\n') + '"}}}'),
    ('{"jsonrpc":"2.0","id":2,"method":"textDocument/hover","params":{"textDocument":{"uri":"' + $uri + '"},"position":{"line":0,"character":0}}}'),
    ('{"jsonrpc":"2.0","id":3,"method":"textDocument/documentSymbol","params":{"textDocument":{"uri":"' + $uri + '"}}}'),
    ('{"jsonrpc":"2.0","id":4,"method":"textDocument/formatting","params":{"textDocument":{"uri":"' + $uri + '"},"options":{}}}'),
    ('{"jsonrpc":"2.0","id":5,"method":"textDocument/definition","params":{"textDocument":{"uri":"' + $uri + '"},"position":{"line":0,"character":0}}}'),
    ('{"jsonrpc":"2.0","id":6,"method":"textDocument/completion","params":{"textDocument":{"uri":"' + $uri + '"},"position":{"line":1,"character":8}}}'),
    '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///valid.aurora.ui","text":"panel\n  gauge percent=42\n  label text=\"你好 World\"\n  button variant=primary\n  slider value=@{progress}\nend\n"}}}',
    '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///invalid.aurora.ui","text":"slider value=12no"}}}',
    '{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///gauge.aurora.ui","text":"gauge percent=oops"}}}',
    '{"jsonrpc":"2.0","id":8,"method":"textDocument/completion","params":{"textDocument":{"uri":"file:///gauge.aurora.ui"},"position":{"line":0,"character":3}}}',
    '{"jsonrpc":"2.0","id":7,"method":"shutdown","params":{}}',
    '{"jsonrpc":"2.0","method":"exit","params":{}}'
)
$payload = ($requests | ForEach-Object { Frame $_ }) -join ""

$start = New-Object System.Diagnostics.ProcessStartInfo
$start.FileName = (Resolve-Path $Exe).Path
$start.Arguments = '--schema-dir "' + (Join-Path $root 'tests/fixtures/designer') + '"'
$start.UseShellExecute = $false
$start.RedirectStandardInput = $true
$start.RedirectStandardOutput = $true
$start.RedirectStandardError = $true
$start.CreateNoWindow = $true
$start.StandardInputEncoding = [Text.UTF8Encoding]::new($false)
$start.StandardOutputEncoding = [Text.UTF8Encoding]::new($false, $true)
$process = [System.Diagnostics.Process]::Start($start)
$process.StandardInput.Write($payload)
$process.StandardInput.Close()
$read = $process.StandardOutput.ReadToEndAsync()
$process.WaitForExit(15000) | Out-Null
if (-not $process.HasExited) {
    $process.Kill()
    throw "aurora_lsp did not exit"
}
if ($process.ExitCode -ne 0) {
    throw "aurora_lsp exit code $($process.ExitCode)"
}
$output = $read.GetAwaiter().GetResult()
# Check the actual wire format. A substring smoke check misses CR-CR-LF on Windows.
$notifications = @{}
$frames = 0
foreach ($frame in ($output -csplit '(?=Content-Length: )')) {
    if (!$frame) { continue }
    if ($frame -cnotmatch '(?s)\AContent-Length: ([0-9]+)\r\n\r\n(.+)\z') {
        throw "Invalid LSP header or CRLF separator"
    }
    $json = $Matches[2]
    if ([Text.Encoding]::UTF8.GetByteCount($json) -ne [int]$Matches[1]) { throw "Invalid LSP byte count" }
    $message = $json | ConvertFrom-Json -AsHashtable
    if ($message.method -eq 'textDocument/publishDiagnostics') {
        $notifications[$message.params.uri] = $message.params.diagnostics.Count
    }
    ++$frames
}
if ($frames -ne 12 -or $notifications['file:///gauge.aurora.ui'] -ne 1 -or
    !$output.Contains('"label":"gauge"') -or !$output.Contains('numeric attribute expected: percent') -or $notifications['file:///valid.aurora.ui'] -ne 0 -or
    $notifications['file:///invalid.aurora.ui'] -ne 1) {
    throw "Unexpected LSP frames or diagnostics ($frames frames)"
}
foreach ($needle in @("hoverProvider", "completionProvider", "text=", '"detail":"panel"', "newText", '"uri":"file:///aurora-lsp-test.aurora.ui"')) {
    if (-not $output.Contains($needle)) {
        throw "LSP response missing '$needle'`n$output"
    }
}
Write-Host "aurora_lsp stdio smoke ok"
