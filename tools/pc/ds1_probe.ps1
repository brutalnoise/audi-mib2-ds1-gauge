# DS1 read-only probe (PowerShell, no install needed).
# Connects to the DS1's open ports, sends NOTHING, and records what the
# device sends on its own. Also saves the web page on port 80.
#
# Run (laptop on DS1 WiFi, car on, DS1 phone app closed):
#   powershell -ExecutionPolicy Bypass -File .\ds1_probe.ps1
# Output: folder "ds1_probe_out" next to this script.

$HostAddr = "192.168.4.1"
$Ports = @(9998, 9999)
$ListenSeconds = 20
$Out = Join-Path $PSScriptRoot "ds1_probe_out"
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$summary = New-Object System.Collections.Generic.List[string]

function Get-Entropy([byte[]]$data) {
    if ($data.Length -eq 0) { return 0 }
    $counts = @{}
    foreach ($b in $data) { $counts[$b] = 1 + [int]$counts[$b] }
    $n = $data.Length; $h = 0.0
    foreach ($c in $counts.Values) { $p = $c / $n; $h -= $p * [Math]::Log($p, 2) }
    return [Math]::Round($h, 2)
}

function Get-Printable([byte[]]$data) {
    if ($data.Length -eq 0) { return 0 }
    $ok = ($data | Where-Object { ($_ -ge 32 -and $_ -lt 127) -or $_ -in 9,10,13 }).Count
    return [Math]::Round(100 * $ok / $data.Length)
}

function Get-HexDump([byte[]]$data, [int]$limit = 1024) {
    $sb = New-Object System.Text.StringBuilder
    $max = [Math]::Min($data.Length, $limit)
    for ($i = 0; $i -lt $max; $i += 16) {
        $end = [Math]::Min($i + 15, $max - 1)
        $chunk = $data[$i..$end]
        $hex = ($chunk | ForEach-Object { $_.ToString("x2") }) -join " "
        $asc = -join ($chunk | ForEach-Object { if ($_ -ge 32 -and $_ -lt 127) { [char]$_ } else { "." } })
        [void]$sb.AppendLine(("{0:x6}  {1,-48}  {2}" -f $i, $hex, $asc))
    }
    return $sb.ToString()
}

# --- Web page on port 80 ---
try {
    $r = Invoke-WebRequest -Uri "http://$HostAddr/" -UseBasicParsing -TimeoutSec 5
    [IO.File]::WriteAllBytes((Join-Path $Out "http_root.html"), $r.RawContentStream.ToArray())
    $summary.Add("HTTP /: $($r.RawContentLength) bytes, status $($r.StatusCode), server '$($r.Headers['Server'])'")
} catch {
    $summary.Add("HTTP /: failed ($($_.Exception.Message))")
}

# --- Listen on the TCP ports ---
foreach ($port in $Ports) {
    Write-Host "Listening on port $port for $ListenSeconds s ..."
    $buf = New-Object System.IO.MemoryStream
    $firstAt = $null; $closed = $false
    try {
        $client = New-Object System.Net.Sockets.TcpClient
        $client.Connect($HostAddr, $port)
        $stream = $client.GetStream()
        $stream.ReadTimeout = 1000
        $tmp = New-Object byte[] 4096
        $sw = [Diagnostics.Stopwatch]::StartNew()
        while ($sw.Elapsed.TotalSeconds -lt $ListenSeconds) {
            try {
                $n = $stream.Read($tmp, 0, $tmp.Length)
                if ($n -eq 0) { $closed = $true; break }
                if ($null -eq $firstAt) { $firstAt = [Math]::Round($sw.Elapsed.TotalSeconds, 2) }
                $buf.Write($tmp, 0, $n)
            } catch [System.IO.IOException] { continue }
        }
        $client.Close()
    } catch {
        $summary.Add("TCP ${port}: could not connect ($($_.Exception.Message))")
        continue
    }
    $data = $buf.ToArray()
    [IO.File]::WriteAllBytes((Join-Path $Out "tcp_$port.bin"), $data)
    Set-Content -Path (Join-Path $Out "tcp_${port}_hexdump.txt") -Value (Get-HexDump $data)
    $rate = [Math]::Round($data.Length / $ListenSeconds)
    $first = if ($null -eq $firstAt) { "never" } else { "$firstAt s" }
    $note = if ($closed) { ", device closed the connection" } else { "" }
    $summary.Add("TCP ${port}: $($data.Length) bytes (~$rate B/s), first data after $first, printable=$(Get-Printable $data)%, entropy=$(Get-Entropy $data) bits/byte (8.0 = looks encrypted)$note")
}

$summary | Set-Content -Path (Join-Path $Out "summary.txt")
Write-Host ""
$summary | ForEach-Object { Write-Host $_ }
Write-Host ""
Write-Host "Done. Send me the files in: $Out"
