param([string]$path, [int]$x = 2540, [int]$y = 0, [int]$w = 1300, [int]$h = 2079)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -Name Dpi -Namespace W -MemberDefinition '[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();'
[void][W.Dpi]::SetProcessDPIAware()
$form = New-Object System.Windows.Forms.Form
$form.Text = "cgCalc screenshot"
$form.BackColor = [System.Drawing.Color]::FromArgb(30, 30, 30)
$form.StartPosition = 'Manual'
$form.Bounds = New-Object System.Drawing.Rectangle($x, $y, $w, $h)
$form.TopMost = $true
$pb = New-Object System.Windows.Forms.PictureBox
$pb.Dock = 'Fill'
$pb.SizeMode = 'Zoom'
$form.Controls.Add($pb)
$script:last = [datetime]::MinValue
function Load-Shot {
    try {
        $t = (Get-Item $path).LastWriteTimeUtc
        if ($t -eq $script:last) { return }
        $bytes = [System.IO.File]::ReadAllBytes($path)
        $ms = New-Object System.IO.MemoryStream(, $bytes)
        $img = [System.Drawing.Image]::FromStream($ms)
        $old = $pb.Image
        $pb.Image = $img
        if ($old) { $old.Dispose() }
        $script:last = $t
        $form.Text = "cgCalc screenshot - " + (Get-Date -Format "HH:mm:ss")
    } catch {}
}
$timer = New-Object System.Windows.Forms.Timer
$timer.Interval = 500
$timer.Add_Tick({ Load-Shot })
$timer.Start()
Load-Shot
[void]$form.ShowDialog()
