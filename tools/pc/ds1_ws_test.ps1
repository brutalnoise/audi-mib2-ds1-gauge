# DS1 live-data test over WebSocket (PowerShell, no browser, no install).
# Sends only what the DS1's own page sends for live data:
#   init, signal (keep-alive), ds2start, ds2stop
#
# Run (laptop on DS1 WiFi, car on, DS1 phone app and DS1 browser tabs closed):
#   powershell -ExecutionPolicy Bypass -File .\ds1_ws_test.ps1
# Output: folder "ds1_ws_out" next to this script.

$HostAddr = "192.168.4.1"
$Port = 9997
$RunSeconds = 20
$Out = Join-Path $PSScriptRoot "ds1_ws_out"
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$logFile = Join-Path $Out "log.txt"
"" | Set-Content $logFile

function Log($m) { $line = "{0}  {1}" -f (Get-Date -Format "HH:mm:ss.fff"), $m; Write-Host $line; Add-Content $logFile $line }

# 1) Is the port reachable at all?
$tcp = Test-NetConnection -ComputerName $HostAddr -Port $Port -WarningAction SilentlyContinue
Log "TCP $HostAddr`:$Port reachable: $($tcp.TcpTestSucceeded)"
if (-not $tcp.TcpTestSucceeded) {
    Log "Port 9997 not reachable. Check the laptop is still on DS1 WiFi (Windows may switch away because it has no internet)."
    exit 1
}

$ws = New-Object System.Net.WebSockets.ClientWebSocket
# Look like the DS1's own page: same Origin header a browser sends from http://192.168.4.1
try { $ws.Options.SetRequestHeader("Origin", "http://$HostAddr") } catch { Log "note: could not set Origin header" }
$ws.Options.KeepAliveInterval = [TimeSpan]::Zero
$cts = New-Object System.Threading.CancellationTokenSource
try {
    $connectTask = $ws.ConnectAsync([Uri]"ws://$HostAddr`:$Port/", $cts.Token)
    $null = $connectTask.Wait(20000)
} catch { Log "WebSocket connect failed: $($_.Exception.InnerException.Message)" }
if ($connectTask.IsFaulted) { Log "Connect error: $($connectTask.Exception.InnerException.Message)" }
Log "WebSocket state: $($ws.State)"
if ($ws.State -ne 'Open') { Log "Could not open WebSocket. Is another client (phone app / browser tab) connected?"; exit 1 }

function Send([string]$msg) {
    $bytes = [Text.Encoding]::UTF8.GetBytes($msg)
    $seg = New-Object ArraySegment[byte] -ArgumentList (,$bytes)
    $ws.SendAsync($seg, [System.Net.WebSockets.WebSocketMessageType]::Text, $true, $cts.Token).Wait()
    Log "sent: $msg"
}

$buffer = New-Object byte[] 65536
$frames = 0; $texts = 0
$firstFrames = New-Object System.Collections.Generic.List[string]
$sw = [Diagnostics.Stopwatch]::StartNew()
$sentInit = $false; $sentStart = $false; $lastSignal = 1  # first keep-alive ~3 s after init, like the DS1 page
$recvTask = $null; $msgStream = $null

while ($sw.Elapsed.TotalSeconds -lt $RunSeconds -and $ws.State -eq 'Open') {
    $t = $sw.Elapsed.TotalSeconds
    if (-not $sentInit -and $t -ge 1) { Send "init"; $sentInit = $true }
    if (-not $sentStart -and $t -ge 2) { Send "ds2start"; $sentStart = $true }
    if ($t - $lastSignal -ge 3) { Send "signal"; $lastSignal = $t }

    # Keep ONE receive pending at a time; poll it with a short wait.
    if ($null -eq $recvTask) {
        $seg = New-Object ArraySegment[byte] -ArgumentList (,$buffer)
        $recvTask = $ws.ReceiveAsync($seg, $cts.Token)
    }
    try { $done = $recvTask.Wait(200) }
    catch { Log "receive error: $($_.Exception.InnerException.Message)"; break }
    if (-not $done) { continue }
    $res = $recvTask.Result
    $recvTask = $null
    if ($res.MessageType -eq 'Close') { Log "DS1 closed the connection: $($res.CloseStatus) $($res.CloseStatusDescription)"; break }
    if ($null -eq $msgStream) { $msgStream = New-Object System.IO.MemoryStream }
    $msgStream.Write($buffer, 0, $res.Count)
    if (-not $res.EndOfMessage) { continue }
    $type = $res.MessageType
    $data = $msgStream.ToArray()
    $msgStream = $null
    if ($data.Length -eq 0) { continue }

    if ($type -eq 'Text') {
        $texts++
        $s = [Text.Encoding]::UTF8.GetString($data)
        if ($s.StartsWith('[') -and $s.Contains('byte_offset')) {
            [IO.File]::WriteAllText((Join-Path $Out "layout.json"), $s)
            Log "Got channel layout ($($s.Length) chars) -> layout.json"
        } elseif ($s.Contains('"SIG"')) {
            # keep-alive status, ignore
        } else {
            Log ("text: " + $s.Substring(0, [Math]::Min(200, $s.Length)))
        }
    } elseif ($type -eq 'Binary') {
        $frames++
        if ($firstFrames.Count -lt 50) { $firstFrames.Add((($data | ForEach-Object { $_.ToString("x2") }) -join " ")) }
    }
}

if ($ws.State -eq 'Open') {
    Send "ds2stop"
    Start-Sleep -Milliseconds 300
    try { $ws.CloseAsync([System.Net.WebSockets.WebSocketCloseStatus]::NormalClosure, "bye", $cts.Token).Wait(2000) | Out-Null } catch {}
}
$firstFrames | Set-Content (Join-Path $Out "first_frames_hex.txt")
Log "Done: $frames binary frames (~$([Math]::Round($frames / $RunSeconds)) /s), $texts text messages."
Log "Send me the files in: $Out"
