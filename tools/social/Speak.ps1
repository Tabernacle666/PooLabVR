param([string]$TextFile,[string]$WaveFile)
$ErrorActionPreference='Stop'
Add-Type -AssemblyName System.Speech
$speech=New-Object System.Speech.Synthesis.SpeechSynthesizer
try {
    $voice=$speech.GetInstalledVoices() | Where-Object {$_.Enabled -and $_.VoiceInfo.Culture.TwoLetterISOLanguageName -eq 'fr'} | Select-Object -First 1
    if ($voice) {$speech.SelectVoice($voice.VoiceInfo.Name)}
    $speech.Rate=0
    $speech.SetOutputToWaveFile($WaveFile)
    $speech.Speak([IO.File]::ReadAllText($TextFile))
} finally {$speech.Dispose()}
