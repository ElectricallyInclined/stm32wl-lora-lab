param([switch]$NoGraph,[string]$Port,[int]$Seconds=0,[string]$LogDir=(Join-Path $PSScriptRoot 'Logs'))
$ErrorActionPreference='Stop'
# ST DS13293 Table 27 gives 0 dBm as the RX operating maximum.
# The early warning is a chosen margin. Packet RSSI is only an estimate.
function Get-RxStatus([string]$value) {
  if($value -notmatch '^[+-]?\d+$'){return 'UNKNOWN'}
  if([int]$value -ge 0){return 'LIMIT'}
  if([int]$value -ge -10){return 'HIGH'}
  return 'BELOW_WARNING'
}
function Show-RxWarning($receiver,$sender,$value,$status) {
  if($status -eq 'LIMIT'){
    Write-Host "RX LIMIT  $receiver reads $value dBm, at or above 0 dBm. Stop testing and separate the antennas or lower $sender TX." -ForegroundColor White -BackgroundColor DarkRed
  }elseif($status -eq 'HIGH'){
    Write-Host "HIGH RX  $receiver reads $value dBm. Separate the antennas or lower $sender TX." -ForegroundColor Yellow
  }
}
if(!$Port){
  Write-Host "Available ports: $([IO.Ports.SerialPort]::GetPortNames() -join ', ')"
  $Port=Read-Host 'USB board port (for example COM5)'
}
$Port=$Port.Trim().ToUpperInvariant()
if($Port -notmatch '^COM[0-9]+$'){throw 'Enter a port such as COM3'}
# Reopen the graph for a running session without competing for its serial port.
if(!$NoGraph -and !$Seconds){
  $alive=Get-ChildItem -LiteralPath $LogDir -Filter "$Port-*.csv.alive" -ErrorAction SilentlyContinue |
    Where-Object {((Get-Date)-$_.LastWriteTime).TotalSeconds -lt 4} |
    Sort-Object LastWriteTime -Descending | Select-Object -First 1
  if($alive){
    $existing=$alive.FullName.Substring(0,$alive.FullName.Length-6)
    $python=Join-Path (Split-Path (Get-Command python.exe).Source) 'pythonw.exe'
    $graph=Join-Path $PSScriptRoot 'RangeGraph.py'
    Start-Process -FilePath $python -ArgumentList ('"'+$graph+'" "'+$existing+'"') -WorkingDirectory $PSScriptRoot
    return
  }
}
$s=[IO.Ports.SerialPort]::new($Port,115200)
$s.ReadTimeout=500
try {
  $s.WriteTimeout=1500
  $s.Open()
  $s.DiscardInBuffer()  # Ignore old USB serial data when timestamping a new session.
  [IO.Directory]::CreateDirectory($LogDir)|Out-Null
  $file=Join-Path $LogDir ("{0}-{1}.csv" -f $Port,(Get-Date -Format yyyyMMdd-HHmmss-fff))
  'time,port,probe,status,local_rssi_dbm,local_snr_db,peer_rssi_dbm,peer_snr_db,replies,timeouts,local_tx_dbm,peer_tx_dbm,success_percent,local_rx_status,peer_rx_status,rtt_ms,frequency_khz,sf,bandwidth_khz,coding_denominator,payload_bytes,preamble,requested_ms,actual_interval_ms,airtime_ms,timeout_ms,gain_mask,mute_mask,ldro_mode,usb_board' | Set-Content $file -Encoding ASCII
  Write-Host "LoRa range monitor   $Port   |   Keep this console open for graph controls and logging"
  Write-Host "Tap SW2 on this board to start or stop. Leave the other board in reply mode."
  $board=0
  $local='USB'
  $peer='Remote'
  Write-Host "Local = $local ($Port). Peer = $peer. SW3 changes TX on the board you press."
  Write-Host "Each arrow points to the receiving board and its SNR. TX/RX in dBm, SNR in dB. Success is cumulative since SW2 started."
  Write-Host "High RX warning at -10 dBm. Limit alert at 0 dBm. Missing replies give no signal reading." -ForegroundColor Yellow
  Write-Host "Logging to $file"
  if(!$NoGraph -and !$Seconds){
    try {
      $python=Join-Path (Split-Path (Get-Command python.exe -ErrorAction Stop).Source) 'pythonw.exe'
      $graph=Join-Path $PSScriptRoot 'RangeGraph.py'
      Start-Process -FilePath $python -ArgumentList ('"'+$graph+'" "'+$file+'"') -WorkingDirectory $PSScriptRoot -ErrorAction Stop
    }catch{Write-Warning "Graph could not open. Serial logging will continue. $_"}
  }
  $events=$file+'.events'
  $commands=$file+'.cmd'
  $meta=@('')*13
  $s.WriteLine('GET')
  $s.WriteLine('QUERY')
  $alive=Get-Date
  $start=Get-Date
  while(!$Seconds -or ((Get-Date)-$start).TotalSeconds -lt $Seconds){
    if(((Get-Date)-$alive).TotalSeconds -ge 1){
      [IO.File]::WriteAllText($file+'.alive','active')
      $alive=Get-Date
    }
    if([IO.File]::Exists($commands)){
      $cmd=[IO.File]::ReadAllText($commands).Trim()
      [IO.File]::Delete($commands)
      if($cmd -cmatch '^(GET|QUERY|START|STOP|(SET|LOCAL)(,[0-9]{1,5}){12})$'){
        $s.WriteLine($cmd)
        ((Get-Date).ToString('o')+',SEND,'+$cmd)|Add-Content $events -Encoding ASCII
      }
    }
    if(!$s.BytesToRead){Start-Sleep -Milliseconds 40;continue}
    try{$line=$s.ReadLine().Trim()}catch [TimeoutException]{continue}
    $a=$line.Split(',')
    if($a[0] -eq 'EVENT' -or $a[0] -eq 'CFG'){
      ((Get-Date).ToString('o')+','+$line)|Add-Content $events -Encoding ASCII
      if($a[0] -eq 'CFG' -and $a.Count -eq 19){
        $board=[int]$a[1]
        $local="Board $board"
        $peer="Board $(3-$board)"
        $meta=@((900000+[int]$a[2]),$a[5],(125 -shl [int]$a[6]),(4+[int]$a[7]),$a[8],$a[4],$a[3],$a[16],$a[14],$a[15],$a[11],$a[12],$a[13])
        Write-Host ("{0} kHz   SF{1}   {2} kHz   4/{3}   {4} bytes   {5} ms per packet" -f $meta[0],$meta[1],$meta[2],$meta[3],$meta[4],$meta[8])
      }else{Write-Host $line}
      continue
    }
    if($a.Count -ne 12 -or $a[0] -ne 'RANGE'){
      Write-Host $line
      if($line -match 'local RX ([+-]?\d+) dBm'){
        $rx=$Matches[1]
        Show-RxWarning $local $peer $rx (Get-RxStatus $rx)
      }
      continue
    }
    $ok=[long]$a[7];$lost=[long]$a[8]
    $rate=[math]::Round(100*$ok/($ok+$lost),1).ToString([Globalization.CultureInfo]::InvariantCulture)
    $localStatus=$peerStatus='UNKNOWN'
    if($a[2] -eq 'OK'){
      $localStatus=Get-RxStatus $a[3]
      $peerStatus=Get-RxStatus $a[5]
    }
    $now=Get-Date
    ($now.ToString('o')+','+$Port+','+($a[1..10] -join ',')+','+$rate+','+$localStatus+','+$peerStatus+','+$a[11]+','+($meta -join ',')+','+$board) | Add-Content $file -Encoding ASCII
    # Pair each transmitter with the receiver at the far end.
    $txHere=$a[9]; $txThere=$a[10]
    $rxHere=$a[3]; $snrHere=$a[4]; $rxThere=$a[5]; $snrThere=$a[6]
    if($a[2] -ne 'OK'){
      $txThere=$rxHere=$snrHere=$rxThere=$snrThere='--'
    }
    $forward="{0} TX {1,2} -> {2} RX {3,4} SNR {4,3}" -f $local,$txHere,$peer,$rxThere,$snrThere
    $reverse="{0} TX {1,2} -> {2} RX {3,4} SNR {4,3}" -f $peer,$txThere,$local,$rxHere,$snrHere
    if($board -eq 2){ $forward,$reverse=$reverse,$forward }
    $summary="{0:HH:mm:ss} #{1,-4} {2,5}%  {3} missed" -f $now,$a[1],$rate,$lost
    $color = if('LIMIT' -in @($localStatus,$peerStatus)){'Red'}elseif($localStatus -eq 'BELOW_WARNING' -and $peerStatus -eq 'BELOW_WARNING'){'Green'}else{'Yellow'}
    if($a[2] -ne 'OK'){ $summary+='  NO REPLY' }
    $row="$forward | $reverse | $summary"
    $width=$Host.UI.RawUI.WindowSize.Width
    if($width -gt 0 -and $row.Length -ge $width){
      Write-Host "$forward  $summary" -ForegroundColor $color
      Write-Host $reverse -ForegroundColor $color
    }else{ Write-Host $row -ForegroundColor $color }
    Show-RxWarning $local $peer $rxHere $localStatus
    Show-RxWarning $peer $local $rxThere $peerStatus
  }
}finally{$s.Dispose()}




