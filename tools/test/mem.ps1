param([string]$exe)
$p = Start-Process $exe -PassThru
Start-Sleep -Seconds 2
$p.Refresh()
$pw = (Get-CimInstance Win32_PerfFormattedData_PerfProc_Process -Filter "IDProcess=$($p.Id)")
"Working set: {0:N1} MB  private WS: {1:N1} MB  private bytes: {2:N1} MB  threads: {3}" -f ($p.WorkingSet64/1MB), ($pw.WorkingSetPrivate/1MB), ($p.PrivateMemorySize64/1MB), $p.Threads.Count
$p.Modules | Sort-Object ModuleMemorySize -Descending | Select-Object -First 14 | % { "{0,-28} {1,6:N1} MB" -f $_.ModuleName, ($_.ModuleMemorySize/1MB) }
$p.Kill()
