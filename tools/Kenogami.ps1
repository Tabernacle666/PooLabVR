# Single-choice launch. Native plant assets are allocated during startup.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$form = New-Object Windows.Forms.Form
$form.Text = 'OASIS   /   KENOGAMI'
$form.StartPosition = 'CenterScreen'
$form.AutoScaleMode = 'Dpi'
$form.FormBorderStyle = 'FixedDialog'
$form.MaximizeBox = $false
$form.BackColor = [Drawing.Color]::FromArgb(17,31,37)
$form.ForeColor = [Drawing.Color]::White
$form.ClientSize = New-Object Drawing.Size(550,468)
$form.Font = New-Object Drawing.Font('Segoe UI',11)
function Add-KenoLabel($text,$y,$size) {
    $label = New-Object Windows.Forms.Label
    $label.Location = New-Object Drawing.Point(24,$y)
    $label.Size = New-Object Drawing.Size(510,34)
    $label.Font = New-Object Drawing.Font('Segoe UI',$size)
    $label.Text = $text
    $form.Controls.Add($label)
}
Add-KenoLabel 'K E N O G A M I     /     Terrain VR' 20 16
Add-KenoLabel 'Choisis un niveau. Chacun reprend le contenu du précédent.' 64 10
$rows = @(
    @{Id='riviere'; Text='01     Rivière   /   Barrage en amont du lac Moïse'},
    @{Id='bassin';  Text='02     Bassin   /   Autres tronçons compatibles'},
    @{Id='champs';  Text='03     Champs   /   Cultures et pâturages'},
    @{Id='boise';   Text='04     Boisés   /   Forêt et lisières cartographiées'},
    @{Id='plage';   Text='Retour au départ habituel   /   Plage et SPX'}
)
$y = 102
foreach ($row in $rows) {
    $button = New-Object Windows.Forms.Button
    $button.Location = New-Object Drawing.Point(24,$y)
    $button.Size = New-Object Drawing.Size(502,59)
    $button.FlatStyle = 'Flat'
    $button.FlatAppearance.BorderSize = 0
    $button.BackColor = [Drawing.Color]::FromArgb(31,72,78)
    $button.TextAlign = 'MiddleLeft'
    $button.Padding = New-Object Windows.Forms.Padding(12,0,0,0)
    $button.Tag = $row.Id
    $button.Text = $row.Text
    $button.Add_Click({$form.Tag=$this.Tag; $form.Close()})
    $form.Controls.Add($button)
    $y += 68
}
try {
    [void]$form.ShowDialog()
    $selection = $form.Tag
} finally { $form.Dispose() }
if (!$selection) {exit 0}
$launcher = Join-Path (Split-Path -Parent $PSScriptRoot) 'run.bat'
if ($selection -eq 'plage') { & $launcher } else { & $launcher $selection }
exit $LASTEXITCODE
